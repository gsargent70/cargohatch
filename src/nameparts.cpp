#include "nameparts.h"

#include <QRegularExpression>
#include <QTextBoundaryFinder>

namespace NameParts {

namespace {

// Each character as people see them, one after another.
QList<Span> characters(const QString &text) {
    QList<Span> all;
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    for (qsizetype from = 0, to; (to = finder.toNextBoundary()) > 0; from = to)
        all << Span{from, to};
    return all;
}

char32_t firstCode(QStringView character) {
    return character.size() > 1 && character.at(0).isHighSurrogate() ? QChar::surrogateToUcs4(character.at(0), character.at(1))
                                                                     : character.at(0).unicode();
}

bool isEmoji(QStringView character) {
    const char32_t c = firstCode(character);
    return (c >= 0x1f000 && c <= 0x1faff) || (c >= 0x2600 && c <= 0x27bf) || (c >= 0x2b00 && c <= 0x2bff) ||
           (c >= 0x2300 && c <= 0x23ff) || character.contains(QChar(0x20e3)) || character.contains(QChar(0xfe0f));
}

bool isJoiner(QStringView character) {
    return std::all_of(character.cbegin(), character.cend(), [](QChar c) { return c == QChar(0x200d) || c == QChar(0xfe0f); });
}

const char *const kNoWordBefore = "(?<![\\p{L}\\p{N}])";
const char *const kNoWordAfter = "(?![\\p{L}\\p{N}])";

QString anyOf(const QStringList &words) {
    QStringList out;
    for (const QString &word : words)
        out << QRegularExpression::escape(word);
    // The longest first, so "New York City" goes before "New York".
    std::stable_sort(out.begin(), out.end(), [](const QString &a, const QString &b) { return a.size() > b.size(); });
    return kNoWordBefore + QStringLiteral("(?:") + out.join('|') + QStringLiteral(")") + kNoWordAfter;
}

} // namespace

QList<Span> find(const QString &text, const QString &what, Qt::CaseSensitivity cs, int which) {
    QList<Span> all;
    if (what.isEmpty())
        return all;
    if (which == kAtStart)
        return text.startsWith(what, cs) ? QList<Span>{{0, what.size()}} : all;
    if (which == kAtEnd)
        return text.endsWith(what, cs) ? QList<Span>{{text.size() - what.size(), text.size()}} : all;
    for (qsizetype at = 0; (at = text.indexOf(what, at, cs)) >= 0; at += what.size())
        all << Span{at, at + what.size()};
    if (which == kEvery)
        return all;
    const qsizetype one = which > 0 ? which - 1 : all.size() + which;
    return one >= 0 && one < all.size() ? QList<Span>{all.at(one)} : QList<Span>();
}

qsizetype first(const QString &text, int count) {
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    qsizetype at = 0;
    for (; count > 0 && at < text.size(); --count)
        at = finder.toNextBoundary();
    return at < 0 ? text.size() : at;
}

qsizetype last(const QString &text, int count) {
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    finder.toEnd();
    qsizetype at = text.size();
    for (; count > 0 && at > 0; --count)
        at = finder.toPreviousBoundary();
    return qMax<qsizetype>(at, 0);
}

qsizetype Place::in(const QString &name, Qt::CaseSensitivity cs, qsizetype from, qsizetype *next) const {
    qsizetype at = -1, after = -1;
    if (by == By::Start || by == By::End) {
        at = after = by == By::Start ? first(name, count) : last(name, count);
    } else if (const QList<Span> found = find(name.mid(from), text, cs, which); !found.isEmpty()) {
        after = from + found.first().end;
        at = by == By::Before ? from + found.first().begin : after;
    }
    if (next)
        *next = after;
    return at;
}

QVariantMap Place::toMap() const {
    return {{"by", int(by)}, {"count", count}, {"text", text}, {"which", which}};
}

Place Place::fromMap(const QVariantMap &map) {
    Place p;
    p.by = By(qBound(0, map.value("by").toInt(), int(By::After)));
    p.count = qBound(0, map.value("count").toInt(), 999);
    p.text = map.value("text").toString();
    p.which = qBound(-99, map.value("which", p.which).toInt(), 99);
    if (p.which == kEvery)
        p.which = 1;
    return p;
}

bool range(const QString &name, const Place &from, const Place &to, Qt::CaseSensitivity cs, Span *span, qsizetype start,
           qsizetype *next) {
    qsizetype search = start;
    const qsizetype begin = from.in(name, cs, start, &search);
    if (begin < 0)
        return false;
    const qsizetype end = to.in(name, cs, search, next);
    if (end <= begin)
        return false;
    *span = {begin, end};
    return true;
}

QString withoutKind(const QString &text, Kind kind, QString *removed) {
    QString out;
    bool afterEmoji = false;
    for (const Span &span : characters(text)) {
        const QStringView c = QStringView(text).mid(span.begin, span.end - span.begin);
        const char32_t code = firstCode(c);
        const bool emoji = isEmoji(c);
        const bool letter = QChar::isLetter(code) || QChar::isMark(code), digit = QChar::isNumber(code);
        bool goes = false;
        switch (kind) {
        case Kind::Digits: goes = digit && !emoji; break;
        case Kind::Letters: goes = letter && !emoji; break;
        case Kind::Symbols: goes = !letter && !digit && !QChar::isSpace(code) && !emoji && !isJoiner(c); break;
        case Kind::Emoji: goes = emoji || (afterEmoji && isJoiner(c)); break;
        }
        afterEmoji = goes && kind == Kind::Emoji;
        (goes ? *removed : out) += c;
    }
    return out;
}

QString withoutCharacters(const QString &text, const QString &chosen, Qt::CaseSensitivity cs, QString *removed) {
    struct Range { char32_t from, to; };
    QList<Range> ranges;
    const QList<uint> codes = chosen.toUcs4();
    for (int i = 0; i < codes.size(); ++i) {
        if (i + 2 < codes.size() && codes.at(i + 1) == '-') {
            ranges << Range{qMin(codes.at(i), codes.at(i + 2)), qMax(codes.at(i), codes.at(i + 2))};
            i += 2;
        } else {
            ranges << Range{codes.at(i), codes.at(i)};
        }
    }
    const auto has = [&ranges](char32_t c) {
        return std::any_of(ranges.cbegin(), ranges.cend(), [c](const Range &r) { return c >= r.from && c <= r.to; });
    };
    QString out;
    for (const uint c : text.toUcs4()) {
        const bool goes = has(c) || (cs == Qt::CaseInsensitive && (has(QChar::toLower(c)) || has(QChar::toUpper(c))));
        (goes ? *removed : out) += QString::fromUcs4(reinterpret_cast<const char32_t *>(&c), 1);
    }
    return out;
}

QString withoutWords(const QString &text, const QStringList &words, Qt::CaseSensitivity cs, QString *removed) {
    if (words.isEmpty())
        return text;
    const QString word = anyOf(words);
    // At the start the space after it goes, otherwise the one before.
    const QRegularExpression expression(QStringLiteral("\\A(?:(%1)[\\s_]+)+|[\\s_]*(%1)").arg(word),
                                        cs == Qt::CaseSensitive ? QRegularExpression::NoPatternOption
                                                                : QRegularExpression::CaseInsensitiveOption);
    QString out;
    qsizetype at = 0;
    for (auto it = expression.globalMatch(text); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        out += QStringView(text).mid(at, m.capturedStart() - at);
        *removed += m.captured();
        at = m.capturedEnd();
    }
    return out + text.mid(at);
}

QString withoutExtraSpaces(const QString &text) {
    return text.simplified();
}

QString withoutAccents(const QString &text) {
    // Letters that aren't another with something added, as far as the
    // system knows.
    static const QHash<char32_t, QString> others{
        {U'ø', "o"}, {U'Ø', "O"}, {U'ł', "l"},  {U'Ł', "L"},  {U'đ', "d"},  {U'Đ', "D"}, {U'ð', "d"},  {U'Ð', "D"},  {U'ħ', "h"},
        {U'Ħ', "H"}, {U'ı', "i"}, {U'ß', "ss"}, {U'ẞ', "SS"}, {U'æ', "ae"}, {U'Æ', "AE"}, {U'œ', "oe"}, {U'Œ', "OE"}, {U'þ', "th"},
        {U'Þ', "Th"}, {U'ŧ', "t"}, {U'Ŧ', "T"}};
    QString out;
    for (const Span &span : characters(text)) {
        const QString c = text.mid(span.begin, span.end - span.begin);
        const char32_t code = firstCode(c);
        const QChar::Script script = QChar::script(code);
        // In other scripts the marks are part of the word.
        if (!QChar::isLetter(code) || (script != QChar::Script_Latin && script != QChar::Script_Greek)) {
            out += c;
            continue;
        }
        const QString apart = c.normalized(QString::NormalizationForm_D);
        const auto other = others.constFind(firstCode(apart));
        out += other != others.cend() ? *other : apart.left(apart.at(0).isHighSurrogate() ? 2 : 1);
    }
    return out;
}

QStringList list(const QString &text) {
    static const QRegularExpression spaces(QStringLiteral("\\s+"));
    QStringList out;
    const bool commas = text.contains(',') || text.contains(QChar(0x3001)) || text.contains(QChar(0x060c));
    static const QRegularExpression comma(QStringLiteral("[,\\x{3001}\\x{060c}]"));
    for (const QString &part : commas ? text.split(comma) : text.split(spaces))
        if (const QString word = part.trimmed(); !word.isEmpty() && !out.contains(word))
            out << word;
    return out;
}

QString spacedCapitals(const QString &text) {
    QString out;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (i > 0 && c.isUpper()) {
            const QChar before = text.at(i - 1);
            const bool lowerNext = i + 1 < text.size() && text.at(i + 1).isLower();
            if (before.isLower() || ((before.isUpper() || before.isDigit()) && lowerNext))
                out += ' ';
        }
        out += c;
    }
    return out;
}

