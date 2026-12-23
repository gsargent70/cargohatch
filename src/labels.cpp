#include "labels.h"

#include "theme.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QPainter>
#include <QPixmap>

#include <cerrno>
#include <cstring>
#include <optional>
#include <sys/xattr.h>

namespace {

const char *const kLabels = "user.xdg.tags";
const char *const kComment = "user.xdg.comment";

QString tr(const char *text) {
    return QCoreApplication::translate("Labels", text);
}

// Nothing when it couldn't be read; empty when the file hasn't got it.
std::optional<QByteArray> attribute(const QByteArray &path, const char *name) {
    // Nearly always small, or not there at all.
    char small[512];
    ssize_t size = ::getxattr(path.constData(), name, small, sizeof small);
    if (size >= 0)
        return QByteArray(small, size);
    if (errno == ENODATA)
        return QByteArray();
    // It may grow between asking its size and reading it.
    for (int tries = 0; errno == ERANGE && tries < 5; ++tries) {
        size = ::getxattr(path.constData(), name, nullptr, 0);
        if (size < 0)
            break;
        QByteArray value(size, '\0');
        size = ::getxattr(path.constData(), name, value.data(), value.size());
        if (size >= 0) {
            value.truncate(size);
            return value;
        }
    }
    return {};
}

QStringList parted(const QByteArray &value) {
    QStringList labels;
    for (const QString &part : QString::fromUtf8(value).split(',')) {
        const QString label = part.trimmed();
        if (!label.isEmpty() && !labels.contains(label))
            labels << label;
    }
    return labels;
}

QString problem(const QString &path, int error) {
    const QString name = QFileInfo(path).fileName();
    switch (error) {
    case ENOTSUP:
        return tr("%1 is on a drive that can't keep labels or comments.").arg(name);
    case ENOSPC:
    case E2BIG:
    case ERANGE:
    case EDQUOT:
        return tr("That's more than the drive can keep with %1.").arg(name);
    case EACCES:
    case EPERM:
    case EROFS:
        return tr("You aren't allowed to change %1.").arg(name);
    case ENOENT:
        return tr("%1 is no longer there.").arg(name);
    default:
        return tr("%1 couldn't be changed: %2.").arg(name, QString::fromLocal8Bit(std::strerror(error)));
    }
}

QMutex s_mutex;
std::optional<QList<Labels::Label>> s_labels; // those taken off the list too

} // namespace

FileNotes FileNotes::read(const QString &path) {
    const QByteArray file = QFile::encodeName(path);
    FileNotes notes;
    const std::optional<QByteArray> labels = attribute(file, kLabels);
    // A drive without them needn't be asked twice.
    if (!labels) {
        notes.sure = errno == ENOTSUP;
        return notes;
    }
    notes.labels = parted(*labels);
    const std::optional<QByteArray> comment = attribute(file, kComment);
    notes.sure = comment || errno == ENOTSUP;
    notes.comment = QString::fromUtf8(comment.value_or(QByteArray()));
    return notes;
}

bool FileNotes::write(const QString &path, const FileTags::Values &changes, QString *error, FileTags::Values *before) {
    const QByteArray file = QFile::encodeName(path);
    const auto set = [&](const QString &key, const char *name, const QByteArray &value) {
        const std::optional<QByteArray> now = attribute(file, name);
        if (!now) {
            *error = problem(path, errno);
            return false;
        }
        if (*now == value)
            return true;
        const int done = value.isEmpty() ? ::removexattr(file.constData(), name)
                                         : ::setxattr(file.constData(), name, value.constData(), size_t(value.size()), 0);
        if (done != 0 && !(value.isEmpty() && errno == ENODATA)) {
            *error = problem(path, errno);
            return false;
        }
        if (before) {
            if (key == QLatin1String("labels"))
                before->insert(key, parted(*now));
            else
                before->insert(key, now->isEmpty() ? QStringList() : QStringList{QString::fromUtf8(*now)});
        }
        return true;
    };
    if (changes.contains("labels") && !set("labels", kLabels, changes.value("labels").join(',').toUtf8()))
        return false;
    if (changes.contains("comment") && !set("comment", kComment, changes.value("comment").join('\n').toUtf8()))
        return false;
    return true;
}

QStringList Labels::colors() {
    return Theme::hueNames() << QStringLiteral("grey");
}

QString Labels::colorTitle(const QString &color) {
    if (color == QLatin1String("grey"))
        return tr("Grey");
    // What themes call magenta is purple in most.
    return color == QLatin1String("magenta") ? tr("Purple") : Theme::hueLabel(color);
}

QColor Labels::color(const QString &color) {
    // Not the theme's: in some, two of these look the same, and a label is
    // told by its colour. These read on light and dark alike.
    static const QHash<QString, QColor> colors{
        {"red", QColor("#e5484d")},  {"orange", QColor("#f08c2e")}, {"yellow", QColor("#f0c52e")},  {"green", QColor("#3fae5a")},
        {"cyan", QColor("#22b8c4")}, {"blue", QColor("#3b82f6")},   {"magenta", QColor("#a35bd6")}, {"grey", QColor("#8c8c8c")},
    };
    return colors.value(color, colors.value("grey"));
}

