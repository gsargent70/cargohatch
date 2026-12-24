#include "preview.h"

#include "archives.h"
#include "imageformats.h"
#include "model3d.h"
#include "slicedfile.h"
#include "thumbnails.h"
#include "officepages.h"

#include <QBuffer>
#include <QCache>
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QMimeDatabase>
#include <QProcess>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QTemporaryDir>

#include <mutex>

namespace {

std::mutex rendererMutex;
QString rendererOverride;
bool rendererSet = false;

QString tr(const char *text) {
    return QCoreApplication::translate("Preview", text);
}

QByteArray readStart(const QString &path, qint64 bytes, QString *error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = file.errorString();
        return {};
    }
    return file.read(bytes);
}

bool isTextMime(const QMimeType &mime) {
    return mime.inherits("text/plain") || mime.name().startsWith("text/");
}

void readFolder(const QString &path, const Preview::Limits &limits, Preview *p) {
    QDir dir(path);
    if (!dir.isReadable()) {
        p->kind = Preview::Kind::Error;
        p->error = tr("You don't have permission to look in this folder.");
        return;
    }
    p->kind = Preview::Kind::Folder;
    p->items = 0;
    QDirIterator it(path, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    while (it.hasNext()) {
        it.next();
        if (p->items >= limits.folderItems) {
            p->moreItems = true;
            break;
        }
        ++p->items;
        if (it.fileName().startsWith('.'))
            ++p->hiddenItems;
    }
}

bool readImage(const QString &path, const QString &mimeName, const Preview::Limits &limits, Preview *p) {
    // Animations go to QMovie whole, unless the user reads them their own way.
    if (!ImageFormats::hasConverter(path)) {
        QImageReader reader(path);
        if (reader.canRead() && reader.supportsAnimation() && reader.imageCount() != 1 &&
            p->size <= limits.animationBytes) {
            p->imageSize = reader.size();
            QString error;
            p->data = readStart(path, limits.animationBytes, &error);
            if (!p->data.isEmpty()) {
                p->kind = Preview::Kind::Animation;
                return true;
            }
        }
    }
    const ImageFormats::Result r = ImageFormats::read(path, mimeName, limits.imageSide);
    if (!r.error.isEmpty()) {
        p->kind = Preview::Kind::Error;
        p->error = r.error;
        return true;
    }
    if (r.image.isNull()) {
        if (!mimeName.startsWith(QLatin1String("image/")))
            return false;
        p->kind = Preview::Kind::Info;
        // A kind that can be read, so it's this file that's at fault.
        if (QImageReader::supportedMimeTypes().contains(mimeName.toLatin1()))
            p->note = tr("This picture couldn't be read. The file may be damaged, or not finished downloading.");
        else
            p->note = tr("Pictures of this kind can't be shown. Installing kimageformats or ImageMagick adds many "
                         "more, or a converter can be added under Preferences → Viewer → Image Converters.");
        return true;
    }
    p->image = r.image;
    p->imageSize = r.fullSize.isValid() ? r.fullSize : r.image.size();
    p->note = r.note;
    p->kind = Preview::Kind::Image;
    return true;
}

void readPdf(const QString &path, const Preview::Limits &limits, Preview *p) {
    p->kind = Preview::Kind::Info;
    const QString program = Preview::pdfRenderer();
    if (program.isEmpty()) {
        p->note = tr("Install poppler to see the first page of PDFs here.");
        return;
    }
    QProcess process;
    process.setProgram(program);
    // With no file to write to, pdftoppm sends the page to its output.
    process.setArguments({"-png", "-singlefile", "-f", "1", "-l", "1", "-scale-to", QString::number(limits.pdfSide),
                          "--", path});
    process.start();
    if (!process.waitForFinished(15000)) {
        process.kill();
        process.waitForFinished(1000);
        p->note = tr("The first page took too long to draw.");
        return;
    }
    const QImage page = QImage::fromData(process.readAllStandardOutput(), "PNG");
    if (process.exitCode() != 0 || page.isNull()) {
        p->note = tr("The first page couldn't be drawn.");
        return;
    }
    p->image = page;
    p->kind = Preview::Kind::Pdf;
}

// VWR-10. Pages are kept while the program runs, as drawing one takes a
// second or more, until the file changes.
void readDocument(const QString &path, const Preview::Limits &limits, Preview *p) {
    p->kind = Preview::Kind::Info;
    if (OfficePages::program().isEmpty()) {
        p->note = tr("Install LibreOffice to see the first page of documents here.");
        return;
    }
    static std::mutex pagesMutex;
    static QCache<QString, QImage> pages(20);
    const QString key = path + '\n' + QString::number(p->size) + '\n' + QString::number(p->modified.toMSecsSinceEpoch());
    {
        std::lock_guard<std::mutex> lock(pagesMutex);
        if (const QImage *page = pages.object(key)) {
            p->image = *page;
            p->kind = Preview::Kind::Pdf;
            return;
        }
    }
    const QTemporaryDir folder;
    bool slow = false;
    const QString pdf = OfficePages::toPdf(path, p->mimeName, folder.path(),
                                           limits.wanted ? limits.wanted : [] { return true; }, &slow);
    if (!pdf.isEmpty()) {
        readPdf(pdf, limits, p);
        if (p->kind == Preview::Kind::Pdf) {
            std::lock_guard<std::mutex> lock(pagesMutex);
            pages.insert(key, new QImage(p->image));
        }
    } else {
        p->note = slow ? tr("The first page took too long to draw.")
                       : tr("The first page couldn't be drawn. The document may be damaged, or have a password.");
    }
}

// VWR-25. False when what it holds is to be shown as well as can be, with
// the facts under it, if any.
bool readSliced(QIODevice *device, Preview *p) {
    p->sliced = SlicedFile::read(device, p->name);
    if (!p->sliced)
        return false;
    p->image = p->sliced->picture;
    p->kind = p->image.isNull() ? Preview::Kind::Info : Preview::Kind::Image;
    p->ofModel = true;
    if (!p->image.isNull())
        return true;
    // G-code is words, which show instead.
    device->seek(0);
    if (!device->peek(512).contains('\0'))
        return false;
    p->note = p->sliced->encrypted ? tr("The slicer encrypted this file, so its picture can't be shown.")
                                   : tr("The slicer put no picture in this file.");
    return true;
}

// VWR-23. False when it's something else under the name, shown as that.
bool readModel(QIODevice *device, const Preview::Limits &limits, Preview *p) {
    Model3D::Problem problem = Model3D::Problem::None;
    p->model = Model3D::read(device, p->name, &problem, limits.wanted);
    switch (problem) {
    case Model3D::Problem::None:
        p->kind = Preview::Kind::Model;
        return true;
    case Model3D::Problem::NotAModel:
        return false;
    case Model3D::Problem::NoSurfaces:
        // A sliced 3MF, called no more than that.
        if (p->name.endsWith(".3mf", Qt::CaseInsensitive) && device->seek(0) && readSliced(device, p))
            return true;
        p->note = tr("There are no surfaces in this file to show.");
        break;
    case Model3D::Problem::TooBig:
        p->note = tr("This model is too detailed to show here.");
        break;
    case Model3D::Problem::Stopped:
        break;
    }
    p->kind = Preview::Kind::Info;
    return true;
}

// VWR-25, VWR-23: a sliced file may be a 3MF as well.
bool readPrintable(QIODevice *device, const Preview::Limits &limits, Preview *p) {
    if (SlicedFile::isSliced(p->name)) {
        if (readSliced(device, p))
            return true;
        if (!device->seek(0))
            return false;
    }
    return Model3D::isModel(p->name) && readModel(device, limits, p);
}

bool isPrintable(const QString &name) {
    return Model3D::isModel(name) || SlicedFile::isSliced(name);
}

// Models are words or bytes under the same name.
bool mayBeWords(const QString &name) {
    return isPrintable(name) || Thumbnails::isOtherModel(name);
}

// VWR-26. False when it's shown as text instead.
bool readOtherModel(const QString &path, const Preview::Limits &limits, Preview *p) {
    static std::mutex drawnMutex;
    static QCache<QString, QImage> drawn(20);
    const QString key = path + '\n' + QString::number(p->size) + '\n' + QString::number(p->modified.toMSecsSinceEpoch());
    {
        std::lock_guard<std::mutex> lock(drawnMutex);
        if (const QImage *image = drawn.object(key))
            p->image = *image;
    }
    bool missing = false, slow = false;
    if (p->image.isNull()) {
        p->image = Thumbnails::drawOtherModel(path, p->mimeName, limits.pdfSide, limits.wanted, &missing, &slow);
        if (!p->image.isNull()) {
            std::lock_guard<std::mutex> lock(drawnMutex);
            drawn.insert(key, new QImage(p->image));
        }
    }
    p->kind = p->image.isNull() ? Preview::Kind::Info : Preview::Kind::Image;
    p->ofModel = true;
    if (!p->image.isNull())
        return true;
    QString error;
    bool isText = false;
    Preview::decodeText(readStart(path, 4096, &error), &isText);
    if (isText)
        return false;
    p->note = missing ? tr("Install F3D to see 3D models of this kind here.")
              : slow  ? tr("This model took too long to draw.")
                      : tr("This model couldn't be drawn. It may be damaged.");
    return true;
}

// ARC-01: a file or folder inside an archive, read from the archive into
// memory.
Preview loadInArchive(const QString &path, const QString &archive, const QString &inner,
                      const Preview::Limits &limits) {
    using Kind = Preview::Kind;
    Preview p;
    p.path = path;
    p.name = inner.mid(inner.lastIndexOf('/') + 1);
    bool found = false;
    QString error;
    const FileEntry e = Archives::entry(archive, inner, &found, &error);
    if (!found) {
        p.kind = Kind::Error;
        p.error = error.isEmpty() ? tr("%1 is no longer there.").arg(p.name) : error;
        return p;
    }
    p.modified = e.modified;
    QMimeDatabase db;
    auto setType = [&p](const QMimeType &mime) {
        p.mimeName = mime.name();
        p.mimeComment = mime.comment();
        p.iconName = mime.iconName();
    };
    if (e.isDir) {
        setType(db.mimeTypeForName("inode/directory"));
        if (limits.detailsOnly) {
            p.kind = Kind::Info;
            return p;
        }
        const Archives::Listing listing = Archives::list(archive, inner);
        p.kind = Kind::Folder;
        p.items = int(qMin<qsizetype>(listing.entries.size(), limits.folderItems));
        p.moreItems = listing.entries.size() > limits.folderItems;
        for (const FileEntry &item : listing.entries)
            p.hiddenItems += item.isHidden ? 1 : 0;
        return p;
    }
    p.size = e.size;
    const QMimeType byName = db.mimeTypeForFile(p.name, QMimeDatabase::MatchExtension);
    setType(byName);
    p.kind = Kind::Info;
    if (limits.detailsOnly)
        return p;
    if (e.isLink) {
        p.note = tr("A link to %1.").arg(e.linkTarget);
        return p;
    }
    if (p.size == 0) {
        p.note = tr("The file is empty.");
        return p;
    }
    const bool picture = byName.name().startsWith("image/"), model = limits.models && isPrintable(p.name);
    const qint64 want = model ? limits.modelBytes : picture ? limits.animationBytes
                                : (isTextMime(byName) || byName.isDefault() || mayBeWords(p.name) ? limits.textBytes : limits.hexBytes);
    bool whole = false;
    const QByteArray bytes = Archives::read(archive, inner, want, &error, &whole);
    if (bytes.isEmpty() && !error.isEmpty()) {
        p.kind = Kind::Error;
        p.error = error;
        return p;
    }
    const QMimeType mime = db.mimeTypeForFileNameAndData(p.name, bytes.left(4096));
    setType(mime);
    if (model && whole) {
        QBuffer buffer;
        buffer.setData(bytes);
        buffer.open(QIODevice::ReadOnly);
        if (readPrintable(&buffer, limits, &p))
            return p;
    }
    if (mime.name().startsWith("image/")) {
        QBuffer buffer;
        buffer.setData(bytes);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer);
        reader.setAutoTransform(true);
        const QSize full = reader.size();
        if (whole && reader.supportsAnimation() && reader.imageCount() != 1) {
            p.kind = Kind::Animation;
            p.data = bytes;
            p.imageSize = full;
            return p;
        }
        if (full.isValid() && (full.width() > limits.imageSide || full.height() > limits.imageSide))
            reader.setScaledSize(full.scaled(limits.imageSide, limits.imageSide, Qt::KeepAspectRatio));
        const QImage image = reader.read();
        if (!image.isNull()) {
            p.kind = Kind::Image;
            p.image = image;
            p.imageSize = full.isValid() ? full : image.size();
            return p;
        }
        p.note = tr("This picture can't be shown from inside an archive.");
        return p;
    }
    if (mime.inherits("application/pdf") || mime.name().startsWith("audio/") || mime.name().startsWith("video/")) {
        p.note = tr("Files of this kind can't be previewed inside an archive yet.");
        return p;
    }
    bool isText = false;
    if (isTextMime(mime) || mime.isDefault() || mayBeWords(p.name))
        p.text = Preview::decodeText(bytes.left(limits.textBytes), &isText);
    if (isText) {
        p.kind = Kind::Text;
        p.data = bytes.left(limits.hexBytes);
        p.textBytes = qMin<qint64>(bytes.size(), limits.textBytes);
        p.truncated = !whole || bytes.size() > limits.textBytes;
        return p;
    }
    p.kind = Kind::Hex;
    p.text.clear();
    p.data = bytes.left(limits.hexBytes);
    p.truncated = p.size > p.data.size();
    return p;
}

} // namespace

