#include "batchrename.h"

#include "foldertab.h"
#include "renamedelegate.h"

#include <QCoreApplication>
#include <QHash>
#include <QJSEngine>
#include <QRegularExpression>
#include <QUuid>

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

namespace {

QString tr(const char *text) {
    return QCoreApplication::translate("BatchRename", text);
}

// Letters after these start a new word; an apostrophe doesn't ("Don't").
bool startsWord(QChar before) {
    return !before.isLetterOrNumber() && before != '\'' && before != QChar(0x2019);
}

} // namespace

QString BatchRename::changeCase(const QString &text, Case how) {
    switch (how) {
    case Case::Keep:
        return text;
    case Case::Lower:
        return text.toLower();
    case Case::Upper:
        return text.toUpper();
    case Case::FirstWord: {
        QString out = text.toLower();
        for (QChar &c : out)
            if (c.isLetter()) {
                c = c.toUpper();
                break;
            }
        return out;
    }
    case Case::EveryWord: {
        QString out = text.toLower();
        for (int i = 0; i < out.size(); ++i)
            if (out.at(i).isLetter() && (i == 0 || startsWord(out.at(i - 1))))
                out[i] = out.at(i).toUpper();
        return out;
    }
    }
    return text;
}

namespace {

// Each * and ? in `pattern` captures what it matches, across the whole name.
QRegularExpression wildcardExpression(const QString &pattern, bool matchCase) {
    QString rx = "^";
    for (QChar c : pattern) {
        if (c == '*')
            rx += "(.*)";
        else if (c == '?')
            rx += "(.)";
        else
            rx += QRegularExpression::escape(QString(c));
    }
    rx += "$";
    QRegularExpression::PatternOptions options = QRegularExpression::DotMatchesEverythingOption;
    if (!matchCase)
        options |= QRegularExpression::CaseInsensitiveOption;
    return QRegularExpression(rx, options);
}

// Stops the script once its time is up, from a thread of its own, since the
// script holds the thread it runs on.
class Watchdog {
public:
    Watchdog(QJSEngine *engine, int ms)
        : m_thread([this, engine, ms] {
              std::unique_lock lock(m_mutex);
              if (!m_done.wait_for(lock, std::chrono::milliseconds(ms), [this] { return m_finished; })) {
                  m_fired = true;
                  engine->setInterrupted(true);
              }
          }) {}
    ~Watchdog() {
        {
            std::lock_guard lock(m_mutex);
            m_finished = true;
        }
        m_done.notify_all();
        m_thread.join();
    }
    bool fired() const { return m_fired; }

private:
    std::mutex m_mutex;
    std::condition_variable m_done;
    bool m_finished = false;
    std::atomic<bool> m_fired = false;
    std::thread m_thread;
};

} // namespace

// The rules made ready once for a whole list: the expression compiled, or
// the script turned into a function.
class BatchRename::Compiled {
public:
    explicit Compiled(const BatchRename &rules) : r(rules) {
        // Each code becomes one character that no name has, until the end.
        m_replace = r.replace;
        m_codes = r.usesReplace() ? NameCodes::inText(r.replace).mid(0, kMostCodes) : QList<NameCodes::Code>();
        for (int i = int(m_codes.size()) - 1; i >= 0; --i)
            m_replace.replace(m_codes.at(i).start, m_codes.at(i).length, QChar(kFirstCode + i));
        if (r.find.isEmpty() && r.mode != Mode::Script)
            return;
        switch (r.mode) {
        case Mode::Text:
        case Mode::List:
            break;
        case Mode::Wildcards:
            m_expression = wildcardExpression(r.find, r.matchCase);
            break;
        case Mode::RegularExpression:
            m_expression = QRegularExpression(r.find, r.matchCase ? QRegularExpression::NoPatternOption
                                                                  : QRegularExpression::CaseInsensitiveOption);
            if (!m_expression.isValid())
                error = tr("The regular expression has a mistake: %1.").arg(m_expression.errorString());
            break;
        case Mode::Script:
            if (r.script.trimmed().isEmpty())
                break;
            m_engine = std::make_unique<QJSEngine>();
            m_watchdog = std::make_unique<Watchdog>(m_engine.get(), r.scriptTimeLimitMs);
            // An expression on its own, or failing that the body of a
            // function. The user's first line stays line 1.
            const QString head = "(function (name, stem, extension, isFolder, number) { ";
            m_function = m_engine->evaluate(head + "return (" + r.script + "\n); })");
            if (m_function.isError())
                m_function = m_engine->evaluate(head + r.script + "\n})");
            if (m_watchdog->fired()) {
                error = tr("The script took too long, and was stopped.");
            } else if (m_function.isError()) {
                const int line = m_function.property("lineNumber").toInt();
                error = line > 0 ? tr("The script has a mistake on line %1: %2").arg(line).arg(m_function.toString())
                                 : tr("The script has a mistake: %1").arg(m_function.toString());
            } else if (!m_function.isCallable()) {
                error = tr("The script has a mistake in it.");
            }
            break;
        }
    }

