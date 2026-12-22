#include "fileicons.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileIconProvider>
#include <QHash>
#include <QIconEngine>
#include <QImageReader>
#include <QMimeDatabase>
#include <QMimeType>
#include <QPainter>
#include <QRegularExpression>
#include <QSettings>

namespace {

// Up to this size the theme's own small pictures are used: they are drawn
// for it, dot by dot.
constexpr int kSmall = 16;
constexpr int kLarge = 48;

class DrawnIcon : public QIconEngine {
public:
    DrawnIcon(const QIcon &base, const QByteArray &svg) : m_base(base), m_svg(svg) {}

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override {
        const qreal ratio = painter->device() ? painter->device()->devicePixelRatio() : 1.0;
        painter->drawPixmap(rect, pixmap(rect.size() * ratio, mode, state));
    }

    // In the device's own pixels; QIcon sets the ratio.
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override {
        if (size.isEmpty())
            return {};
        if (qMax(size.width(), size.height()) <= kSmall)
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
        QBuffer buffer(&m_svg);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer, "svg");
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
    QByteArray m_svg;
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