QString capitals(const QString &text, Capitals how, const CapitalRules &rules) {
    static const QRegularExpression roman(QStringLiteral("\\A(?=.)x{0,3}(?:ix|iv|v?i{0,3})\\z"), QRegularExpression::CaseInsensitiveOption);
    const auto isApostrophe = [](QChar c) { return c == '\'' || c == QChar(0x2019); };
    struct Word {
        qsizetype begin, end;
        // What's between it and the one before ends a sentence, or a part of
        // a title.
        bool sentence = false, part = false, letters = false;
    };
    QList<Word> words;
    for (qsizetype i = 0, gap = 0; i < text.size();) {
        const auto inWord = [&](qsizetype at) {
            const QChar c = text.at(at);
            return c.isLetterOrNumber() || c.isMark() || c.isSurrogate() || (at > i && isApostrophe(c));
        };
        if (!inWord(i)) {
            ++i;
            continue;
        }
        Word word{i, i};
        while (word.end < text.size() && inWord(word.end))
            ++word.end;
        const QStringView between = QStringView(text).mid(gap, i - gap);
        for (qsizetype at = 0; at < between.size(); ++at) {
            const QChar c = between.at(at);
            const bool spaced = at + 1 < between.size() && (between.at(at + 1).isSpace() || between.at(at + 1) == '_');
            if ((c == '.' || c == '!' || c == '?' || c == QChar(0x2026)) && spaced)
                word.sentence = word.part = true;
            else if (c == ':' || c == '(' || c == '[' || c == '{' || c == QChar(0x2013) || c == QChar(0x2014) ||
                     (c == '-' && spaced && at > 0))
                word.part = true;
        }
        const QStringView own = QStringView(text).mid(word.begin, word.end - word.begin);
        word.letters = std::any_of(own.cbegin(), own.cend(), [](QChar c) { return c.isLetter(); });
        words << word;
        i = gap = word.end;
    }
    int firstLetters = -1, lastLetters = -1;
    for (int i = 0; i < words.size(); ++i)
        if (words.at(i).letters) {
            firstLetters = firstLetters < 0 ? i : firstLetters;
            lastLetters = i;
        }

    QString out;
    qsizetype at = 0;
    for (int i = 0; i < words.size(); ++i) {
        const Word &w = words.at(i);
        out += QStringView(text).mid(at, w.begin - at);
        at = w.end;
        const QString was = text.mid(w.begin, w.end - w.begin);
        const auto capitalised = [&was](bool anywhere) {
            QString word = was.toLower();
            for (QChar &c : word) {
                if (c.isLetter()) {
                    c = c.toUpper();
                    break;
                }
                if (!anywhere)
                    break;
            }
            return word;
        };
        const auto count = std::count_if(was.cbegin(), was.cend(), [](QChar c) { return c.isLetter(); });
        QString now = was.toLower();
        if (how == Capitals::Upper)
            now = was.toUpper();
        else if (rules.keepCapitals && count > 1 && was == was.toUpper())
            now = was;
        else if (rules.roman && roman.match(was).hasMatch())
            now = was.toUpper();
        else if (how == Capitals::EveryWord)
            now = capitalised(false);
        else if (how == Capitals::FirstWord || how == Capitals::Sentences)
            now = i == firstLetters ? capitalised(true) : how == Capitals::Sentences && w.sentence ? capitalised(false) : now;
        else if (how == Capitals::Title && (i == firstLetters || i == lastLetters || w.part || !rules.smallWords.contains(was, Qt::CaseInsensitive)))
            now = capitalised(false);
        out += now;
    }
    out += QStringView(text).mid(at);

    if (!rules.ownWords.isEmpty()) {
        const QRegularExpression own(anyOf(rules.ownWords), QRegularExpression::CaseInsensitiveOption);
        QString with;
        qsizetype from = 0;
        for (auto it = own.globalMatch(out); it.hasNext();) {
            const QRegularExpressionMatch m = it.next();
            with += QStringView(out).mid(from, m.capturedStart() - from);
            const qsizetype which = rules.ownWords.indexOf(m.captured(), 0, Qt::CaseInsensitive);
            with += which >= 0 ? rules.ownWords.at(which) : m.captured();
            from = m.capturedEnd();
        }
        out = with + out.mid(from);
    }
    return out;
}