    QString rename(const QString &name, bool isDir, int number, bool *matched, QString *problem) {
        // Folders have no extension: "Photos.2026" is all name.
        const int dot = isDir ? -1 : RenameDelegate::extensionStart(name);
        const QString stem = dot >= 0 ? name.left(dot) : name;
        const QString extension = dot >= 0 ? name.mid(dot) : QString();
        // Wildcard patterns are for the whole name, extension and all.
        const bool split = r.ignoreExtension && dot >= 0 && r.mode != Mode::Wildcards;
        QString text = split ? stem : name;
        bool found = true;
        if (!error.isEmpty()) {
            *matched = false;
            return name;
        }
        switch (r.mode) {
        case Mode::Text:
            if (!r.find.isEmpty()) {
                const Qt::CaseSensitivity cs = r.matchCase ? Qt::CaseSensitive : Qt::CaseInsensitive;
                found = text.contains(r.find, cs);
                if (found)
                    text.replace(r.find, numbered(), cs);
            } else if (!r.replace.isEmpty()) {
                text = numbered();
            }
            break;
        case Mode::Wildcards:
            if (!r.find.isEmpty()) {
                const QRegularExpressionMatch m = m_expression.match(text);
                found = m.hasMatch();
                if (found) {
                    QString out;
                    int next = 1;
                    for (QChar c : numbered())
                        out += c == '*' || c == '?' ? m.captured(next++) : QString(c);
                    text = out;
                }
            }
            break;
        case Mode::RegularExpression:
            if (!r.find.isEmpty()) {
                found = m_expression.match(text).hasMatch();
                if (found)
                    text.replace(m_expression, numbered());
            }
            break;
        case Mode::Script:
            if (m_function.isCallable()) {
                const QJSValue result =
                    m_function.call({QJSValue(name), QJSValue(stem), QJSValue(extension), QJSValue(isDir), QJSValue(number)});
                if (m_watchdog->fired()) {
                    *problem = tr("The script took too long, and was stopped.");
                    *matched = false;
                    return name;
                }
                if (result.isError()) {
                    *problem = tr("The script failed: %1").arg(result.toString());
                    *matched = false;
                    return name;
                }
                if (!result.isUndefined() && !result.isNull())
                    text = result.toString();
            }
            break;
        case Mode::List: {
            QString line = r.names.value(number - 1).trimmed();
            found = !line.isEmpty();
            if (split && line.size() > extension.size() && line.endsWith(extension, Qt::CaseInsensitive))
                line.chop(extension.size());
            if (found)
                text = line;
            break;
        }
        }
        *matched = found;
        if (!found && !r.applyWithoutMatch)
            return name;
        // What a file says goes in last, as in a tag a * or \1 is just that.
        for (int i = 0; i < m_codes.size(); ++i) {
            if (!text.contains(QChar(kFirstCode + i)))
                continue;
            const QString words = NameCodes::filled(m_codes.at(i), r.details.value(name));
            if (words.isEmpty() && !m_codes.at(i).hasOtherwise) {
                *problem = tr("%1 has nothing for %2.").arg(name, '{' + m_codes.at(i).name + '}');
                return name;
            }
            text.replace(QChar(kFirstCode + i), words);
        }

        QString result;
        if (split) {
            result = changeCase(text, r.nameCase) + extension;
        } else if (r.mode == Mode::Wildcards && r.ignoreExtension && !isDir) {
            const int newDot = RenameDelegate::extensionStart(text);
            result = newDot >= 0 ? changeCase(text.left(newDot), r.nameCase) + text.mid(newDot)
                                 : changeCase(text, r.nameCase);
        } else {
            result = changeCase(text, r.nameCase);
        }
        if (!isDir && r.extensionCase != ExtensionCase::Keep) {
            const int newDot = RenameDelegate::extensionStart(result);
            if (newDot >= 0) {
                const QString ext = result.mid(newDot);
                result = result.left(newDot) + (r.extensionCase == ExtensionCase::Upper ? ext.toUpper() : ext.toLower());
            }
        }
        return result;
    }

