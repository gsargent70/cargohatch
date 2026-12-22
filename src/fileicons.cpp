#include "fileicons.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QHash>
#include <QIconEngine>
#include <QImageReader>
#include <QMimeDatabase>
#include <QMimeType>
#include <QPainter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>

namespace {

// Up to this size the theme's own small pictures are used: they are drawn
// for it, dot by dot.
constexpr int kSmall = 16;
constexpr int kLarge = 48;
// How large a picture of the user's own is kept.
constexpr int kKept = 256;
constexpr qint64 kLargestDrawing = 4 * 1024 * 1024;
const QLatin1String kPicture("picture:");

class DrawnIcon : public QIconEngine {
public:
    // `base` is used for the small sizes, unless it's null.
    DrawnIcon(const QIcon &base, const QByteArray &picture, const QByteArray &format = "svg")
        : m_base(base), m_picture(picture), m_format(format) {}

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override {
        const qreal ratio = painter->device() ? painter->device()->devicePixelRatio() : 1.0;
        painter->drawPixmap(rect, pixmap(rect.size() * ratio, mode, state));
    }

    // In the device's own pixels; QIcon sets the ratio.
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override {
        if (size.isEmpty())
            return {};
        if (!m_base.isNull() && qMax(size.width(), size.height()) <= kSmall)
            return m_base.pixmap(size, 1.0, mode, state);
        auto it = m_drawn.constFind(size);
        if (it == m_drawn.constEnd())
            it = m_drawn.insert(size, draw(size));
        if (it->isNull())
            return m_base.pixmap(size, 1.0, mode, state);
        // Dimmed by the style, as other icons are.
        return mode == QIcon::Disabled ? QIcon(*it).pixmap(size, 1.0, mode, state) : *it;
    }

    QSize actualSize(const QSize &size, QIcon::Mode, QIcon::State) override { return size; }
    QList<QSize> availableSizes(QIcon::Mode, QIcon::State) override {
        QList<QSize> sizes;
        for (const int side : {16, 22, 32, 48, 64, 128, 256})
            sizes << QSize(side, side);
        return sizes;
    }
    QString iconName() override { return m_base.name(); }
    bool isNull() override { return false; }
    QString key() const override { return QStringLiteral("CargoHatchDrawnIcon"); }
    QIconEngine *clone() const override { return new DrawnIcon(*this); }

private:
    QPixmap draw(const QSize &size) {
        QBuffer buffer(&m_picture);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer, m_format);
        const QSize full = reader.size();
        if (!full.isValid())
            return {};
        const QSize fitted = full.scaled(size, Qt::KeepAspectRatio);
        reader.setScaledSize(fitted);
        const QImage drawn = reader.read();
        if (drawn.isNull() || fitted == size)
            return QPixmap::fromImage(drawn);
        QPixmap square(size);
        square.fill(Qt::transparent);
        QPainter painter(&square);
        painter.drawImage((size.width() - fitted.width()) / 2, (size.height() - fitted.height()) / 2, drawn);
        return square;
    }

    QIcon m_base;
    QByteArray m_picture;
    QByteArray m_format;
    QHash<QSize, QPixmap> m_drawn;
};

// The theme, then those it builds on, nearest first.
QStringList themeChain() {
    QStringList chain{QIcon::themeName()};
    for (int i = 0; i < chain.size(); ++i) {
        for (const QString &path : QIcon::themeSearchPaths()) {
            const QString index = path + '/' + chain.at(i) + "/index.theme";
            if (!QFile::exists(index))
                continue;
            const QSettings theme(index, QSettings::IniFormat);
            for (const QString &parent : theme.value("Icon Theme/Inherits").toStringList())
                if (!parent.trimmed().isEmpty() && !chain.contains(parent.trimmed()))
                    chain << parent.trimmed();
            break;
        }
    }
    return chain;
}

QString findDrawing(const QString &name) {
    for (const QString &theme : themeChain()) {
        bool otherForm = false;
        for (const QString &path : QIcon::themeSearchPaths()) {
            const QDir root(path + '/' + theme);
            if (theme.isEmpty() || !root.exists())
                continue;
            const QDir scalable(root.filePath("scalable"));
            for (const QString &context : scalable.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                const QString file = scalable.filePath(context + '/' + name + ".svg");
                if (QFile::exists(file))
                    return file;
            }
            for (const QString &size : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                const QDir sized(root.filePath(size));
                for (const QString &context : sized.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
                    for (const char *suffix : {".png", ".svg"})
                        otherForm = otherForm || QFile::exists(sized.filePath(context + '/' + name + suffix));
            }
        }
        if (otherForm)
            return {};
    }
    return {};
}

} // namespace

QString FileIcons::drawingOf(const QString &name) {
    if (name.isEmpty() || name.contains('/'))
        return {};
    // Looked up once per theme; only ever used by the GUI thread, as icons are.
    static QHash<QString, QString> found;
    const QString key = QIcon::themeSearchPaths().join(':') + '\n' + QIcon::themeName() + '\n' + name;
    auto it = found.constFind(key);
    if (it == found.constEnd())
        it = found.insert(key, findDrawing(name));
    return *it;
}

