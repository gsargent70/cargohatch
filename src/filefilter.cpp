#include "filefilter.h"

#include "archives.h"
#include "filemodel.h"
#include "finder.h"
#include "selectpattern.h"
#include "textmatch.h"

#include <QCollator>
#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMimeDatabase>
#include <QSettings>
#include <QUrl>

#include <optional>

namespace {

// Deep enough for any filter made by hand; a file made to nest for ever
// stops here.
constexpr int kDeepest = 32;

const char *const kWhats[] = {"group",   "name",     "kind",      "type",    "size", "modified",
                              "created", "accessed", "attribute", "content", "saved", "label", "comment"};
const char *const kOps[] = {"all",     "any",    "wildcards", "contains", "regex",  "is",   "atleast",
                            "atmost",  "exactly", "inthelast", "on",       "before", "after"};
const char *const kUnits[] = {"minutes", "hours", "days", "weeks", "months", "years"};
static_assert(std::size(kWhats) == size_t(FileFilter::What::Count));
static_assert(std::size(kOps) == size_t(FileFilter::Op::Count));
static_assert(std::size(kUnits) == size_t(FileFilter::Unit::Count));

template <size_t N> int indexOf(const char *const (&ids)[N], const QString &id) {
    for (size_t i = 0; i < N; ++i)
        if (id == QLatin1String(ids[i]))
            return int(i);
    return -1;
}

QString tr(const char *text) {
    return QCoreApplication::translate("FileFilter", text);
}

bool isDate(FileFilter::What what) {
    return what == FileFilter::What::Modified || what == FileFilter::What::Created ||
           what == FileFilter::What::Accessed;
}

// Whether `op` means anything for `what`.
bool fits(FileFilter::What what, FileFilter::Op op) {
    using What = FileFilter::What;
    using Op = FileFilter::Op;
    switch (what) {
    case What::Group:
        return op == Op::All || op == Op::Any;
    case What::Name:
        return op == Op::Wildcards || op == Op::Contains || op == Op::Regex;
    case What::Kind:
    case What::Type:
    case What::Attribute:
    case What::Saved:
    case What::Label:
        return op == Op::Is;
    case What::Size:
        return op == Op::AtLeast || op == Op::AtMost || op == Op::Exactly;
    case What::Modified:
    case What::Created:
    case What::Accessed:
        return op == Op::InTheLast || op == Op::On || op == Op::Before || op == Op::After;
    case What::Content:
    case What::Comment:
        return op == Op::Contains || op == Op::Regex;
    case What::Count:
        break;
    }
    return false;
}

SelectPattern wildcards(const FileFilter &rule) {
    SelectPattern p;
    p.text = rule.text;
    p.matchCase = rule.matchCase;
    return p;
}

QDateTime before(const QDateTime &now, qint64 number, FileFilter::Unit unit) {
    const int n = int(qBound(qint64(0), number, qint64(100000)));
    switch (unit) {
    case FileFilter::Unit::Minutes:
        return now.addSecs(-qint64(n) * 60);
    case FileFilter::Unit::Hours:
        return now.addSecs(-qint64(n) * 3600);
    case FileFilter::Unit::Days:
        return now.addDays(-n);
    case FileFilter::Unit::Weeks:
        return now.addDays(-qint64(n) * 7);
    case FileFilter::Unit::Months:
        return now.addMonths(-n);
    case FileFilter::Unit::Years:
    case FileFilter::Unit::Count:
        break;
    }
    return now.addYears(-n);
}

} // namespace

// --- Kinds of file ---------------------------------------------------------

QStringList FileTypes::ids() {
    return {"picture", "music", "video", "document", "text", "archive", "program"};
}

QString FileTypes::title(const QString &id) {
    if (id == QLatin1String("picture"))
        return tr("Pictures");
    if (id == QLatin1String("music"))
        return tr("Music");
    if (id == QLatin1String("video"))
        return tr("Videos");
    if (id == QLatin1String("document"))
        return tr("Documents");
    if (id == QLatin1String("text"))
        return tr("Text");
    if (id == QLatin1String("archive"))
        return tr("Archives");
    if (id == QLatin1String("program"))
        return tr("Programs");
    return id;
}