    QString error;

private:
    // Replace with its [#] codes filled in by the next number. Each call
    // takes a number, so it's only called for names Find matched.
    QString numbered() {
        static const QRegularExpression code(QStringLiteral("\\[(#+)\\]"));
        if (!m_replace.contains(code))
            return m_replace;
        const qint64 value = m_next;
        m_next += r.numberStep;
        QString out = m_replace;
        QRegularExpressionMatch m;
        int from = 0;
        while ((m = code.match(out, from)).hasMatch()) {
            const QString digits = QString::number(qAbs(value)).rightJustified(m.capturedLength(1), '0');
            const QString number = value < 0 ? "-" + digits : digits;
            out.replace(m.capturedStart(), m.capturedLength(), number);
            from = int(m.capturedStart() + number.size());
        }
        return out;
    }

    // Unicode keeps these 32 for a program's own use.
    static constexpr char16_t kFirstCode = 0xfdd0;
    static constexpr int kMostCodes = 32;

    const BatchRename &r;
    QString m_replace;
    QList<NameCodes::Code> m_codes;
    qint64 m_next = r.numberFrom;
    QRegularExpression m_expression;
    // Declared after the engine, so it stops watching before the engine goes.
    std::unique_ptr<QJSEngine> m_engine;
    std::unique_ptr<Watchdog> m_watchdog;
    QJSValue m_function;
};

bool BatchRename::usesReplace() const {
    return mode == Mode::Text || mode == Mode::Wildcards || mode == Mode::RegularExpression;
}

QStringList BatchRename::codes() const {
    QStringList names;
    if (usesReplace())
        for (const NameCodes::Code &code : NameCodes::inText(replace))
            if (!names.contains(code.name))
                names << code.name;
    return names;
}

QString BatchRename::apply(const QString &name, bool isDir, bool *matched, int number) const {
    Compiled compiled(*this);
    bool found = false;
    QString problem;
    const QString result = compiled.rename(name, isDir, number, &found, &problem);
    if (matched)
        *matched = found;
    return result;
}

QList<BatchRename::Item> BatchRename::plan(const QList<QPair<QString, bool>> &items, const QSet<QString> &others,
                                           QString *error) const {
    Compiled compiled(*this);
    if (error)
        *error = compiled.error;
    QList<Item> out;
    QHash<QString, int> count;
    int number = 0;
    for (const auto &[name, isDir] : items) {
        Item item;
        item.oldName = name;
        item.isDir = isDir;
        item.newName = compiled.rename(name, isDir, ++number, &item.matched, &item.problem).trimmed();
        if (item.newName == name.trimmed())
            item.newName = name;
        ++count[item.newName];
        out << item;
    }
    if (numberClashes) {
        // Names stay with the items earlier in the list, and those after
        // them count up, past anything else in the folder.
        QSet<QString> used = others;
        for (const Item &item : out)
            if (!item.changes())
                used.insert(item.newName);
        for (Item &item : out) {
            if (!item.changes() || !item.problem.isEmpty())
                continue;
            if (used.contains(item.newName)) {
                const int dot = item.isDir ? -1 : RenameDelegate::extensionStart(item.newName);
                const QString stem = dot >= 0 ? item.newName.left(dot) : item.newName;
                const QString extension = dot >= 0 ? item.newName.mid(dot) : QString();
                QString candidate;
                for (int n = 2;; ++n) {
                    candidate = QString("%1 (%2)%3").arg(stem).arg(n).arg(extension);
                    if (!used.contains(candidate))
                        break;
                }
                --count[item.newName];
                item.newName = candidate;
                ++count[candidate];
            }
            used.insert(item.newName);
        }
    }
    for (Item &item : out) {
        if (!item.changes() || !item.problem.isEmpty())
            continue;
        if (item.newName.isEmpty())
            item.problem = tr("A name can't be empty.");
        else if (item.newName.contains('/'))
            item.problem = tr("A name can't contain /.");
        else if (item.newName.contains(QChar(0)))
            item.problem = tr("A name can't contain a null character.");
        else if (item.newName == "." || item.newName == "..")
            item.problem = tr("%1 can't be used as a name.").arg(item.newName);
        else if (item.newName.toUtf8().size() > 255)
            item.problem = tr("The new name for %1 would be longer than 255 bytes.").arg(item.oldName);
        else if (item.newName.startsWith('.') && !item.oldName.startsWith('.'))
            item.problem = tr("%1 would be hidden, as it would start with a dot.").arg(item.newName);
        else if (count.value(item.newName) > 1)
            item.problem = tr("Two items would both be called %1.").arg(item.newName);
        else if (others.contains(item.newName))
            item.problem = tr("%1 already exists.").arg(item.newName);
    }
    return out;
}

