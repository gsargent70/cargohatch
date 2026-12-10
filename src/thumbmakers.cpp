#include "thumbmakers.h"

#include "preview.h"

#include <QDateTime>
#include <QDirIterator>
#include <QFileInfo>
#include <QFont>
#include <QMimeDatabase>
#include <QPainter>
#include <QRegularExpression>

#include <algorithm>

namespace {

// A folder with more in it than this is only looked at so far.
constexpr int kMostEntries = 5000;
constexpr int kMostSubfolders = 20;

QImage cropped(const QImage &image, const QSize &size) {
    const QImage big = image.scaled(size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    return big.copy((big.width() - size.width()) / 2, (big.height() - size.height()) / 2, size.width(), size.height());
}

bool isPicture(const QString &name, const QMimeDatabase &mimes) {
    return mimes.mimeTypeForFile(name, QMimeDatabase::MatchExtension).name().startsWith(QLatin1String("image/"));
}

struct Found {
    QDateTime when;
    QString path;
};

// The pictures directly in `folder`, and the folders.
void look(const QString &folder, QList<Found> *pictures, QStringList *folders) {
    const QMimeDatabase mimes;
    QDirIterator it(folder, QDir::AllEntries | QDir::NoDotAndDotDot);
    for (int i = 0; i < kMostEntries && it.hasNext(); ++i) {
        it.next();
        const QFileInfo info = it.fileInfo();
        if (info.isDir()) {
            if (folders && folders->size() < kMostSubfolders && !info.isSymLink())
                folders->append(info.filePath());
        } else if (info.isFile() && isPicture(info.fileName(), mimes)) {
            pictures->append({info.lastModified(), info.filePath()});
        }
    }
}

} // namespace

int ThumbMakers::sideToAskFor(int side, ListLook::Fit fit) {
    // A picture twice as long as it's wide still fills the square sharply.
    return fit == ListLook::Fit::Fill ? qMin(side * 2, 1024) : side;
}

QImage ThumbMakers::inSquare(const QImage &image, int side, ListLook::Fit fit, QSize *drawn) {
    if (image.isNull() || side <= 0)
        return {};
    QImage shown = image;
    const QSize square(side, side);
    switch (fit) {
    case ListLook::Fit::Reduce:
        if (image.width() > side || image.height() > side)
            shown = image.scaled(square, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        break;
    case ListLook::Fit::Enlarge:
        shown = image.scaled(square, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        break;
    case ListLook::Fit::Pixels:
        shown = image.scaled(square, Qt::KeepAspectRatio,
                             image.width() > side || image.height() > side ? Qt::SmoothTransformation
                                                                           : Qt::FastTransformation);
        break;
    case ListLook::Fit::Fill:
        shown = cropped(image, square);
        break;
    }
    if (drawn)
        *drawn = shown.size();
    QImage canvas(square, QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);
    QPainter painter(&canvas);
    painter.drawImage((side - shown.width()) / 2, (side - shown.height()) / 2, shown);
    painter.end();
    return canvas;
}

bool ThumbMakers::isText(const QString &mimeName) {
    if (mimeName.startsWith(QLatin1String("text/")))
        return true;
    return QMimeDatabase().mimeTypeForName(mimeName).inherits(QStringLiteral("text/plain"));
}

QImage ThumbMakers::textPage(const QByteArray &start, int side) {
    bool text = false;
    const QString all = Preview::decodeText(start, &text);
    if (!text || all.trimmed().isEmpty() || side <= 0)
        return {};
    const QSize size(qMax(1, side * 4 / 5), side);
    QImage page(size, QImage::Format_ARGB32_Premultiplied);
    page.fill(QColor(0xfb, 0xfb, 0xf8));
    QPainter painter(&page);
    painter.setRenderHint(QPainter::TextAntialiasing);
    // Small enough to show the shape of the text, big enough to read its
    // first words in a large thumbnail.
    QFont font(QStringLiteral("monospace"));
    font.setStyleHint(QFont::Monospace);
    font.setPixelSize(qMax(5, side / 18));
    painter.setFont(font);
    painter.setPen(QColor(0x33, 0x33, 0x33));
    const int margin = qMax(3, side / 16);
    const int lineHeight = qMax(1, painter.fontMetrics().height());
    painter.setClipRect(margin, margin, size.width() - margin * 2, size.height() - margin * 2);
    int y = margin;
    for (QString line : all.split('\n')) {
        if (y > size.height() - margin)
            break;
        line.replace('\t', QStringLiteral("    "));
        // Long lines are cut: laying out a whole one-line file takes long.
        painter.drawText(margin, y + painter.fontMetrics().ascent(), line.left(200).remove('\r'));
        y += lineHeight;
    }
    painter.setClipping(false);
    painter.setPen(QColor(0, 0, 0, 60));
    painter.drawRect(0, 0, size.width() - 1, size.height() - 1);
    painter.end();
    return page;
}

QStringList ThumbMakers::folderPictures(const QString &folder, const QString &names, int most) {
    QList<Found> pictures;
    QStringList folders;
    look(folder, &pictures, &folders);
    // In the order the patterns are given; by name where several match one.
    std::sort(pictures.begin(), pictures.end(), [](const Found &a, const Found &b) { return a.path < b.path; });
    for (const QString &part : names.split(';', Qt::SkipEmptyParts)) {
        const QRegularExpression pattern(QRegularExpression::wildcardToRegularExpression(part.trimmed()),
                                         QRegularExpression::CaseInsensitiveOption);
        if (part.trimmed().isEmpty() || !pattern.isValid())
            continue;
        for (const Found &f : std::as_const(pictures))
            if (pattern.match(QFileInfo(f.path).fileName()).hasMatch())
                return {f.path};
    }
    if (pictures.isEmpty())
        for (const QString &inside : std::as_const(folders)) {
            look(inside, &pictures, nullptr);
            if (pictures.size() >= kMostEntries)
                break;
        }
    std::stable_sort(pictures.begin(), pictures.end(), [](const Found &a, const Found &b) { return a.when > b.when; });
    QStringList paths;
    for (const Found &f : std::as_const(pictures).mid(0, most))
        paths << f.path;
    return paths;
}

QImage ThumbMakers::folderFront(const QImage &folderIcon, const QList<QImage> &pictures, int side) {
    QImage canvas(side, side, QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);
    if (pictures.isEmpty() || side < 16)
        return {};
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    if (!folderIcon.isNull())
        painter.drawImage(canvas.rect(), folderIcon);
    // On the lower part, so the folder's tab still shows above.
    const int room = side * 66 / 100;
    const QRect front((side - room) / 2, side * 28 / 100, room, side * 58 / 100);
    const auto frame = [&painter](const QRect &r) {
        painter.setPen(QColor(255, 255, 255, 200));
        painter.drawRect(r.adjusted(-1, -1, 0, 0));
    };
    if (pictures.size() == 1) {
        const QImage shown = pictures.first().scaled(front.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        const QRect at(front.center() - QPoint(shown.width() / 2, shown.height() / 2), shown.size());
        painter.drawImage(at, shown);
        frame(at);
        return canvas;
    }
    const int gap = qMax(2, side / 48);
    const QSize cell((front.width() - gap) / 2, (front.height() - gap) / 2);
    for (int i = 0; i < pictures.size() && i < 4; ++i) {
        const QRect at(QPoint(front.left() + (i % 2) * (cell.width() + gap), front.top() + (i / 2) * (cell.height() + gap)),
                       cell);
        painter.drawImage(at, cropped(pictures.at(i), cell));
        frame(at);
    }
    return canvas;
}