bool FileTypes::matches(const QString &id, const QString &mime) {
    if (id == QLatin1String("picture"))
        return mime.startsWith(QLatin1String("image/"));
    if (id == QLatin1String("music"))
        return mime.startsWith(QLatin1String("audio/"));
    if (id == QLatin1String("video"))
        return mime.startsWith(QLatin1String("video/"));
    if (id == QLatin1String("archive"))
        return Archives::isArchiveType(mime);
    const auto inherits = [&mime](const char *parent) {
        return QMimeDatabase().mimeTypeForName(mime).inherits(QLatin1String(parent));
    };
    if (id == QLatin1String("document")) {
        static const QStringList starts{"application/vnd.oasis.opendocument.",
                                        "application/vnd.openxmlformats-officedocument.",
                                        "application/vnd.ms-excel",
                                        "application/vnd.ms-powerpoint",
                                        "application/vnd.ms-word",
                                        "application/vnd.apple."};
        static const QStringList whole{"application/pdf",          "application/msword",
                                       "application/rtf",          "text/rtf",
                                       "application/epub+zip",     "application/postscript",
                                       "application/x-mobipocket-ebook", "image/vnd.djvu",
                                       "image/vnd.djvu+multipage"};
        for (const QString &start : starts)
            if (mime.startsWith(start))
                return true;
        return whole.contains(mime);
    }
    if (id == QLatin1String("text"))
        return inherits("text/plain");
    if (id == QLatin1String("program"))
        return inherits("application/x-executable") || inherits("application/x-sharedlib") ||
               inherits("application/x-shellscript") || inherits("application/vnd.appimage") ||
               inherits("application/x-ms-dos-executable") || inherits("application/x-msdownload") ||
               inherits("application/vnd.microsoft.portable-executable");
    return false;
}

// --- The filter ------------------------------------------------------------

bool FileFilter::operator==(const FileFilter &o) const {
    return what == o.what && op == o.op && negate == o.negate && text == o.text && matchCase == o.matchCase &&
           wholeWords == o.wholeWords && number == o.number && unit == o.unit && date == o.date && rules == o.rules;
}

QString FileFilter::error(const Lookup &lookup) const {
    return errorWithin(lookup, {}, 0);
}

QString FileFilter::errorWithin(const Lookup &lookup, const QStringList &inside, int depth) const {
    if (depth > kDeepest)
        return tr("The filter has too many groups inside each other.");
    if (!fits(what, op))
        return tr("The filter has a rule that isn't understood.");
    switch (what) {
    case What::Group:
        for (const FileFilter &rule : rules) {
            const QString wrong = rule.errorWithin(lookup, inside, depth + 1);
            if (!wrong.isEmpty())
                return wrong;
        }
        return {};
    case What::Name:
        if (text.trimmed().isEmpty())
            return tr("Type a name to match.");
        if (op == Op::Regex) {
            const QRegularExpression re(text);
            if (!re.isValid())
                return tr("The name isn't a valid regular expression: %1").arg(re.errorString());
        }
        return op == Op::Wildcards ? wildcards(*this).error() : QString();
    case What::Label:
        return {};
    case What::Content:
    case What::Comment:
        if (text.isEmpty())
            return tr("Type the text to look for.");
        if (op == Op::Regex) {
            const QRegularExpression re = TextMatch{text, true, matchCase, wholeWords}.pattern();
            if (!re.isValid())
                return tr("The text isn't a valid regular expression: %1").arg(re.errorString());
        }
        return {};
    case What::Kind:
        return QStringList{"file", "folder", "link"}.contains(text)
                   ? QString()
                   : tr("The filter has a rule that isn't understood.");
    case What::Attribute:
        return QStringList{"hidden", "readonly", "executable", "empty", "broken"}.contains(text)
                   ? QString()
                   : tr("The filter has a rule that isn't understood.");
    case What::Type:
        return FileTypes::ids().contains(text) ? QString() : tr("The filter has a rule that isn't understood.");
    case What::Size:
        return number >= 0 ? QString() : tr("The filter has a rule that isn't understood.");
    case What::Modified:
    case What::Created:
    case What::Accessed:
        return op == Op::InTheLast || date.isValid() ? QString() : tr("Choose a date.");
    case What::Saved: {
        if (text.isEmpty())
            return tr("Choose a saved filter.");
        if (inside.contains(text))
            return tr("The saved filter “%1” uses itself.").arg(text);
        FileFilter saved;
        if (!lookup || !lookup(text, &saved))
            return tr("There's no saved filter called “%1”.").arg(text);
        return saved.errorWithin(lookup, inside + QStringList{text}, depth + 1);
    }
    case What::Count:
        break;
    }
    return {};
}

FileFilter FileFilter::expanded(const Lookup &lookup) const {
    FileFilter full = *this;
    full.rules.clear();
    for (const FileFilter &rule : rules)
        full.rules << rule.expanded(lookup);
    if (what != What::Saved)
        return full;
    FileFilter saved;
    if (!lookup || !lookup(text, &saved))
        return full;
    full = {};
    full.negate = negate;
    full.rules << saved.expanded(lookup);
    return full;
}