QVariantMap BatchRename::toMap() const {
    return {{"mode", int(mode)},
            {"find", find},
            {"replace", replace},
            {"script", script},
            {"matchCase", matchCase},
            {"ignoreExtension", ignoreExtension},
            {"applyWithoutMatch", applyWithoutMatch},
            {"case", int(nameCase)},
            {"extensionCase", int(extensionCase)},
            {"numberFrom", numberFrom},
            {"numberStep", numberStep},
            {"numberClashes", numberClashes}};
}

BatchRename BatchRename::fromMap(const QVariantMap &map) {
    BatchRename r;
    r.mode = Mode(qBound(0, map.value("mode").toInt(), int(Mode::List)));
    r.find = map.value("find").toString();
    r.replace = map.value("replace").toString();
    r.script = map.value("script").toString();
    r.matchCase = map.value("matchCase", r.matchCase).toBool();
    r.ignoreExtension = map.value("ignoreExtension", r.ignoreExtension).toBool();
    r.applyWithoutMatch = map.value("applyWithoutMatch", r.applyWithoutMatch).toBool();
    r.nameCase = Case(qBound(0, map.value("case").toInt(), int(Case::EveryWord)));
    r.extensionCase = ExtensionCase(qBound(0, map.value("extensionCase").toInt(), int(ExtensionCase::Upper)));
    r.numberFrom = map.value("numberFrom", r.numberFrom).toInt();
    r.numberStep = map.value("numberStep", r.numberStep).toInt();
    r.numberClashes = map.value("numberClashes", r.numberClashes).toBool();
    return r;
}

QStringList BatchRename::perform(const QString &folder, const QList<Item> &items, QStringList *renamed,
                                 QList<QPair<QString, QString>> *moves) {
    QList<Item> changing;
    QSet<QString> leaving;
    for (const Item &item : items)
        if (item.changes() && item.problem.isEmpty()) {
            changing << item;
            leaving.insert(item.oldName);
        }
    // A new name that another item is leaving, or one that differs only in
    // case (the same file on some filesystems), needs a step in between.
    bool twoSteps = false;
    for (const Item &item : changing)
        if (leaving.contains(item.newName) || item.newName.compare(item.oldName, Qt::CaseInsensitive) == 0)
            twoSteps = true;

    QStringList errors;
    QStringList current;
    for (const Item &item : changing)
        current << item.oldName;
    if (twoSteps) {
        const QString tag = QUuid::createUuid().toString(QUuid::Id128).left(12);
        for (int i = 0; i < changing.size(); ++i) {
            const QString temporary = QString(".cargohatch-rename-%1-%2").arg(tag).arg(i);
            const QString error = FolderTab::renameOnDisk(folder, current.at(i), temporary);
            if (error.isEmpty())
                current[i] = temporary;
            else
                errors << error;
        }
    }
    for (int i = 0; i < changing.size(); ++i) {
        const Item &item = changing.at(i);
        if (twoSteps && current.at(i) == item.oldName)
            continue; // it never left, and its error is listed
        const QString error = FolderTab::renameOnDisk(folder, current.at(i), item.newName);
        if (error.isEmpty()) {
            if (renamed)
                *renamed << item.newName;
            if (moves)
                *moves << qMakePair(item.oldName, item.newName);
            continue;
        }
        errors << error;
        // Back to where it was rather than left under a temporary name.
        if (current.at(i) != item.oldName && !FolderTab::renameOnDisk(folder, current.at(i), item.oldName).isEmpty())
            errors << tr("%1 is now called %2.").arg(item.oldName, current.at(i));
    }
    return errors;
}