Preview Preview::load(const QString &path, const Limits &limits) {
    Preview p;
    p.path = path;
    if (path.isEmpty())
        return p;
    // Only a path that isn't on the disk is looked for in an archive.
    QString archive, inner;
    if (!QFileInfo::exists(path) && Archives::split(path, &archive, &inner) && !inner.isEmpty())
        return loadInArchive(path, archive, inner, limits);
    const QFileInfo info(path);
    p.name = info.fileName().isEmpty() ? path : info.fileName();
    if (!info.exists() && !info.isSymLink()) {
        p.kind = Kind::Error;
        p.error = tr("%1 is no longer there.").arg(p.name);
        return p;
    }
    p.modified = info.lastModified();
    QMimeDatabase db;
    if (info.isDir()) {
        const QMimeType mime = db.mimeTypeForName("inode/directory");
        p.mimeName = mime.name();
        p.mimeComment = mime.comment();
        p.iconName = mime.iconName();
        if (limits.detailsOnly) {
            p.kind = Kind::Info;
            return p;
        }
        readFolder(path, limits, &p);
        return p;
    }
    if (!info.exists()) {
        p.kind = Kind::Error;
        p.error = tr("%1 is a link to something that isn't there.").arg(p.name);
        return p;
    }
    p.size = info.size();
    // Going by the name alone doesn't open the file.
    const QMimeType mime = db.mimeTypeForFile(info, limits.detailsOnly ? QMimeDatabase::MatchExtension
                                                                       : QMimeDatabase::MatchDefault);
    p.mimeName = mime.name();
    p.mimeComment = mime.comment();
    p.iconName = mime.iconName();
    if (!info.isFile()) {
        // Devices, pipes and sockets: reading them could wait for ever.
        p.kind = Kind::Info;
        return p;
    }
    if (limits.detailsOnly) {
        p.kind = Kind::Info;
        return p;
    }
    if (!info.isReadable()) {
        p.kind = Kind::Error;
        p.error = tr("You don't have permission to read %1.").arg(p.name);
        return p;
    }
    if (p.size == 0) {
        p.kind = Kind::Info;
        p.note = tr("The file is empty.");
        return p;
    }
    if (limits.models && isPrintable(p.name)) {
        QFile file(path);
        if (file.open(QIODevice::ReadOnly) && readPrintable(&file, limits, &p))
            return p;
    }
    if (limits.models && Thumbnails::isOtherModel(p.name) && readOtherModel(path, limits, &p))
        return p;
    if ((mime.name().startsWith("image/") || ImageFormats::hasConverter(path)) &&
        readImage(path, mime.name(), limits, &p))
        return p;
    if (mime.inherits("application/pdf")) {
        readPdf(path, limits, &p);
        return p;
    }
    if (limits.documents && OfficePages::isDocument(mime.name())) {
        readDocument(path, limits, &p);
        return p;
    }
    if (mime.name().startsWith("audio/") || mime.name().startsWith("video/")) {
        p.kind = Kind::Media;
        p.video = mime.name().startsWith("video/");
        return p;
    }

    QString error;
    const bool textual = isTextMime(mime);
    QByteArray bytes = readStart(path, textual ? limits.textBytes : limits.hexBytes, &error);
    if (bytes.isEmpty() && !error.isEmpty()) {
        p.kind = Kind::Error;
        p.error = tr("%1 can't be read: %2").arg(p.name, error);
        return p;
    }
    bool isText = false;
    // Files with no type of their own, such as most settings files, are
    // shown as text when that's what they hold, and so are models.
    if (textual || mime.isDefault() || mayBeWords(p.name)) {
        if (!textual && p.size > bytes.size())
            bytes += readStart(path, limits.textBytes, &error).mid(bytes.size());
        p.text = decodeText(bytes, &isText);
    }
    if (isText) {
        p.kind = Kind::Text;
        p.data = bytes.left(limits.hexBytes);
        p.textBytes = bytes.size();
        p.truncated = p.size > bytes.size();
        return p;
    }
    p.kind = Kind::Hex;
    p.text.clear();
    p.data = bytes.left(limits.hexBytes);
    p.truncated = p.size > p.data.size();
    return p;
}