int FileFilter::ruleCount() const {
    if (what != What::Group)
        return 1;
    int count = 0;
    for (const FileFilter &rule : rules)
        count += rule.ruleCount();
    return count;
}

QStringList FileFilter::savedNames() const {
    QStringList names;
    if (what == What::Saved)
        names << text;
    for (const FileFilter &rule : rules)
        names << rule.savedNames();
    names.removeDuplicates();
    return names;
}

QJsonObject FileFilter::toJson() const {
    QJsonObject json{{"rule", QLatin1String(kWhats[int(what)])}, {"is", QLatin1String(kOps[int(op)])}};
    if (negate)
        json["not"] = true;
    if (!text.isEmpty())
        json["text"] = text;
    if (matchCase)
        json["case"] = true;
    if (wholeWords)
        json["words"] = true;
    if (what == What::Size || (isDate(what) && op == Op::InTheLast))
        json["number"] = number;
    if (isDate(what)) {
        if (op == Op::InTheLast)
            json["unit"] = QLatin1String(kUnits[int(unit)]);
        else
            json["date"] = date.toString(Qt::ISODate);
    }
    if (what == What::Group) {
        QJsonArray list;
        for (const FileFilter &rule : rules)
            list << rule.toJson();
        json["rules"] = list;
    }
    return json;
}

bool FileFilter::fromJson(const QJsonObject &json, FileFilter *filter) {
    const std::function<bool(const QJsonObject &, FileFilter *, int)> read = [&read](const QJsonObject &from,
                                                                                    FileFilter *to, int depth) {
        static const QStringList known{"rule", "is", "not", "text", "case", "words", "number", "unit", "date", "rules"};
        if (depth > kDeepest)
            return false;
        for (const QString &key : from.keys())
            if (!known.contains(key))
                return false;
        const int what = indexOf(kWhats, from.value("rule").toString());
        const int op = indexOf(kOps, from.value("is").toString());
        if (what < 0 || op < 0 || !fits(What(what), Op(op)))
            return false;
        FileFilter f;
        f.what = What(what);
        f.op = Op(op);
        f.negate = from.value("not").toBool();
        f.text = from.value("text").toString();
        f.matchCase = from.value("case").toBool();
        f.wholeWords = from.value("words").toBool();
        f.number = from.value("number").toInteger();
        if (from.contains("unit")) {
            const int unit = indexOf(kUnits, from.value("unit").toString());
            if (unit < 0)
                return false;
            f.unit = Unit(unit);
        }
        f.date = QDate::fromString(from.value("date").toString(), Qt::ISODate);
        if (from.contains("rules") && !from.value("rules").isArray())
            return false;
        for (const QJsonValue &value : from.value("rules").toArray()) {
            FileFilter rule;
            if (!value.isObject() || !read(value.toObject(), &rule, depth + 1))
                return false;
            f.rules << rule;
        }
        *to = f;
        return true;
    };
    return read(json, filter, 0);
}

QString FileFilter::toText() const {
    return isEmpty() ? QString() : QString::fromUtf8(QJsonDocument(toJson()).toJson(QJsonDocument::Compact));
}

bool FileFilter::fromText(const QString &text, FileFilter *filter) {
    if (text.isEmpty()) {
        *filter = {};
        return true;
    }
    const QJsonDocument json = QJsonDocument::fromJson(text.toUtf8());
    return json.isObject() && fromJson(json.object(), filter);
}

// --- Matching --------------------------------------------------------------

struct FileFilter::Matcher::Node {
    FileFilter rule;
    QList<QRegularExpression> patterns;
    QDateTime from, until;
    // The rules of a group, the quickest to answer first.
    QList<std::shared_ptr<const Node>> below;
    // 0 from the list alone, 1 a look at the disk, 2 reads the file.
    int cost = 0;

    // Nothing when it can't be known.
    std::optional<bool> matches(const FileEntry &e, const QString &path, const std::atomic<bool> *stop) const {
        const std::optional<bool> found = answer(e, path, stop);
        return found ? std::optional<bool>(*found != rule.negate) : found;
    }