bool CaseWriter::command(QChar c) {
    switch (c.unicode()) {
    case 'U':
    case 'L':
        m_all = c;
        return true;
    case 'u':
    case 'l':
        m_one = c;
        return true;
    case 'E':
        m_all = m_one = QChar();
        return true;
    default:
        return false;
    }
}

QString CaseWriter::shaped(const QString &words, bool upper, bool lower, bool upperOne, bool lowerOne) {
    QString out = upper ? words.toUpper() : lower ? words.toLower() : words;
    if (!out.isEmpty() && (upperOne || lowerOne))
        out[0] = upperOne ? out.at(0).toUpper() : out.at(0).toLower();
    return out;
}

void CaseWriter::put(const QString &text) {
    if (m_all.isNull() && m_one.isNull()) {
        m_text += text;
        return;
    }
    for (qsizetype i = 0; i < text.size();) {
        if (text.at(i) >= QChar(kFirstLater) && text.at(i) < QChar(kUpper)) {
            if (!m_all.isNull())
                m_text += QChar(m_all == 'U' ? kUpper : kLower);
            if (!m_one.isNull())
                m_text += QChar(m_one == 'u' ? kUpperOne : kLowerOne);
            m_text += text.at(i++);
        } else {
            qsizetype end = i;
            while (end < text.size() && !(text.at(end) >= QChar(kFirstLater) && text.at(end) < QChar(kUpper)))
                ++end;
            m_text += shaped(text.mid(i, end - i), m_all == 'U', m_all == 'L', m_one == 'u', m_one == 'l');
            i = end;
        }
        m_one = QChar();
    }
}

QString expand(const QString &replace, QChar sign, int pieces, const std::function<QString(int)> &piece) {
    CaseWriter out;
    for (qsizetype i = 0; i < replace.size(); ++i) {
        const QChar c = replace.at(i), next = i + 1 < replace.size() ? replace.at(i + 1) : QChar();
        if (c == sign && next.isDigit()) {
            int number = next.digitValue();
            int digits = 1;
            // \12 is the twelfth if there are that many, or else \1 and a 2.
            if (i + 2 < replace.size() && replace.at(i + 2).isDigit() && number > 0 &&
                number * 10 + replace.at(i + 2).digitValue() <= pieces) {
                number = number * 10 + replace.at(i + 2).digitValue();
                digits = 2;
            }
            if (number <= pieces) {
                out.put(piece(number));
                i += digits;
                continue;
            }
        }
        if (c == '\\' && out.command(next)) {
            ++i;
            continue;
        }
        out.put(QString(c));
    }
    return out.text();
}

} // namespace NameParts