QList<Labels::Label> Labels::starting() {
    QList<Label> labels;
    for (const char *color : {"red", "orange", "yellow", "green", "blue", "magenta", "grey"})
        labels << Label{colorTitle(color), color, {}};
    return labels;
}

namespace {
QList<Labels::Label> everyLabel() {
    const QMutexLocker lock(&s_mutex);
    if (!s_labels)
        s_labels = Labels::starting();
    return *s_labels;
}
} // namespace

QList<Labels::Label> Labels::all() {
    QList<Label> labels = everyLabel();
    labels.removeIf([](const Label &label) { return label.removed; });
    return labels;
}

void Labels::setAll(const QList<Label> &labels) {
    const QMutexLocker lock(&s_mutex);
    s_labels = labels;
}

QString Labels::nameNow(const QString &onFile) {
    const QList<Label> labels = everyLabel();
    for (const Label &label : labels)
        if (label.name == onFile)
            return onFile;
    for (const Label &label : labels)
        if (label.was.contains(onFile))
            return label.name;
    return onFile;
}

QStringList Labels::namesNow(const QStringList &onFile) {
    QStringList names;
    for (const QString &label : onFile)
        if (const QString now = nameNow(label); !names.contains(now))
            names << now;
    return names;
}

bool Labels::has(const QStringList &onFile, const QString &name) {
    return std::any_of(onFile.cbegin(), onFile.cend(), [&name](const QString &label) { return nameNow(label) == name; });
}

QStringList Labels::with(const QStringList &onFile, const QString &name, bool on) {
    QStringList labels;
    for (const QString &label : onFile)
        if (on || nameNow(label) != name)
            labels << label;
    if (on && !has(labels, name))
        labels << name;
    return labels;
}

int Labels::place(const QString &name) {
    const QList<Label> labels = all();
    for (int i = 0; i < labels.size(); ++i)
        if (labels.at(i).name == name)
            return i;
    return int(labels.size());
}

QColor Labels::colorOf(const QString &name) {
    const QList<Label> labels = all();
    for (const Label &label : labels)
        if (label.name == name)
            return color(label.color);
    return {};
}

void Labels::drawDot(QPainter *painter, const QRectF &rect, const QColor &color, const QColor &edge) {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    if (color.isValid()) {
        painter->setPen(QPen(edge, 1));
        painter->setBrush(color);
        painter->drawEllipse(rect);
    } else {
        painter->setPen(QPen(QColor(0x8c, 0x8c, 0x8c), 1.5));
        painter->setBrush(edge);
        painter->drawEllipse(rect.adjusted(1, 1, -1, -1));
    }
    painter->restore();
}

QIcon Labels::icon(const QString &name, bool ticked) {
    QIcon icon;
    for (const int ratio : {1, 2}) {
        QPixmap picture(16 * ratio, 16 * ratio);
        picture.setDevicePixelRatio(ratio);
        picture.fill(Qt::transparent);
        QPainter painter(&picture);
        const QColor color = colorOf(name);
        drawDot(&painter, ticked ? QRectF(1, 1, 14, 14) : QRectF(2.5, 2.5, 11, 11), color, Qt::transparent);
        if (ticked) {
            painter.setRenderHint(QPainter::Antialiasing);
            const bool dark = color.isValid() && qGray(color.rgb()) > 150;
            painter.setPen(QPen(color.isValid() ? (dark ? Qt::black : Qt::white) : QColor(0x8c, 0x8c, 0x8c), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.drawPolyline(QPolygonF({QPointF(4.8, 8.2), QPointF(7.2, 10.6), QPointF(11.4, 5.6)}));
        }
        painter.end();
        icon.addPixmap(picture);
    }
    return icon;
}

QString Labels::cleaned(const QString &name) {
    QString clean = name;
    clean.replace(',', ' ');
    return clean.simplified().left(100);
}

QString Labels::toText(const QList<Label> &labels) {
    QJsonArray list;
    for (const Label &label : labels) {
        QJsonObject one{{"name", label.name}, {"color", label.color}};
        if (!label.was.isEmpty())
            one["was"] = QJsonArray::fromStringList(label.was);
        if (label.removed)
            one["removed"] = true;
        list << one;
    }
    return QString::fromUtf8(QJsonDocument(list).toJson(QJsonDocument::Compact));
}

QList<Labels::Label> Labels::fromText(const QString &text) {
    QList<Label> labels;
    QStringList names;
    for (const QJsonValue &value : QJsonDocument::fromJson(text.toUtf8()).array()) {
        Label label;
        label.name = cleaned(value["name"].toString());
        label.color = value["color"].toString();
        if (!colors().contains(label.color))
            label.color = QStringLiteral("grey");
        for (const QJsonValue &was : value["was"].toArray())
            label.was << was.toString();
        label.removed = value["removed"].toBool();
        if (label.name.isEmpty() || names.contains(label.name))
            continue;
        names << label.name;
        labels << label;
    }
    return labels;
}