QString Preview::decodeText(const QByteArray &bytes, bool *isText) {
    // Windows programs write UTF-16, which is full of NULs.
    const auto marked = QStringConverter::encodingForData(bytes);
    if (marked && *marked != QStringConverter::Utf8) {
        QStringDecoder decoder(*marked);
        const QString text = decoder.decode(bytes);
        // Only a mark by chance, if what follows isn't that.
        *isText = !decoder.hasError() && !text.contains(QChar(0));
        if (*isText)
            return text;
    }
    *isText = !bytes.contains('\0');
    if (!*isText)
        return {};
    // Stateful, so a character cut in two at the end of what was read is
    // held back rather than counted as an error.
    QStringDecoder utf8(QStringDecoder::Utf8);
    QString text = utf8.decode(bytes);
    if (utf8.hasError())
        text = QString::fromLatin1(bytes);
    return text;
}

namespace {
int offsetWidth(qint64 total) {
    total = qMax<qint64>(0, total);
    int width = 8;
    while (width < 16 && (total >> (4 * width)) != 0)
        ++width;
    return width;
}
} // namespace

int Preview::hexRowWidth(qint64 total, int perRow) {
    // Offset, two spaces, three per byte and one between the halves, then
    // the characters between bars.
    return offsetWidth(total) + 2 + 3 * perRow + (perRow > 8 ? 1 : 0) + 1 + perRow + 2;
}

