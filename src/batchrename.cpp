#include "batchrename.h"

#include "foldertab.h"
#include "renamedelegate.h"
#include "renamescope.h"

#include <QCoreApplication>
#include <QHash>
#include <QJSEngine>
#include <QRegularExpression>
#include <QUuid>

#include <atomic>
#include <condition_variable>
#include <functional>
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
    Compiled(const BatchRename &rules, const QHash<QString, NameCodes::Values> &details) : r(rules), m_details(details) {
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

    // Where the item is in the list, which has a line for each, while the
    // files that go with one share its number.
    int position = 0;
    // For the files that go with one: the number it took, taken again.
    qint64 nextNumber() const { return m_next; }
    void setNextNumber(qint64 next) { m_next = next; }

    // `whole` is the name with its sub-folder, which `details` go by.
    QString rename(const QString &name, bool isDir, int number, bool *matched, QString *problem, const QString &whole) {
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
            QString line = r.names.value((position > 0 ? position : number) - 1).trimmed();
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
            const QString words = NameCodes::filled(m_codes.at(i), m_details.value(whole));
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
    const QHash<QString, NameCodes::Values> &m_details;
    QString m_replace;
    QList<NameCodes::Code> m_codes;
    qint64 m_next = r.numberFrom;
    QRegularExpression m_expression;
    // Declared after the engine, so it stops watching before the engine goes.
    std::unique_ptr<QJSEngine> m_engine;
    std::unique_ptr<Watchdog> m_watchdog;
    QJSValue m_function;
};

// Every step of the rules, one after another (REN-11).
class BatchRename::Chain {
public:
    explicit Chain(const BatchRename &rules) {
        for (const BatchRename &step : rules.earlier)
            m_steps.push_back(std::make_unique<Compiled>(step, rules.details));
        m_steps.push_back(std::make_unique<Compiled>(rules, rules.details));
        for (size_t i = 0; i < m_steps.size() && error.isEmpty(); ++i)
            if (!m_steps[i]->error.isEmpty())
                error = m_steps.size() > 1 ? tr("Step %1: %2").arg(i + 1).arg(m_steps[i]->error) : m_steps[i]->error;
    }

    QList<qint64> nextNumbers() const {
        QList<qint64> next;
        for (const auto &step : m_steps)
            next << step->nextNumber();
        return next;
    }
    void setNextNumbers(const QList<qint64> &next) {
        for (size_t i = 0; i < m_steps.size(); ++i)
            m_steps[i]->setNextNumber(next.at(int(i)));
    }

    void setPosition(int position) {
        for (const auto &step : m_steps)
            step->position = position;
    }

    // Matched if any step did. A step with a problem leaves the name alone.
    QString rename(const QString &name, bool isDir, int number, bool *matched, QString *problem, const QString &whole) {
        *matched = false;
        if (!error.isEmpty())
            return name;
        QString now = name;
        for (const auto &step : m_steps) {
            bool found = false;
            now = step->rename(now, isDir, number, &found, problem, whole);
            if (!problem->isEmpty())
                return name;
            *matched = *matched || found;
        }
        return now;
    }

    QString error;

private:
    std::vector<std::unique_ptr<Compiled>> m_steps;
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
    for (const BatchRename &step : earlier)
        for (const QString &name : step.codes())
            if (!names.contains(name))
                names << name;
    return names;
}

QString BatchRename::apply(const QString &name, bool isDir, bool *matched, int number) const {
    Chain chain(*this);
    bool found = false;
    QString problem;
    const QString result = chain.rename(name, isDir, number, &found, &problem, name);
    if (matched)
        *matched = found;
    return result;
}

QList<BatchRename::Item> BatchRename::plan(const QList<QPair<QString, bool>> &items, const QSet<QString> &others,
                                           QString *error) const {
    Chain chain(*this);
    if (error)
        *error = chain.error;
    QList<Item> out;
    QHash<QString, int> count;
    int number = 0;
    // Where in `out` the first match of each group is, for the others to take
    // its name; their extensions stay, or are what the rules made of them.
    QHash<QString, int> leaders;
    QSet<QString> files;
    if (together)
        for (const auto &[name, isDir] : items)
            if (!isDir)
                files.insert(name);
    // The last step that has a say in extensions.
    ExtensionCase extensions = extensionCase;
    for (int i = int(earlier.size()) - 1; i >= 0 && extensions == ExtensionCase::Keep; --i)
        extensions = earlier.at(i).extensionCase;
    const auto follow = [extensions](Item *item, const Item &leader) {
        const auto ownPart = [](const QString &name) { return name.mid(name.lastIndexOf('/') + 1); };
        const auto stem = [](const QString &name) {
            const int dot = RenameDelegate::extensionStart(name);
            return dot >= 0 ? name.left(dot) : name;
        };
        QString from = item->matched && item->problem.isEmpty() ? item->newName : ownPart(item->oldName);
        QString extension = from.mid(stem(from).size());
        if (extensions == ExtensionCase::Lower)
            extension = extension.toLower();
        else if (extensions == ExtensionCase::Upper)
            extension = extension.toUpper();
        item->newName = stem(ownPart(leader.newName)) + extension;
        item->matched = true;
        item->problem.clear();
    };
    for (const auto &[name, isDir] : items) {
        Item item;
        item.oldName = name;
        item.isDir = isDir;
        const QString folder = name.left(name.lastIndexOf('/') + 1), own = name.mid(folder.size());
        const QList<qint64> next = chain.nextNumbers();
        chain.setPosition(int(out.size()) + 1);
        item.newName = chain.rename(own, isDir, ++number, &item.matched, &item.problem, name).trimmed();
        // Nothing takes a number without being renamed by it.
        if (!item.problem.isEmpty())
            chain.setNextNumbers(next);
        if (item.newName == own.trimmed())
            item.newName = own;
        const QString group = together ? RenameScope::group(name, isDir) : QString();
        if (!group.isEmpty()) {
            const int first = leaders.value(group, -1);
            if (files.contains(group) && group != name) {
                // a.jpg.xmp, which gets its name after a.jpg has.
                chain.setNextNumbers(next);
                --number;
            } else if (first >= 0) {
                follow(&item, out.at(first));
                chain.setNextNumbers(next);
                --number;
            } else if (item.matched && item.problem.isEmpty()) {
                leaders.insert(group, int(out.size()));
            }
        }
        item.newName.prepend(folder);
        out << item;
    }
    if (together) {
        // Those before the first that matched, and a.jpg.xmp, after a.jpg.
        QHash<QString, int> byName;
        for (int i = 0; i < out.size(); ++i)
            byName.insert(out.at(i).oldName, i);
        // The file one goes by the whole name of, as a.jpg.xmp does; or -1.
        const auto leadOf = [&](const Item &item) {
            const int with = byName.value(RenameScope::group(item.oldName, item.isDir), -1);
            return with >= 0 && !out.at(with).isDir && out.at(with).oldName != item.oldName ? with : -1;
        };
        QList<int> named;
        for (int i = 0; i < out.size(); ++i) {
            Item &item = out[i];
            const QString group = RenameScope::group(item.oldName, item.isDir);
            if (group.isEmpty())
                continue;
            if (leadOf(item) >= 0) {
                named << i;
            } else if (const int first = leaders.value(group, -1); first >= 0 && (!item.matched || !item.problem.isEmpty())) {
                const QString folder = item.oldName.left(item.oldName.lastIndexOf('/') + 1);
                item.newName.remove(0, folder.size());
                follow(&item, out.at(first));
                item.newName.prepend(folder);
            }
        }
        // Only now do those have their names; shorter ones first, as one of
        // these can go by another.
        std::stable_sort(named.begin(), named.end(), [&](int a, int b) { return out.at(a).oldName.size() < out.at(b).oldName.size(); });
        for (const int i : std::as_const(named)) {
            const Item lead = out.at(leadOf(out.at(i)));
            Item &item = out[i];
            const QString added = item.oldName.mid(lead.oldName.size());
            item.newName = lead.newName + (extensions == ExtensionCase::Lower   ? added.toLower()
                                           : extensions == ExtensionCase::Upper ? added.toUpper()
                                                                                : added);
            item.matched = lead.matched || item.newName != item.oldName;
            item.problem.clear();
        }
    }
    for (const Item &item : std::as_const(out))
        ++count[item.newName];
    if (numberClashes) {
        // Names stay with the items earlier in the list, and those after
        // them count up, past anything else in the folder.
        QSet<QString> used = others;
        for (const Item &item : out)
            if (!item.changes())
                used.insert(item.newName);
        QHash<QString, int> byName;
        for (int i = 0; i < out.size(); ++i)
            byName.insert(out.at(i).oldName, i);
        // a.jpg, for a.jpg.xmp; -1 for a file that doesn't go by another.
        const auto leads = [&](const Item &item) {
            const int with = together ? byName.value(RenameScope::group(item.oldName, item.isDir), -1) : -1;
            return with >= 0 && !out.at(with).isDir && out.at(with).oldName != item.oldName ? with : -1;
        };
        const std::function<QString(const Item &, int)> numbered = [&](const Item &item, int n) {
            if (const int with = leads(item); with >= 0)
                return numbered(out.at(with), n) + item.oldName.mid(out.at(with).oldName.size());
            const int own = int(item.newName.lastIndexOf('/')) + 1;
            const int start = item.isDir ? -1 : RenameDelegate::extensionStart(item.newName.mid(own));
            const int dot = start < 0 ? int(item.newName.size()) : own + start;
            return QString("%1 (%2)%3").arg(item.newName.left(dot)).arg(n).arg(item.newName.mid(dot));
        };
        // Files that go together get one number, free for them all.
        QList<QList<int>> sets;
        QHash<QString, int> setOf;
        for (int i = 0; i < out.size(); ++i) {
            if (!out.at(i).changes() || !out.at(i).problem.isEmpty())
                continue;
            int lead = i;
            while (leads(out.at(lead)) >= 0)
                lead = leads(out.at(lead));
            const QString group = together ? RenameScope::group(out.at(lead).oldName, out.at(lead).isDir) : QString();
            const int at = group.isEmpty() ? -1 : setOf.value(group, -1);
            // Two that would be called the same can't share a number.
            if (at < 0 || std::any_of(sets.at(at).cbegin(), sets.at(at).cend(), [&](int other) { return out.at(other).newName == out.at(i).newName; })) {
                if (at < 0 && !group.isEmpty())
                    setOf.insert(group, int(sets.size()));
                sets << QList<int>{i};
            } else {
                sets[at] << i;
            }
        }
        // Where the count got to for a name, so thousands given one name
        // don't each start over. Not for those named after another file.
        QHash<QString, int> reached;
        for (const QList<int> &set : std::as_const(sets)) {
            QStringList names;
            QString key;
            for (const int i : set)
                key += leads(out.at(i)) < 0 ? out.at(i).newName + '\n' : QStringLiteral("\n\n");
            const bool plain = !key.contains(QLatin1String("\n\n"));
            for (int n = plain ? reached.value(key, 1) : 1;; ++n) {
                names.clear();
                for (const int i : set)
                    names << (n == 1 ? out.at(i).newName : numbered(out.at(i), n));
                if (std::none_of(names.cbegin(), names.cend(), [&used](const QString &name) { return used.contains(name); })) {
                    reached.insert(key, n);
                    break;
                }
            }
            for (int i = 0; i < set.size(); ++i) {
                Item &item = out[set.at(i)];
                --count[item.newName];
                ++count[names.at(i)];
                used.insert(names.at(i));
            }
            // After them all, as one's name is made from another's.
            for (int i = 0; i < set.size(); ++i)
                out[set.at(i)].newName = names.at(i);
        }
    }
    for (Item &item : out) {
        if (!item.changes() || !item.problem.isEmpty())
            continue;
        const QString folder = item.oldName.left(item.oldName.lastIndexOf('/') + 1);
        const QString own = item.newName.mid(folder.size()), oldOwn = item.oldName.mid(folder.size());
        if (own.isEmpty())
            item.problem = tr("A name can't be empty.");
        else if (own.contains('/'))
            item.problem = tr("A name can't contain /.");
        else if (item.newName.contains(QChar(0)))
            item.problem = tr("A name can't contain a null character.");
        else if (own == "." || own == "..")
            item.problem = tr("%1 can't be used as a name.").arg(own);
        else if (own.toUtf8().size() > 255)
            item.problem = tr("The new name for %1 would be longer than 255 bytes.").arg(item.oldName);
        else if (own.startsWith('.') && !oldOwn.startsWith('.'))
            item.problem = tr("%1 would be hidden, as it would start with a dot.").arg(item.newName);
        else if (count.value(item.newName) > 1)
            item.problem = tr("Two items would both be called %1.").arg(item.newName);
        else if (others.contains(item.newName))
            item.problem = tr("%1 already exists.").arg(item.newName);
    }
    return out;
}

QVariantMap BatchRename::toMap() const {
    QVariantMap map{{"mode", int(mode)},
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
            {"numberClashes", numberClashes},
            {"together", together}};
    QVariantList steps;
    for (const BatchRename &step : earlier)
        steps << step.toMap();
    if (!steps.isEmpty())
        map.insert("steps", steps);
    return map;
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
    r.together = map.value("together", r.together).toBool();
    for (const QVariant &step : map.value("steps").toList().mid(0, kMostSteps - 1)) {
        QVariantMap one = step.toMap();
        one.remove("steps");
        r.earlier << fromMap(one);
    }
    return r;
}

QStringList BatchRename::perform(const QString &folder, const QList<Item> &items, QStringList *renamed,
                                 QList<QPair<QString, QString>> *moves) {
    // One folder at a time, the deepest first, so a folder keeps its name
    // until what's in it is done.
    QMap<QString, QList<Item>> folders;
    for (const Item &item : items)
        if (item.changes() && item.problem.isEmpty())
            folders[item.oldName.left(item.oldName.lastIndexOf('/') + 1)] << item;
    QStringList order = folders.keys();
    std::stable_sort(order.begin(), order.end(), [](const QString &a, const QString &b) { return a.count('/') > b.count('/'); });

    QStringList errors;
    for (const QString &in : std::as_const(order)) {
        const QString path = in.isEmpty() ? folder : folder + '/' + in.chopped(1);
        QList<Item> changing;
        for (Item item : folders.value(in)) {
            item.oldName.remove(0, in.size());
            if (!item.newName.startsWith(in)) {
                errors << tr("A name can't contain /.");
                continue;
            }
            item.newName.remove(0, in.size());
            changing << item;
        }
        // Each once the name it gets is free: what has it goes first. Only
        // where they go round in a circle does one step aside, so hardly any
        // are ever under a name nobody would know them by.
        const int n = int(changing.size());
        const QString tag = QUuid::createUuid().toString(QUuid::Id128).left(12);
        QStringList current;
        QHash<QString, int> holds;
        for (int i = 0; i < n; ++i) {
            current << changing.at(i).oldName;
            holds.insert(changing.at(i).oldName, i);
        }
        QList<bool> finished(n, false), waited(n, false), waiting(n, false), done(n, false);
        const auto finish = [&](int i) {
            const Item &item = changing.at(i);
            finished[i] = true;
            const QString error = FolderTab::renameOnDisk(path, current.at(i), item.newName);
            if (error.isEmpty()) {
                holds.remove(current.at(i));
                done[i] = true;
                return;
            }
            errors << error;
            // Back to where it was rather than left under a temporary name.
            if (current.at(i) != item.oldName && !FolderTab::renameOnDisk(path, current.at(i), item.oldName).isEmpty())
                errors << tr("%1 is now called %2.").arg(item.oldName, current.at(i));
        };
        for (int first = 0; first < n; ++first) {
            QList<int> chain{first};
            while (!chain.isEmpty()) {
                const int i = chain.last();
                const int other = finished.at(i) ? -1 : holds.value(changing.at(i).newName, -1);
                if (other >= 0 && !finished.at(other) && !waited.at(i)) {
                    waited[i] = waiting[i] = true;
                    if (!waiting.at(other)) {
                        chain << other;
                        continue;
                    }
                    const QString aside = QString(".cargohatch-rename-%1-%2").arg(tag).arg(other);
                    if (const QString error = FolderTab::renameOnDisk(path, current.at(other), aside); error.isEmpty()) {
                        holds.remove(current.at(other));
                        current[other] = aside;
                    } else {
                        errors << error;
                    }
                    continue;
                }
                if (!finished.at(i))
                    finish(i);
                waiting[i] = false;
                chain.removeLast();
            }
        }
        for (int i = 0; i < n; ++i) {
            if (!done.at(i))
                continue;
            if (renamed)
                *renamed << in + changing.at(i).newName;
            if (moves)
                *moves << qMakePair(in + changing.at(i).oldName, in + changing.at(i).newName);
        }
    }
    return errors;
}