    std::optional<bool> answer(const FileEntry &e, const QString &path, const std::atomic<bool> *stop) const {
        switch (rule.what) {
        case What::Group: {
            // One answer can settle it: a no for All, a yes for Any.
            const bool all = rule.op == Op::All;
            bool unknown = false;
            for (const auto &node : below) {
                const std::optional<bool> found = node->matches(e, path, stop);
                if (!found)
                    unknown = true;
                else if (*found != all)
                    return !all;
            }
            if (unknown)
                return {};
            return all || below.isEmpty();
        }
        case What::Name:
            return std::any_of(patterns.cbegin(), patterns.cend(),
                               [&e](const QRegularExpression &re) { return re.match(e.leaf()).hasMatch(); });
        case What::Kind:
            if (rule.text == QLatin1String("link"))
                return e.isLink;
            return e.isDir == (rule.text == QLatin1String("folder"));
        case What::Type:
            return !e.isDir && FileTypes::matches(rule.text, e.mimeName);
        case What::Size:
            if (e.isDir)
                return {};
            return rule.op == Op::AtLeast  ? e.size >= rule.number
                   : rule.op == Op::AtMost ? e.size <= rule.number
                                           : e.size == rule.number;
        case What::Modified:
            return inTime(e.modified);
        case What::Created:
            return inTime(e.created);
        case What::Accessed:
            return inTime(e.accessed);
        case What::Attribute:
            return attribute(e, path);
        case What::Content: {
            if (e.isDir)
                return {};
            QString archive, inner;
            if (Archives::split(path, &archive, &inner) && !inner.isEmpty()) {
                QString error;
                bool whole = false;
                if (TextMatch::in(patterns.first(), Archives::read(archive, inner, 64 << 20, &error, &whole)))
                    return true;
                return error.isEmpty() && whole ? std::optional<bool>(false) : std::nullopt;
            }
            if (!QFileInfo(path).isFile())
                return {};
            return TextMatch::inFile(patterns.first(), path, stop);
        }
        case What::Label:
        case What::Comment: {
            const FileNotes notes = e.notesRead ? e.notes : FileNotes::read(path);
            if (!notes.sure)
                return {};
            if (rule.what == What::Comment)
                return patterns.first().match(notes.comment).hasMatch();
            return rule.text.isEmpty() ? !notes.labels.isEmpty() : Labels::has(notes.labels, Labels::nameNow(rule.text));
        }
        case What::Saved:
        case What::Count:
            break;
        }
        return {};
    }

    // From `from` on, up to but not at `until`; either may be open.
    std::optional<bool> inTime(const QDateTime &time) const {
        if (!time.isValid())
            return {};
        return (!from.isValid() || time >= from) && (!until.isValid() || time < until);
    }

    std::optional<bool> attribute(const FileEntry &e, const QString &path) const {
        if (rule.text == QLatin1String("hidden"))
            return e.isHidden || e.isListedHidden;
        if (rule.text == QLatin1String("readonly")) {
            // A link to nothing has no permissions to ask about.
            if (e.isLink && !e.permissions)
                return {};
            // What's in an archive belongs to no one here.
            return !(e.permissions & (Archives::isInside(path) ? QFile::WriteOwner : QFile::WriteUser));
        }
        if (rule.text == QLatin1String("executable"))
            return !e.isDir && (e.permissions & (QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther));
        if (rule.text == QLatin1String("empty"))
            return e.isDir ? Finder::isEmptyFolder(path, false) : e.size == 0;
        return e.isLink && !e.isDir && !QFileInfo::exists(path);
    }
};

FileFilter::Matcher::Matcher(const FileFilter &filter, const Lookup &lookup, const QDateTime &now) {
    if (!filter.error(lookup).isEmpty())
        return;
    const std::function<std::shared_ptr<const Node>(const FileFilter &)> build = [&](const FileFilter &rule) {
        auto node = std::make_shared<Node>();
        node->rule = rule;
        node->rule.rules.clear();
        switch (rule.what) {
        case What::Group:
            for (const FileFilter &child : rule.rules)
                node->below << build(child);
            break;
        case What::Name:
            if (rule.op == Op::Wildcards)
                node->patterns = wildcards(rule).expressions();
            else
                node->patterns << QRegularExpression(
                    rule.op == Op::Contains ? QRegularExpression::escape(rule.text) : rule.text,
                    rule.matchCase ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption);
            break;
        case What::Content:
            node->patterns << TextMatch{rule.text, rule.op == Op::Regex, rule.matchCase, rule.wholeWords}.pattern();
            node->cost = 2;
            break;
        case What::Comment:
            node->patterns << TextMatch{rule.text, rule.op == Op::Regex, rule.matchCase, rule.wholeWords}.pattern();
            node->cost = 1;
            break;
        case What::Label:
            node->cost = 1;
            break;
        case What::Attribute:
            if (rule.text == QLatin1String("empty") || rule.text == QLatin1String("broken"))
                node->cost = 1;
            break;
        case What::Modified:
        case What::Created:
        case What::Accessed:
            if (rule.op == Op::InTheLast)
                node->from = before(now, rule.number, rule.unit);
            else if (rule.op != Op::Before)
                node->from = (rule.op == Op::On ? rule.date : rule.date.addDays(1)).startOfDay();
            if (rule.op == Op::On)
                node->until = rule.date.addDays(1).startOfDay();
            else if (rule.op == Op::Before)
                node->until = rule.date.startOfDay();
            break;
        default:
            break;
        }
        for (const auto &child : std::as_const(node->below))
            node->cost = qMax(node->cost, child->cost);
        std::stable_sort(node->below.begin(), node->below.end(),
                         [](const auto &a, const auto &b) { return a->cost < b->cost; });
        return std::shared_ptr<const Node>(node);
    };
    m_root = build(filter.expanded(lookup));
}