QString Preview::hexDump(const QByteArray &data, qint64 total, int perRow) {
    const int width = offsetWidth(qMax<qint64>(total, data.size()));
    QString out;
    out.reserve(int(data.size() / perRow + 1) * (hexRowWidth(total, perRow) + 1));
    for (qsizetype row = 0; row < data.size(); row += perRow) {
        out += QString::number(row, 16).rightJustified(width, '0');
        out += "  ";
        QString chars;
        for (int i = 0; i < perRow; ++i) {
            if (i == 8)
                out += ' ';
            if (row + i < data.size()) {
                const uchar c = uchar(data.at(row + i));
                out += QString::number(c, 16).rightJustified(2, '0');
                out += ' ';
                chars += (c >= 0x20 && c < 0x7f) ? QChar(c) : QChar('.');
            } else {
                out += "   ";
            }
        }
        out += " |" + chars + "|\n";
    }
    return out;
}

QString Preview::pdfRenderer() {
    std::lock_guard<std::mutex> lock(rendererMutex);
    if (rendererSet)
        return rendererOverride;
    return QStandardPaths::findExecutable("pdftoppm");
}

void Preview::setPdfRenderer(const QString &program) {
    std::lock_guard<std::mutex> lock(rendererMutex);
    rendererOverride = program;
    rendererSet = true;
}
