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
    case Case::Sentences:
        return NameParts::capitals(text, NameParts::Capitals::Sentences, {});
    case Case::Title: {
        NameParts::CapitalRules rules;
        rules.smallWords = NameParts::list(usualSmallWords());
        return NameParts::capitals(text, NameParts::Capitals::Title, rules);
    }
    }
    return text;
}

QString BatchRename::usualSmallWords() {
    // The small words of titles in this language, with spaces between; in
    // one without capitals, or that keeps none small, the English ones.
    return tr("a an and as at but by for from in into nor of on or the to with");
}

QString BatchRename::capitals(const QString &text) const {
    NameParts::CapitalRules rules{keepCapitals, romanCapitals, {}, NameParts::list(ownWords)};
    if (nameCase == Case::Keep || (nameCase <= Case::EveryWord && !keepCapitals && !romanCapitals && rules.ownWords.isEmpty()))
        return changeCase(text, nameCase);
    using C = NameParts::Capitals;
    if (nameCase == Case::Title)
        rules.smallWords = NameParts::list(smallWords.isNull() ? usualSmallWords() : smallWords);
    static const QHash<int, C> as{{int(Case::Lower), C::Lower},         {int(Case::Upper), C::Upper},
                                  {int(Case::FirstWord), C::FirstWord}, {int(Case::EveryWord), C::EveryWord},
                                  {int(Case::Sentences), C::Sentences}, {int(Case::Title), C::Title}};
    return NameParts::capitals(text, as.value(int(nameCase)), rules);
}

QString BatchRename::changeExtensionCase(const QString &extension, ExtensionCase how) {
    switch (how) {
    case ExtensionCase::Keep:
        return extension;
    case ExtensionCase::Lower:
        return extension.toLower();
    case ExtensionCase::Upper:
        return extension.toUpper();
    case ExtensionCase::FirstLetter: {
        QString out = extension.toLower();
        for (qsizetype i = 1; i < out.size(); ++i)
            if (out.at(i - 1) == '.')
                out[i] = out.at(i).toUpper();
        return out;
    }
    }
    return extension;
}

QString BatchRename::tableText(const QList<Pair> &table) {
    const auto plain = [](QString text) { return text.replace('\t', ' ').replace('\n', ' '); };
    QString out;
    for (const Pair &pair : table) {
        out += plain(pair.find) + '\t' + plain(pair.replace);
        if (pair.mode != Mode::Text)
            out += pair.mode == Mode::Wildcards ? QStringLiteral("\twildcards") : QStringLiteral("\tregex");
        out += '\n';
    }
    return out;
}

QList<BatchRename::Pair> BatchRename::tableFrom(const QString &text) {
    QList<Pair> table;
    for (QString line : text.split('\n')) {
        line.remove('\r');
        const QStringList parts = line.split('\t');
        if (parts.first().isEmpty())
            continue;
        if (table.size() == kMostPairs)
            break;
        const QString kind = parts.value(2).trimmed().toLower();
        table << Pair{parts.first(), parts.value(1),
                      kind == "wildcards" ? Mode::Wildcards : kind == "regex" ? Mode::RegularExpression : Mode::Text};
    }
    return table;
}

BatchRename BatchRename::withoutWords() const {
    BatchRename r = *this;
    r.find.clear();
    r.replace.clear();
    r.names.clear();
    r.details.clear();
    r.table.clear();
    const BatchRename usual;
    r.from = r.to = r.at = r.partFrom = Place();
    r.partTo = usual.partTo;
    r.onlyPart = false;
    for (BatchRename &step : r.earlier)
        step = step.withoutWords();
    return r;
}

