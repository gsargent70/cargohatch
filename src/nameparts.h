#pragma once

#include <functional>

#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

// The work on text behind Rename Several's steps: places in a name, what to
// take out of it, and its capitals. Characters are counted as people see
// them, so an emoji or a letter with an accent on it is one.
namespace NameParts {

// REN-17: which of the matches in a name count: 1 for the first, -1 for the
// last, and so on.
constexpr int kEvery = 0;
constexpr int kAtStart = 1000;
constexpr int kAtEnd = 1001;

struct Span {
    qsizetype begin = 0, end = 0;
};
// Where `what` is in `text`, one after another.
QList<Span> find(const QString &text, const QString &what, Qt::CaseSensitivity cs, int which = kEvery);

// A place in a name: so many characters from either end, or just before or
// after some text.
struct Place {
    enum class By { Start, End, Before, After };
    By by = By::Start;
    int count = 0;
    QString text{};
    // Which one of the text, as above; never kEvery.
    int which = 1;

    // Where it is, or -1. Text is looked for from `from` on; `next` gets
    // where to look for more after it.
    qsizetype in(const QString &name, Qt::CaseSensitivity cs, qsizetype from = 0, qsizetype *next = nullptr) const;
    bool isText() const { return by == By::Before || by == By::After; }
    QVariantMap toMap() const;
    static Place fromMap(const QVariantMap &map);
    bool operator==(const Place &o) const { return by == o.by && count == o.count && text == o.text && which == o.which; }
};
// From one place to another, whose text is looked for after the first; false
// if there's nothing there.
bool range(const QString &name, const Place &from, const Place &to, Qt::CaseSensitivity cs, Span *span, qsizetype start = 0,
           qsizetype *next = nullptr);

// Where the first `count` characters end.
qsizetype first(const QString &text, int count);
// Where the last `count` characters start.
qsizetype last(const QString &text, int count);

// REN-15. What's taken out is added to `removed`.
enum class Kind { Digits, Letters, Symbols, Emoji };
QString withoutKind(const QString &text, Kind kind, QString *removed);
// `characters` can have ranges in it, as a-f; a - at either end is itself.
QString withoutCharacters(const QString &text, const QString &characters, Qt::CaseSensitivity cs, QString *removed);
// Whole words only, each with the space or _ beside it.
QString withoutWords(const QString &text, const QStringList &words, Qt::CaseSensitivity cs, QString *removed);
QString withoutExtraSpaces(const QString &text);
QString withoutAccents(const QString &text);
// A list typed with spaces or commas between; with commas, an entry can have
// spaces in it.
QStringList list(const QString &text);

// REN-16: "MyHoliday" to "My Holiday", and "MyPDFFile" to "My PDF File".
QString spacedCapitals(const QString &text);

// REN-05, REN-19.
enum class Capitals { Lower, Upper, FirstWord, EveryWord, Sentences, Title };
struct CapitalRules {
    // Words in capitals already, as NASA.
    bool keepCapitals = false;
    // As in Part III; up to XXXIX, as more of them would be words.
    bool roman = false;
    // Small in a title, but for its first and last word.
    QStringList smallWords;
    // Always written as they are here.
    QStringList ownWords;
};
QString capitals(const QString &text, Capitals how, const CapitalRules &rules);

// REN-17: puts text together with \U \L \u \l and \E in it.
class CaseWriter {
public:
    // These stand before a character that's filled in later, for the
    // capitals it's to get then.
    static constexpr char16_t kUpper = 0xfdec, kLower = 0xfded, kUpperOne = 0xfdee, kLowerOne = 0xfdef;
    // The first character that isn't one to fill in later, from 0xfdd0 on.
    static constexpr char16_t kFirstLater = 0xfdd0;

    void put(const QString &text);
    // True if `c`, after a \, is one of these.
    bool command(QChar c);
    QString text() const { return m_text; }
    // The words for a character filled in later, by the marks before it.
    static QString shaped(const QString &words, bool upper, bool lower, bool upperOne, bool lowerOne);

private:
    QString m_text;
    QChar m_all, m_one;
};
// `replace` with its pieces, \1 or %1 by `sign`, and capitals filled in.
QString expand(const QString &replace, QChar sign, int pieces, const std::function<QString(int)> &piece);

} // namespace NameParts