bool FileFilter::Matcher::matches(const FileEntry &entry, const QString &path, const std::atomic<bool> *stop) const {
    return m_root && m_root->matches(entry, path, stop).value_or(false);
}

// --- Saved filters ---------------------------------------------------------

namespace {

QString key(const QString &name) {
    // A user's name may hold "/" or other characters settings keys treat
    // specially.
    return "savedFilters/" + QString::fromLatin1(QUrl::toPercentEncoding(name));
}

// Every name in `filter` that `to` holds, changed to what it says.
void renameSaved(FileFilter *filter, const QHash<QString, QString> &to) {
    if (filter->what == FileFilter::What::Saved)
        filter->text = to.value(filter->text, filter->text);
    for (FileFilter &rule : filter->rules)
        renameSaved(&rule, to);
}

} // namespace

QStringList SavedFilters::names(QSettings &settings) {
    QStringList list;
    settings.beginGroup("savedFilters");
    for (const QString &name : settings.childKeys())
        list << QUrl::fromPercentEncoding(name.toLatin1());
    settings.endGroup();
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(list.begin(), list.end(), collator);
    return list;
}

bool SavedFilters::load(QSettings &settings, const QString &name, FileFilter *filter) {
    return settings.contains(key(name)) && FileFilter::fromText(settings.value(key(name)).toString(), filter);
}

void SavedFilters::save(QSettings &settings, const QString &name, const FileFilter &filter) {
    settings.setValue(key(name), filter.toText());
    settings.sync();
}

void SavedFilters::remove(QSettings &settings, const QString &name) {
    settings.remove(key(name));
    settings.sync();
}

FileFilter::Lookup SavedFilters::lookup(QSettings &settings) {
    return [&settings](const QString &name, FileFilter *filter) { return load(settings, name, filter); };
}

QByteArray SavedFilters::exported(QSettings &settings, const QStringList &names) {
    QStringList all = names;
    QJsonObject filters;
    for (int i = 0; i < all.size(); ++i) {
        FileFilter filter;
        if (!load(settings, all.at(i), &filter))
            continue;
        filters[all.at(i)] = filter.toJson();
        for (const QString &used : filter.savedNames())
            if (!all.contains(used))
                all << used;
    }
    return QJsonDocument(QJsonObject{{"cargohatch", "filters"}, {"version", 1}, {"filters", filters}}).toJson();
}

QStringList SavedFilters::import(QSettings &settings, const QByteArray &data, QString *error) {
    const QJsonObject json = QJsonDocument::fromJson(data).object();
    const QJsonObject filters = json.value("filters").toObject();
    if (json.value("cargohatch").toString() != QLatin1String("filters") || filters.isEmpty()) {
        *error = tr("This isn't a file of CargoHatch filters.");
        return {};
    }
    QList<QPair<QString, FileFilter>> incoming;
    for (auto it = filters.begin(); it != filters.end(); ++it) {
        FileFilter filter;
        if (!FileFilter::fromJson(it.value().toObject(), &filter)) {
            *error = tr("The filter “%1” has a rule that isn't understood. It may come from a newer CargoHatch.")
                         .arg(it.key());
            return {};
        }
        incoming << qMakePair(it.key(), filter);
    }
    QStringList taken = names(settings);
    QHash<QString, QString> renamed;
    for (const auto &[name, filter] : std::as_const(incoming)) {
        FileFilter mine;
        QString here = name;
        if (taken.contains(name) && !(load(settings, name, &mine) && mine == filter))
            for (int n = 2; taken.contains(here) || filters.contains(here); ++n)
                here = QStringLiteral("%1 (%2)").arg(name).arg(n);
        renamed[name] = here;
        taken << here;
    }
    QStringList added;
    for (auto &[name, filter] : incoming) {
        renameSaved(&filter, renamed);
        save(settings, renamed.value(name), filter);
        added << renamed.value(name);
    }
    return added;
}