QByteArray FileIcons::drawable(const QByteArray &svg) {
    if (!svg.contains("<clipPath"))
        return svg;
    QString text = QString::fromUtf8(svg);
    // Clips become masks. Something can only have one mask, so first the
    // masks that just make it paler (Adwaita's shadows, all of one opacity)
    // become an opacity.
    static const QRegularExpression paler(
        R"re(<mask\s[^>]*\bid="([^"]+)"[^>]*>\s*<g filter="[^"]*">\s*<(?:rect|path)\s[^>]*\bfill-opacity="([0-9.]+)"[^>]*/>\s*</g>\s*</mask>)re");
    QList<QRegularExpressionMatch> masks;
    for (auto it = paler.globalMatch(text); it.hasNext();)
        masks << it.next();
    for (const QRegularExpressionMatch &mask : std::as_const(masks)) {
        text.replace(QStringLiteral("mask=\"url(#%1)\"").arg(mask.captured(1)),
                     QStringLiteral("opacity=\"%1\"").arg(mask.captured(2)));
        text.remove(mask.captured(0));
    }
    text.replace("<clipPath ", "<mask fill=\"#fff\" ");
    text.replace("</clipPath>", "</mask>");
    text.replace("clip-path=\"url(", "mask=\"url(");
    return text.toUtf8();
}

QIcon FileIcons::sharp(const QIcon &icon) {
    const QString drawing = drawingOf(icon.name());
    if (drawing.isEmpty())
        return icon;
    static QHash<QString, QIcon> made;
    auto it = made.constFind(drawing);
    if (it != made.constEnd())
        return *it;
    QFile file(drawing);
    if (!file.open(QIODevice::ReadOnly))
        return icon;
    return *made.insert(drawing, QIcon(new DrawnIcon(icon, drawable(file.readAll()))));
}

QIcon FileIcons::themed(const QString &name, const QIcon &fallback) {
    const QIcon icon = QIcon::fromTheme(name);
    return icon.isNull() ? fallback : sharp(icon);
}

QIcon FileIcons::folder() {
    return sharp(QFileIconProvider().icon(QFileIconProvider::Folder));
}

QIcon FileIcons::file() {
    return sharp(QFileIconProvider().icon(QFileIconProvider::File));
}

QIcon FileIcons::forType(const QMimeType &mime, const Lookup &lookup) {
    // The most specific icon that also comes in a large size: some icon
    // themes only ship a small fallback for a type (Qt quietly trims
    // "image-png" to a 16px "image"), and large icon modes would show a
    // speck. The generic icon for the type usually has every size.
    const QMimeDatabase mimes;
    QStringList names{mime.iconName(), mime.genericIconName()};
    for (const QString &parent : mime.allAncestors())
        names << mimes.mimeTypeForName(parent).iconName() << mimes.mimeTypeForName(parent).genericIconName();
    names << "text-x-generic" << "application-x-generic";
    QIcon smallOnly;
    for (const QString &name : std::as_const(names)) {
        const QIcon candidate = lookup ? lookup(name) : themed(name);
        // Asked for "application-zip", some desktops' Qt themes answer with
        // their plain page rather than nothing (LOOK-09), and the icon for
        // the wider kind, "package-x-generic", would never be tried.
        if (candidate.isNull() || (!candidate.name().isEmpty() && candidate.name() != name))
            continue;
        if (candidate.actualSize(QSize(128, 128)).width() >= kLarge)
            return candidate;
        if (smallOnly.isNull())
            smallOnly = candidate;
    }
    if (smallOnly.isNull())
        return file();
    // Nothing bigger anywhere: enlarge the small one.
    QIcon icon;
    const QPixmap source = smallOnly.pixmap(smallOnly.actualSize(QSize(128, 128)));
    icon.addPixmap(source);
    for (const int size : {kLarge, 128})
        icon.addPixmap(source.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    return icon;
}

namespace {

struct Rules {
    QList<FileIcons::Rule> list;
    // By extension, and by file type.
    QHash<QString, QString> icons;
    QHash<QString, QIcon> made;
};
Rules s_rules;
QString s_pictureFolder;

} // namespace

QStringList FileIcons::kinds(const QString &kind) {
    static const QRegularExpression between("[\\s,;]+");
    QStringList found;
    for (QString one : kind.toLower().split(between, Qt::SkipEmptyParts)) {
        if (!one.contains('/')) {
            if (one.startsWith('*'))
                one.remove(0, 1);
            if (one.startsWith('.'))
                one.remove(0, 1);
        } else if (const QMimeType type = QMimeDatabase().mimeTypeForName(one); type.isValid()) {
            // By any of its names.
            one = type.name();
        }
        if (!one.isEmpty() && !found.contains(one))
            found << one;
    }
    return found;
}

bool FileIcons::setRules(const QList<Rule> &rules) {
    if (rules == s_rules.list)
        return false;
    s_rules = {};
    s_rules.list = rules;
    // The first rule for a kind counts.
    for (const Rule &rule : rules)
        for (const QString &kind : kinds(rule.kind))
            if (!rule.icon.isEmpty() && !s_rules.icons.contains(kind))
                s_rules.icons.insert(kind, rule.icon);
    return true;
}

QIcon FileIcons::own(const QString &icon) {
    if (icon.isEmpty())
        return {};
    if (!icon.startsWith(kPicture)) {
        // Not the plain page some Qt themes give for one that's missing.
        const QIcon found = themed(icon);
        return found.name().isEmpty() || found.name() == icon ? found : QIcon();
    }
    const QString name = icon.mid(kPicture.size());
    QFile file(pictureFolder() + '/' + name);
    // Only ever a name: settings can come from someone else.
    if (name.contains('/') || !file.open(QIODevice::ReadOnly) || file.size() > kLargestDrawing)
        return {};
    const QByteArray format = QFileInfo(name).suffix().toLatin1();
    const QByteArray data = file.readAll();
    return QIcon(new DrawnIcon({}, format == "svg" ? drawable(data) : data, format));
}

QIcon FileIcons::forFile(const QString &name, const QString &mimeName) {
    if (!s_rules.icons.isEmpty()) {
        const auto ownFor = [](const QString &kind) {
            const QString icon = s_rules.icons.value(kind);
            if (icon.isEmpty())
                return QIcon();
            auto it = s_rules.made.constFind(icon);
            if (it == s_rules.made.constEnd())
                it = s_rules.made.insert(icon, own(icon));
            return *it;
        };
        const QString lower = name.toLower();
        // A dot at the start hides the file rather than starting an extension.
        for (qsizetype dot = lower.indexOf('.', 1); dot >= 0; dot = lower.indexOf('.', dot + 1))
            if (const QIcon icon = ownFor(lower.mid(dot + 1)); !icon.isNull())
                return icon;
        if (const QIcon icon = ownFor(mimeName); !icon.isNull())
            return icon;
    }
    static QHash<QString, QIcon> byType;
    static QString theme;
    if (theme != QIcon::themeName()) {
        theme = QIcon::themeName();
        byType.clear();
    }
    auto it = byType.constFind(mimeName);
    if (it == byType.constEnd())
        it = byType.insert(mimeName, forType(QMimeDatabase().mimeTypeForName(mimeName)));
    return *it;
}

QString FileIcons::pictureFolder() {
    return s_pictureFolder.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/cargohatch/icons"
                                     : s_pictureFolder;
}

void FileIcons::setPictureFolder(const QString &folder) {
    s_pictureFolder = folder;
}

QString FileIcons::keepPicture(const QString &path, QString *error) {
    const auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return QString();
    };
    const QString notPicture =
        QCoreApplication::translate("FileIcons", "%1 isn't a picture CargoHatch can read.").arg(QFileInfo(path).fileName());
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const bool drawing = reader.format() == "svg";
    const QSize full = reader.size();
    if (!drawing && full.isValid() && qMax(full.width(), full.height()) > kKept)
        reader.setScaledSize(full.scaled(kKept, kKept, Qt::KeepAspectRatio));
    QImage image = reader.read();
    if (image.isNull())
        return fail(notPicture);
    QByteArray data;
    if (drawing) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly) || file.size() > kLargestDrawing)
            return fail(notPicture);
        data = file.readAll();
    } else {
        if (qMax(image.width(), image.height()) > kKept)
            image = image.scaled(kKept, kKept, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        QBuffer buffer(&data);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "PNG");
    }
    // Named by what's in it, so the same picture is kept once.
    const QString name = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex().left(20)) +
                         (drawing ? ".svg" : ".png");
    const QString folder = pictureFolder();
    QSaveFile file(folder + '/' + name);
    if (!QDir().mkpath(folder) || !file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        return fail(QCoreApplication::translate("FileIcons", "The picture couldn't be kept in %1: %2").arg(folder, file.errorString()));
    return kPicture + name;
}

QStringList FileIcons::themeNames() {
    static const QStringList contexts{"mimetypes", "devices", "places"};
    QSet<QString> names;
    for (const QString &theme : themeChain()) {
        for (const QString &path : QIcon::themeSearchPaths()) {
            const QDir root(path + '/' + theme);
            if (theme.isEmpty() || !root.exists())
                continue;
            // Themes sort by size, then kind, or the other way round.
            for (const QString &first : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                const QDir outer(root.filePath(first));
                for (const QString &second : outer.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                    if (!contexts.contains(first) && !contexts.contains(second))
                        continue;
                    for (const QString &file : QDir(outer.filePath(second)).entryList({"*.png", "*.svg"}, QDir::Files)) {
                        const QString name = file.chopped(4);
                        if (!name.contains("-symbolic"))
                            names << name;
                    }
                }
            }
        }
    }
    QStringList sorted(names.cbegin(), names.cend());
    sorted.sort();
    return sorted;
}
