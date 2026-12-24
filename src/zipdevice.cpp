#include "zipdevice.h"

#include <QIODevice>

#include <archive.h>
#include <archive_entry.h>

namespace {

constexpr qint64 kPiece = 1 << 20;

// One file, read as it's unpacked.
class ZipEntry : public QIODevice {
public:
    explicit ZipEntry(archive *from) : m_archive(from) { QIODevice::open(QIODevice::ReadOnly); }
    bool isSequential() const override { return true; }
    bool atEnd() const override { return m_ended && QIODevice::atEnd(); }

protected:
    qint64 readData(char *data, qint64 size) override {
        if (m_ended)
            return -1;
        // Qt asks for nothing at times, which isn't the end.
        if (size <= 0)
            return 0;
        const la_ssize_t got = archive_read_data(m_archive, data, size_t(size));
        if (got > 0)
            return got;
        m_ended = true;
        return got < 0 ? -1 : 0;
    }
    qint64 writeData(const char *, qint64) override { return -1; }

private:
    archive *m_archive;
    bool m_ended = false;
};

struct Source {
    QIODevice *device;
    QByteArray piece;
};

} // namespace

bool ZipDevice::each(QIODevice *device, const std::function<bool(const QString &name, QIODevice *contents)> &file) {
    Source source{device, {}};
    archive *zip = archive_read_new();
    archive_read_support_format_zip(zip);
    archive_read_set_callback_data(zip, &source);
    archive_read_set_read_callback(zip, [](archive *, void *data, const void **buffer) -> la_ssize_t {
        auto *from = static_cast<Source *>(data);
        from->piece = from->device->read(kPiece);
        *buffer = from->piece.constData();
        return from->piece.size();
    });
    archive_read_set_seek_callback(zip, [](archive *, void *data, la_int64_t offset, int whence) -> la_int64_t {
        QIODevice *from = static_cast<Source *>(data)->device;
        const qint64 to = offset + (whence == SEEK_SET ? 0 : whence == SEEK_CUR ? from->pos() : from->size());
        return to >= 0 && from->seek(to) ? to : ARCHIVE_FATAL;
    });
    archive_read_set_skip_callback(zip, [](archive *, void *data, la_int64_t request) -> la_int64_t {
        QIODevice *from = static_cast<Source *>(data)->device;
        const qint64 step = qMin<qint64>(request, from->size() - from->pos());
        return step > 0 && from->seek(from->pos() + step) ? step : 0;
    });
    const bool opened = archive_read_open1(zip) == ARCHIVE_OK;
    archive_entry *entry = nullptr;
    while (opened && archive_read_next_header(zip, &entry) == ARCHIVE_OK) {
        const char *utf8 = archive_entry_pathname_utf8(entry);
        QString name = QString::fromUtf8(utf8 ? utf8 : archive_entry_pathname(entry));
        while (name.startsWith('/'))
            name.remove(0, 1);
        ZipEntry contents(zip);
        if (!file(name, &contents))
            break;
    }
    archive_read_free(zip);
    return opened;
}