namespace {

// Each * and ? in `pattern` captures what it matches, across the whole name
// or `anywhere` in it, where each * takes as little as it can but for one at
// the end.
QRegularExpression wildcardExpression(const QString &pattern, bool matchCase, bool anywhere = false) {
    QString rx = anywhere ? "" : "^";
    for (qsizetype i = 0; i < pattern.size(); ++i) {
        const QChar c = pattern.at(i);
        if (c == '*')
            rx += anywhere && i + 1 < pattern.size() ? "(.*?)" : "(.*)";
        else if (c == '?')
            rx += "(.)";
        else
            rx += QRegularExpression::escape(QString(c));
    }
    if (!anywhere)
        rx += "$";
    QRegularExpression::PatternOptions options = QRegularExpression::DotMatchesEverythingOption;
    if (!matchCase)
        options |= QRegularExpression::CaseInsensitiveOption;
    return QRegularExpression(rx, options);
}

// "%1 - %2": each % and digit is a piece of the name, one character at
// least, and the same one twice is the same text. `groups` says which group
// each is.
QRegularExpression piecesExpression(const QString &pattern, bool matchCase, QHash<int, int> *groups) {
    QString rx = "^";
    qsizetype last = -1;
    for (qsizetype i = 0; i + 1 < pattern.size(); ++i)
        if (pattern.at(i) == '%' && pattern.at(i + 1).digitValue() > 0)
            last = i++;
    for (qsizetype i = 0; i < pattern.size(); ++i) {
        const int digit = i + 1 < pattern.size() && pattern.at(i) == '%' ? pattern.at(i + 1).digitValue() : 0;
        if (digit < 1) {
            rx += QRegularExpression::escape(QString(pattern.at(i)));
            continue;
        }
        if (groups->contains(digit)) {
            rx += QStringLiteral("\\g{%1}").arg(groups->value(digit));
        } else {
            groups->insert(digit, int(groups->size()) + 1);
            rx += i == last ? "(.+)" : "(.+?)";
        }
        ++i;
    }
    return QRegularExpression(rx + "$", matchCase ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption);
}

// The * and ? in `replace` filled in by what those in Find matched.
QString fillWildcards(const QString &replace, const QRegularExpressionMatch &match) {
    QString out;
    int next = 1;
    for (QChar c : replace)
        out += c == '*' || c == '?' ? match.captured(next++) : QString(c);
    return out;
}

// The last extension of `name`, with its dot; nothing without one.
QString extensionOf(const QString &name) {
    const int dot = RenameDelegate::extensionStart(name);
    return dot >= 0 ? name.mid(dot) : QString();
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
        if (r.mode == Mode::Extension) {
            m_newExtension = r.replace.trimmed();
            while (m_newExtension.startsWith('.'))
                m_newExtension.remove(0, 1);
        }
        if (r.mode == Mode::Table)
            compileTable();
        if (r.find.isEmpty() && r.mode != Mode::Script)
            return;
        const auto options = r.matchCase ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption;
        switch (r.mode) {
        case Mode::Text:
        case Mode::List:
        case Mode::Add:
        case Mode::Table:
            break;
        case Mode::Remove:
            if (r.remove == Remove::Words)
                m_words = NameParts::list(r.find);
            break;
        case Mode::Extension:
            static const QRegularExpression between(QStringLiteral("[\\s,;]+"));
            for (QString one : r.find.split(between, Qt::SkipEmptyParts)) {
                while (one.startsWith('*') || one.startsWith('.'))
                    one.remove(0, 1);
                if (!one.isEmpty())
                    m_words << '.' + one;
            }
            // tar.gz before gz.
            std::stable_sort(m_words.begin(), m_words.end(), [](const QString &a, const QString &b) { return a.size() > b.size(); });
            break;
        case Mode::Pieces:
            m_expression = piecesExpression(r.find, r.matchCase, &m_pieces);
            break;
        case Mode::Wildcards:
            m_expression = wildcardExpression(r.find, r.matchCase, r.anywhere);
            break;
        case Mode::RegularExpression:
            m_expression = QRegularExpression(r.find, options);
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
        // Only at the start or end; the ways above aren't bound to it.
        if (error.isEmpty() && (r.mode == Mode::RegularExpression || (r.mode == Mode::Wildcards && r.anywhere))) {
            if (r.which == NameParts::kAtStart)
                m_expression.setPattern("\\A(?:" + m_expression.pattern() + ')');
            else if (r.which == NameParts::kAtEnd)
                m_expression.setPattern("(?:" + m_expression.pattern() + ")\\z");
        }
        m_expression.optimize();
    }

    // Where the item is in the list, which has a line for each, while the
    // files that go with one share its number.
    int position = 0;
    // For the files that go with one: the number it took, taken again.
    qint64 nextNumber() const { return m_next; }
    void setNextNumber(qint64 next) { m_next = next; }

    // What the steps before have made of a name, for those after them.
    struct Work {
        QString name;
        // How much of its end is its extensions, which one that's added
        // makes more.
        qsizetype extensions = 0;
        // What was taken out of it (REN-16).
        QString removed;
        bool isDir = false;
        // In the list, from 1.
        int number = 1;
        // The name with its sub-folder, which `details` go by.
        QString whole;
        bool matched = false;
        QString problem;
    };

    void rename(Work *work) {
        work->matched = false;
        if (!error.isEmpty())
            return;
        const QString name = work->name;
        // Folders have no extension: "Photos.2026" is all name.
        const QString extension = work->isDir ? QString() : extensionOf(name);
        const bool part = r.onlyPart && takesPart(r.mode);
        // These are for the whole name, extension and all.
        const bool wholeName = r.mode == Mode::Extension || (r.mode == Mode::Wildcards && !r.anywhere && !part);
        const bool split = r.ignoreExtension && !extension.isEmpty() && !wholeName;
        QString text = split ? name.chopped(extension.size()) : name, before, after;
        if (part) {
            NameParts::Span span;
            if (!NameParts::range(text, r.partFrom, r.partTo, sensitivity(), &span))
                return;
            before = text.left(span.begin);
            after = text.mid(span.end);
            text = text.mid(span.begin, span.end - span.begin);
        }

        bool found = true;
        switch (r.mode) {
        case Mode::Text:
            if (!r.find.isEmpty()) {
                const QList<NameParts::Span> spans = NameParts::find(text, r.find, sensitivity(), r.which);
                found = !spans.isEmpty();
                if (found) {
                    const QString with = numbered();
                    for (auto it = spans.crbegin(); it != spans.crend(); ++it)
                        text.replace(it->begin, it->end - it->begin, with);
                }
            } else if (!r.replace.isEmpty()) {
                text = numbered();
            }
            break;
        case Mode::Wildcards:
        case Mode::RegularExpression:
            if (!r.find.isEmpty())
                found = replaceMatches(&text);
            break;
        case Mode::Pieces:
            if (!r.find.isEmpty()) {
                const QRegularExpressionMatch m = m_expression.match(text);
                found = m.hasMatch();
                if (found)
                    text = NameParts::expand(numbered(), '%', 9, [&](int n) {
                        // One that isn't in Find is only what was typed.
                        return n == 0 ? m.captured() : m_pieces.contains(n) ? m.captured(m_pieces.value(n)) : '%' + QString::number(n);
                    });
            }
            break;
        case Mode::Remove:
            found = removeFrom(&text, work);
            break;
        case Mode::Add:
            found = addTo(&text, work);
            break;
        case Mode::Table:
            found = replaceAll(&text);
            break;
        case Mode::Extension:
            found = changeExtension(&text, work);
            break;
        case Mode::Script:
            if (m_function.isCallable()) {
                const QJSValue result = m_function.call({QJSValue(name), QJSValue(name.chopped(extension.size())), QJSValue(extension),
                                                         QJSValue(work->isDir), QJSValue(work->number)});
                if (m_watchdog->fired()) {
                    work->problem = tr("The script took too long, and was stopped.");
                    return;
                }
                if (result.isError()) {
                    work->problem = tr("The script failed: %1").arg(result.toString());
                    return;
                }
                if (!result.isUndefined() && !result.isNull())
                    text = result.toString();
            }
            break;
        case Mode::List: {
            QString line = r.names.value((position > 0 ? position : work->number) - 1).trimmed();
            found = !line.isEmpty();
            if (split && line.size() > extension.size() && line.endsWith(extension, Qt::CaseInsensitive))
                line.chop(extension.size());
            if (found)
                text = line;
            break;
        }
        }
        work->matched = found;
        if (!found && !r.applyWithoutMatch)
            return;
        // What a file says goes in last, as in a tag a * or \1 is just that.
        using NameParts::CaseWriter;
        for (int i = 0; i < m_codes.size(); ++i) {
            const QChar code(kFirstCode + i);
            if (!text.contains(code))
                continue;
            const QString words = NameCodes::filled(m_codes.at(i), m_details.value(work->whole));
            if (words.isEmpty() && !m_codes.at(i).hasOtherwise) {
                work->problem = tr("%1 has nothing for %2.").arg(name, '{' + m_codes.at(i).name + '}');
                return;
            }
            for (qsizetype at = 0; (at = text.indexOf(code, at)) >= 0;) {
                qsizetype start = at;
                while (start > 0 && text.at(start - 1) >= QChar(CaseWriter::kUpper) && text.at(start - 1) <= QChar(CaseWriter::kLowerOne))
                    --start;
                const QString marks = text.mid(start, at - start);
                const auto has = [&marks](char16_t mark) { return marks.contains(QChar(mark)); };
                const QString shaped = CaseWriter::shaped(words, has(CaseWriter::kUpper), has(CaseWriter::kLower),
                                                          has(CaseWriter::kUpperOne), has(CaseWriter::kLowerOne));
                text.replace(start, at + 1 - start, shaped);
                at = start + shaped.size();
            }
        }

        QString result;
        if (wholeName && r.ignoreExtension && !work->isDir) {
            const QString now = extensionOf(text);
            result = r.capitals(text.chopped(now.size())) + now;
        } else {
            result = before + r.capitals(text) + after;
            if (split)
                result += extension;
        }
        if (!split && r.mode != Mode::Extension)
            work->extensions = work->isDir ? 0 : extensionOf(result).size();
        if (!work->isDir && r.extensionCase != ExtensionCase::Keep) {
            const QString now = extensionOf(result);
            result = result.chopped(now.size()) + changeExtensionCase(now, r.extensionCase);
        }
        work->name = result;
        work->extensions = qMin(work->extensions, result.size());
    }

    QString error;

private:
    Qt::CaseSensitivity sensitivity() const { return r.matchCase ? Qt::CaseSensitive : Qt::CaseInsensitive; }

    // One match's replacement, for Wildcards and RegularExpression.
    static QString filled(const QString &replace, const QRegularExpressionMatch &m, Mode mode) {
        if (mode == Mode::Text)
            return replace;
        if (mode == Mode::Wildcards)
            return fillWildcards(replace, m);
        return NameParts::expand(replace, '\\', m.regularExpression().captureCount(), [&m](int n) { return m.captured(n); });
    }

    bool replaceMatches(QString *text) {
        QList<QRegularExpressionMatch> matches;
        const bool every = r.which == NameParts::kEvery;
        for (auto it = m_expression.globalMatch(*text); it.hasNext();) {
            const QRegularExpressionMatch m = it.next();
            // The nothing after what a * at the end took isn't another.
            if (r.mode == Mode::Wildcards && m.capturedLength() == 0 && !matches.isEmpty())
                continue;
            matches << m;
        }
        if (!every && !matches.isEmpty()) {
            const qsizetype one = r.which == NameParts::kAtStart || r.which == NameParts::kAtEnd ? 0
                                  : r.which > 0                                                  ? r.which - 1
                                                                                                 : matches.size() + r.which;
            matches = one >= 0 && one < matches.size() ? QList<QRegularExpressionMatch>{matches.at(one)} : QList<QRegularExpressionMatch>();
        }
        if (matches.isEmpty())
            return false;
        const QString with = numbered();
        QString out;
        qsizetype at = 0;
        for (const QRegularExpressionMatch &m : std::as_const(matches)) {
            out += QStringView(*text).mid(at, m.capturedStart() - at);
            out += filled(with, m, r.mode);
            at = m.capturedEnd();
        }
        *text = out + text->mid(at);
        return true;
    }

    // REN-15. False only where there was no such place.
    bool removeFrom(QString *text, Work *work) const {
        using NameParts::Kind;
        const auto cut = [&](const NameParts::Span &span) {
            work->removed += QStringView(*text).mid(span.begin, span.end - span.begin);
            text->remove(span.begin, span.end - span.begin);
        };
        NameParts::Place edge;
        NameParts::Span span;
        switch (r.remove) {
        case Remove::First:
            cut({0, NameParts::first(*text, r.count)});
            return true;
        case Remove::Last:
            cut({NameParts::last(*text, r.count), text->size()});
            return true;
        case Remove::Before:
            if (!NameParts::range(*text, edge, r.from, sensitivity(), &span))
                return false;
            cut(span);
            return true;
        case Remove::After:
            edge.by = Place::By::End;
            if (!NameParts::range(*text, r.from, edge, sensitivity(), &span))
                return false;
            cut(span);
            return true;
        case Remove::Range: {
            QList<NameParts::Span> spans;
            qsizetype from = 0, next = 0;
            // Places counted in characters are only ever the same ones.
            const bool every = r.everyRange && r.from.isText();
            NameParts::Place first = r.from;
            if (every)
                first.which = 1;
            while (NameParts::range(*text, first, r.to, sensitivity(), &span, from, &next)) {
                spans << span;
                if (!every || next <= from)
                    break;
                from = qMax(next, span.end);
            }
            // The last first, so the places before stay where they are.
            QString removed;
            for (auto it = spans.crbegin(); it != spans.crend(); ++it) {
                removed.prepend(QStringView(*text).mid(it->begin, it->end - it->begin));
                text->remove(it->begin, it->end - it->begin);
            }
            work->removed += removed;
            return !spans.isEmpty();
        }
        case Remove::Characters:
            *text = NameParts::withoutCharacters(*text, r.find, sensitivity(), &work->removed);
            return true;
        case Remove::Words:
            *text = NameParts::withoutWords(*text, m_words, sensitivity(), &work->removed);
            return true;
        case Remove::Digits:
            *text = NameParts::withoutKind(*text, Kind::Digits, &work->removed);
            return true;
        case Remove::Letters:
            *text = NameParts::withoutKind(*text, Kind::Letters, &work->removed);
            return true;
        case Remove::Symbols:
            *text = NameParts::withoutKind(*text, Kind::Symbols, &work->removed);
            return true;
        case Remove::Emoji:
            *text = NameParts::withoutKind(*text, Kind::Emoji, &work->removed);
            return true;
        case Remove::Spaces:
            *text = NameParts::withoutExtraSpaces(*text);
            return true;
        case Remove::Dots:
            while (text->startsWith('.'))
                text->remove(0, 1);
            return true;
        case Remove::Accents:
            *text = NameParts::withoutAccents(*text);
            return true;
        }
        return true;
    }

    // REN-16.
    bool addTo(QString *text, const Work *work) {
        if (r.add == Add::Spaces) {
            *text = NameParts::spacedCapitals(*text);
            return true;
        }
        QString piece = work->removed, rest = *text;
        if (r.add == Add::Move || r.add == Add::Copy) {
            NameParts::Span span;
            if (!NameParts::range(*text, r.from, r.to, sensitivity(), &span))
                return false;
            piece = text->mid(span.begin, span.end - span.begin);
            if (r.add == Add::Move)
                rest.remove(span.begin, span.end - span.begin);
        }
        const qsizetype at = r.at.in(rest, sensitivity());
        if (at < 0 || (r.add != Add::Text && piece.isEmpty()))
            return false;
        const QString words = numbered();
        // The separator goes on each side of a piece that has some name there.
        if (r.add == Add::Text)
            piece = words;
        else
            piece = (at > 0 ? words : QString()) + piece + (at < rest.size() ? words : QString());
        *text = rest.left(at) + piece + rest.mid(at);
        return true;
    }

    // REN-18.
    void compileTable() {
        for (int i = 0; i < r.table.size() && i < kMostPairs; ++i) {
            const Pair &pair = r.table.at(i);
            if (pair.find.isEmpty())
                continue;
            QRegularExpression expression;
            if (pair.mode == Mode::Wildcards)
                expression = wildcardExpression(pair.find, r.matchCase, true);
            else
                expression = QRegularExpression(pair.mode == Mode::Text ? QRegularExpression::escape(pair.find) : pair.find,
                                                r.matchCase ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption);
            if (!expression.isValid()) {
                error = tr("Row %1: %2").arg(i + 1).arg(tr("The regular expression has a mistake: %1.").arg(expression.errorString()));
                return;
            }
            m_table << qMakePair(expression, pair);
        }
    }

    // Goes through the name once, so what one pair puts in isn't there for
    // another to find, and two names can be swapped.
    bool replaceAll(QString *text) const {
        QList<QRegularExpressionMatch> next;
        for (const auto &entry : m_table)
            next << entry.first.match(*text);
        QString out;
        qsizetype at = 0, from = 0;
        bool any = false;
        while (from <= text->size()) {
            int best = -1;
            for (int i = 0; i < m_table.size(); ++i) {
                QRegularExpressionMatch &m = next[i];
                if (m.hasMatch() && m.capturedStart() < from)
                    m = m_table.at(i).first.match(*text, from);
                // The nothing just after another match isn't one.
                if (m.hasMatch() && m.capturedLength() == 0 && any && m.capturedStart() == at)
                    m = m_table.at(i).first.match(*text, from + 1);
                if (m.hasMatch() && (best < 0 || m.capturedStart() < next.at(best).capturedStart()))
                    best = i;
            }
            if (best < 0)
                break;
            const QRegularExpressionMatch m = next.at(best);
            out += QStringView(*text).mid(at, m.capturedStart() - at);
            out += filled(m_table.at(best).second.replace, m, m_table.at(best).second.mode);
            at = m.capturedEnd();
            from = m.capturedLength() > 0 ? at : at + 1;
            any = true;
        }
        *text = out + text->mid(at);
        return any;
    }

    // REN-20.
    bool changeExtension(QString *text, Work *work) const {
        if (work->isDir || (m_newExtension.isEmpty() && r.extensionChange != ExtensionChange::Remove))
            return false;
        QString now = extensionOf(*text);
        if (!r.find.isEmpty()) {
            const auto one = std::find_if(m_words.cbegin(), m_words.cend(), [text](const QString &extension) {
                return text->size() > extension.size() && text->endsWith(extension, Qt::CaseInsensitive);
            });
            if (one == m_words.cend())
                return false;
            now = text->right(one->size());
        }
        const QString added = '.' + m_newExtension;
        if (r.extensionChange == ExtensionChange::Add) {
            *text += added;
            work->extensions += added.size();
            return true;
        }
        if (now.isEmpty())
            return false;
        text->chop(now.size());
        work->extensions = qMax<qsizetype>(0, work->extensions - now.size());
        if (r.extensionChange == ExtensionChange::Replace) {
            *text += added;
            work->extensions += added.size();
        }
        return true;
    }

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

    // Unicode keeps these for a program's own use.
    static constexpr char16_t kFirstCode = NameParts::CaseWriter::kFirstLater;
    static constexpr int kMostCodes = NameParts::CaseWriter::kUpper - kFirstCode;

    const BatchRename &r;
    const QHash<QString, NameCodes::Values> &m_details;
    QString m_replace;
    QList<NameCodes::Code> m_codes;
    qint64 m_next = r.numberFrom;
    QRegularExpression m_expression;
    QHash<int, int> m_pieces;
    QStringList m_words;
    QString m_newExtension;
    QList<QPair<QRegularExpression, Pair>> m_table;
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
    // `extensions` gets how much of the new name is its extensions.
    QString rename(const QString &name, bool isDir, int number, bool *matched, QString *problem, const QString &whole,
                   qsizetype *extensions = nullptr) {
        *matched = false;
        Compiled::Work work;
        work.name = name;
        work.extensions = isDir ? 0 : extensionOf(name).size();
        if (extensions)
            *extensions = work.extensions;
        if (!error.isEmpty())
            return name;
        work.isDir = isDir;
        work.number = number;
        work.whole = whole;
        for (const auto &step : m_steps) {
            step->rename(&work);
            if (!work.problem.isEmpty()) {
                *problem = work.problem;
                return name;
            }
            *matched = *matched || work.matched;
        }
        if (extensions)
            *extensions = work.extensions;
        return work.name;
    }

    QString error;

private:
    std::vector<std::unique_ptr<Compiled>> m_steps;
};

bool BatchRename::usesReplace() const {
    return mode == Mode::Text || mode == Mode::Wildcards || mode == Mode::RegularExpression || mode == Mode::Pieces ||
           (mode == Mode::Add && add != Add::Spaces);
}

bool BatchRename::takesPart(Mode mode) {
    return mode != Mode::Script && mode != Mode::List && mode != Mode::Extension;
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
        const bool renamed = item->matched && item->problem.isEmpty();
        const QString from = renamed ? item->newName : ownPart(item->oldName);
        const QString extension = renamed ? from.right(item->extensions) : from.mid(stem(from).size());
        item->newName = ownPart(leader.newName).chopped(leader.extensions) + changeExtensionCase(extension, extensions);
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
        item.newName = chain.rename(own, isDir, ++number, &item.matched, &item.problem, name, &item.extensions).trimmed();
        item.extensions = qMin(item.extensions, item.newName.size());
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
            item.newName = lead.newName + changeExtensionCase(added, extensions);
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
    // What came later is there only where it's chosen, so rules kept by
    // earlier versions stay the same rules.
    static const BatchRename usual;
    const auto add = [&map](const QString &key, const QVariant &value, bool chosen) {
        if (chosen)
            map.insert(key, value);
    };
    const auto place = [&add](const QString &key, const Place &value, const Place &other) { add(key, value.toMap(), !(value == other)); };
    add("which", which, which != usual.which);
    add("anywhere", anywhere, anywhere);
    add("remove", int(remove), remove != usual.remove);
    add("count", count, count != usual.count);
    place("from", from, usual.from);
    place("to", to, usual.to);
    add("everyRange", everyRange, everyRange);
    add("add", int(this->add), this->add != usual.add);
    place("at", at, usual.at);
    add("table", tableText(table), !table.isEmpty());
    add("extensionChange", int(extensionChange), extensionChange != usual.extensionChange);
    add("onlyPart", onlyPart, onlyPart);
    place("partFrom", partFrom, usual.partFrom);
    place("partTo", partTo, usual.partTo);
    add("keepCapitals", keepCapitals, keepCapitals);
    add("romanCapitals", romanCapitals, romanCapitals);
    // Even when it's empty, for no small words at all.
    add("smallWords", smallWords, !smallWords.isNull());
    add("ownWords", ownWords, !ownWords.isEmpty());
    QVariantList steps;
    for (const BatchRename &step : earlier)
        steps << step.toMap();
    if (!steps.isEmpty())
        map.insert("steps", steps);
    return map;
}

BatchRename BatchRename::fromMap(const QVariantMap &map) {
    BatchRename r;
    r.mode = Mode(qBound(0, map.value("mode").toInt(), int(Mode::Pieces)));
    r.find = map.value("find").toString();
    r.replace = map.value("replace").toString();
    r.script = map.value("script").toString();
    r.matchCase = map.value("matchCase", r.matchCase).toBool();
    r.ignoreExtension = map.value("ignoreExtension", r.ignoreExtension).toBool();
    r.applyWithoutMatch = map.value("applyWithoutMatch", r.applyWithoutMatch).toBool();
    r.nameCase = Case(qBound(0, map.value("case").toInt(), int(Case::Title)));
    r.extensionCase = ExtensionCase(qBound(0, map.value("extensionCase").toInt(), int(ExtensionCase::FirstLetter)));
    r.numberFrom = map.value("numberFrom", r.numberFrom).toInt();
    r.numberStep = map.value("numberStep", r.numberStep).toInt();
    r.numberClashes = map.value("numberClashes", r.numberClashes).toBool();
    r.together = map.value("together", r.together).toBool();
    r.which = map.value("which", r.which).toInt();
    if (r.which != NameParts::kAtStart && r.which != NameParts::kAtEnd)
        r.which = qBound(-99, r.which, 99);
    r.anywhere = map.value("anywhere").toBool();
    r.remove = Remove(qBound(0, map.value("remove").toInt(), int(Remove::Accents)));
    r.count = qBound(1, map.value("count", r.count).toInt(), 255);
    r.from = Place::fromMap(map.value("from").toMap());
    r.to = Place::fromMap(map.value("to").toMap());
    r.everyRange = map.value("everyRange").toBool();
    r.add = Add(qBound(0, map.value("add").toInt(), int(Add::Spaces)));
    r.at = Place::fromMap(map.value("at").toMap());
    r.table = tableFrom(map.value("table").toString());
    r.extensionChange = ExtensionChange(qBound(0, map.value("extensionChange").toInt(), int(ExtensionChange::Remove)));
    r.onlyPart = map.value("onlyPart").toBool();
    r.partFrom = Place::fromMap(map.value("partFrom").toMap());
    if (map.contains("partTo"))
        r.partTo = Place::fromMap(map.value("partTo").toMap());
    r.keepCapitals = map.value("keepCapitals").toBool();
    r.romanCapitals = map.value("romanCapitals").toBool();
    if (map.contains("smallWords"))
        r.smallWords = map.value("smallWords").toString() + QStringLiteral("");
    r.ownWords = map.value("ownWords").toString();
    for (const QVariant &step : map.value("steps").toList().mid(0, kMostSteps - 1)) {
        QVariantMap one = step.toMap();
        one.remove("steps");
        r.earlier << fromMap(one);
    }
    return r;
}

QStringList BatchRename::perform(const QString &folder, const QList<Item> &items, QStringList *renamed,
                                 QList<QPair<QString, QString>> *moves, const std::function<bool(int)> &progress) {
    // One folder at a time, the deepest first, so a folder keeps its name
    // until what's in it is done.
    QMap<QString, QList<Item>> folders;
    for (const Item &item : items)
        if (item.changes() && item.problem.isEmpty())
            folders[item.oldName.left(item.oldName.lastIndexOf('/') + 1)] << item;
    QStringList order = folders.keys();
    std::stable_sort(order.begin(), order.end(), [](const QString &a, const QString &b) { return a.count('/') > b.count('/'); });

    QStringList errors;
    int count = 0;
    bool stopped = false;
    for (const QString &in : std::as_const(order)) {
        if (stopped)
            break;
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
            ++count;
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
        for (int first = 0; first < n && !stopped; ++first) {
            // Between items only, so none is left stepped aside.
            if (progress && !progress(count)) {
                stopped = true;
                break;
            }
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
