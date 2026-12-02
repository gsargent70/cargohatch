#include "propertiesdialog.h"

#include "archives.h"
#include "filemodel.h"

#include <QDialogButtonBox>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMimeDatabase>
#include <QVBoxLayout>
#include <QThreadPool>

namespace {

QString longDate(const QDateTime &date) {
    if (!date.isValid())
        return {};
    const QLocale locale;
    return QStringLiteral("%1, %2").arg(locale.toString(date.date(), QLocale::LongFormat),
                                        locale.toString(date.time(), QStringLiteral("HH:mm:ss")));
}

// "1.4 MB (1,432,123 bytes)"; small sizes just once.
QString exactSize(qint64 bytes) {
    const QString shown = FileModel::sizeText(bytes);
    if (bytes < 1000)
        return shown;
    return PropertiesDialog::tr("%1 (%2 bytes)").arg(shown, QLocale().toString(bytes));
}

QIcon iconFor(const FileEntry &entry) {
    if (entry.isDir)
        return QFileIconProvider().icon(QFileIconProvider::Folder);
    const QMimeType mime = QMimeDatabase().mimeTypeForName(entry.mimeName);
    for (const QString &name : {mime.iconName(), mime.genericIconName(), QStringLiteral("text-x-generic")}) {
        const QIcon icon = QIcon::fromTheme(name);
        if (!icon.isNull())
            return icon;
    }
    return QFileIconProvider().icon(QFileIconProvider::File);
}

// The item, from the disk or from the archive it's in; `found` false if
// it's gone.
FileEntry readItem(const QString &path, bool *found) {
    QString archive, inner;
    if (Archives::split(path, &archive, &inner) && !inner.isEmpty())
        return Archives::entry(archive, inner, found);
    const QFileInfo info(path);
    *found = info.exists() || info.isSymLink();
    return FileModel::readEntry(info, QMimeDatabase());
}

} // namespace

PropertiesDialog::PropertiesDialog(const QStringList &paths, QWidget *parent)
    : QDialog(parent), m_paths(paths), m_count(std::make_shared<FolderSize::Count>()) {
    setAttribute(Qt::WA_DeleteOnClose);
    m_valueWidth = fontMetrics().averageCharWidth() * 46;

    auto *layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetFixedSize); // see ChooseFolderDialog

    auto *header = new QHBoxLayout;
    auto *icon = new QLabel(this);
    auto *title = new QLabel(this);
    title->setTextFormat(Qt::PlainText);
    title->setTextInteractionFlags(Qt::TextSelectableByMouse);
    title->setObjectName(QStringLiteral("name"));
    QFont bold = title->font();
    bold.setBold(true);
    bold.setPointSizeF(bold.pointSizeF() * 1.15);
    title->setFont(bold);
    header->addWidget(icon);
    header->addSpacing(8);
    header->addWidget(title, 1);
    layout->addLayout(header);
    layout->addSpacing(6);

    m_form = new QFormLayout;
    m_form->setLabelAlignment(Qt::AlignRight);
    layout->addLayout(m_form);

    const QString first = paths.value(0);
    QString archive;
    m_local = !(Archives::split(first, &archive) && first != archive);
    const QString parentFolder = first.section('/', 0, -2).isEmpty() ? QStringLiteral("/") : first.section('/', 0, -2);

    if (paths.size() == 1) {
        bool found = false;
        const FileEntry e = readItem(first, &found);
        const QString name = QFileInfo(first).fileName().isEmpty() ? first : QFileInfo(first).fileName();
        title->setText(fontMetrics().elidedText(name, Qt::ElideMiddle, m_valueWidth + 120));
        if (title->text() != name)
            title->setToolTip(name);
        icon->setPixmap(iconFor(e).pixmap(48, 48));
        setWindowTitle(tr("%1 Properties").arg(name));
        m_singleFolder = e.isDir;

        QString type = e.isDir ? tr("Folder") : QMimeDatabase().mimeTypeForName(e.mimeName).comment();
        if (e.isLink)
            type = tr("Link to %1").arg(type.isEmpty() ? tr("a missing item") : type);
        if (!found)
            type = tr("No longer there");
        addLine(QStringLiteral("type"), tr("Type:"), type);
        // Inside an archive: "docs, in box.zip", or just "box.zip" at its top.
        const QString within = parentFolder.mid(archive.size() + 1);
        const QString archiveName = QFileInfo(archive).fileName();
        addLine(QStringLiteral("location"), tr("Location:"),
                m_local ? parentFolder : within.isEmpty() ? archiveName : tr("%1, in %2").arg(within, archiveName));
        if (e.isLink)
            addLine(QStringLiteral("linkTarget"), tr("Points to:"), e.linkTarget);
        addLine(QStringLiteral("size"), tr("Size:"), QString());
        if (e.isDir)
            addLine(QStringLiteral("contains"), tr("Contains:"), QString());
        if (m_local)
            addLine(QStringLiteral("onDisk"), tr("On the drive:"), QString());
        if (!e.isDir && e.packedSize >= 0)
            addLine(QStringLiteral("packed"), tr("Packed:"), exactSize(e.packedSize));
        if (!e.method.isEmpty())
            addLine(QStringLiteral("method"), tr("Packed by:"), e.method);
        if (!e.checksum.isEmpty())
            addLine(QStringLiteral("checksum"), tr("CRC:"), e.checksum);
        if (e.created.isValid())
            addLine(QStringLiteral("created"), tr("Created:"), longDate(e.created));
        addLine(QStringLiteral("modified"), tr("Modified:"), longDate(e.modified));
        if (m_local && e.accessed.isValid())
            addLine(QStringLiteral("accessed"), tr("Opened:"), longDate(e.accessed));

        if (m_local && found) {
            const QFileInfo info(first);
            const QFile::Permissions p = e.permissions;
            // A link's own permissions mean nothing; what it points to has them.
            const bool folder = e.isDir;
            const QString owner = info.owner().isEmpty() ? QString::number(info.ownerId()) : info.owner();
            const QString group = info.group().isEmpty() ? QString::number(info.groupId()) : info.group();
            const QString lines = tr("Owner (%1): %2\nGroup (%3): %4\nEveryone else: %5")
                .arg(owner, accessText(p & QFile::ReadOwner, p & QFile::WriteOwner, p & QFile::ExeOwner, folder),
                     group, accessText(p & QFile::ReadGroup, p & QFile::WriteGroup, p & QFile::ExeGroup, folder),
                     accessText(p & QFile::ReadOther, p & QFile::WriteOther, p & QFile::ExeOther, folder));
            addLine(QStringLiteral("permissions"), tr("Access:"), lines);
        }
    } else {
        title->setText(tr("%n items", "", int(paths.size())));
        icon->setPixmap(QIcon::fromTheme(QStringLiteral("edit-copy"),
                                         QFileIconProvider().icon(QFileIconProvider::File)).pixmap(48, 48));
        setWindowTitle(tr("Properties of %n items", "", int(paths.size())));
        bool sameFolder = true;
        for (const QString &p : paths)
            sameFolder = sameFolder && p.section('/', 0, -2) == first.section('/', 0, -2);
        addLine(QStringLiteral("location"), tr("Location:"), sameFolder ? parentFolder : tr("Several folders"));
        addLine(QStringLiteral("size"), tr("Size:"), QString());
        addLine(QStringLiteral("contains"), tr("Contains:"), QString());
        if (m_local)
            addLine(QStringLiteral("onDisk"), tr("On the drive:"), QString());
    }

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addSpacing(6);
    layout->addWidget(buttons);

    showCount();
    m_poll.setInterval(150);
    connect(&m_poll, &QTimer::timeout, this, &PropertiesDialog::showCount);
    m_poll.start();
    QThreadPool::globalInstance()->start([count = m_count, paths] { FolderSize::add(paths, *count); });
}

PropertiesDialog::~PropertiesDialog() {
    // The count keeps its own reference, so it can finish on its own.
    m_count->cancel = true;
}

QString PropertiesDialog::accessText(bool read, bool write, bool execute, bool folder) {
    if (folder) {
        if (read && write && execute)
            return tr("List, open and change");
        if (read && execute)
            return tr("List and open");
        if (!read && !write && !execute)
            return tr("No access");
        QStringList parts;
        if (read)
            parts << tr("list");
        if (write)
            parts << tr("change");
        if (execute)
            parts << tr("open");
        QString text = parts.join(tr(", "));
        text[0] = text[0].toUpper();
        return tr("%1 (unusual for a folder)").arg(text);
    }
    if (read && write && execute)
        return tr("Read, write and run");
    if (read && write)
        return tr("Read and write");
    if (read && execute)
        return tr("Read and run");
    if (read)
        return tr("Read only");
    if (write)
        return execute ? tr("Write and run, but not read") : tr("Write, but not read");
    return execute ? tr("Run, but not read") : tr("No access");
}

void PropertiesDialog::addLine(const QString &name, const QString &label, const QString &text) {
    auto *value = new QLabel(this);
    value->setTextFormat(Qt::PlainText);
    value->setTextInteractionFlags(Qt::TextSelectableByMouse);
    value->setObjectName(name);
    value->setFixedWidth(m_valueWidth);
    m_values.insert(name, value);
    m_form->addRow(label, value);
    setLine(name, text);
}

void PropertiesDialog::setLine(const QString &name, const QString &text) {
    QLabel *label = m_values.value(name);
    if (!label)
        return;
    m_texts.insert(name, text);
    // Each line on its own is cut short in the middle, with the whole of it
    // in a tooltip, so a long path never widens the window.
    QStringList lines = text.split('\n');
    bool cut = false;
    for (QString &line : lines) {
        const QString shown = label->fontMetrics().elidedText(line, Qt::ElideMiddle, m_valueWidth);
        cut = cut || shown != line;
        line = shown;
    }
    label->setText(lines.join('\n'));
    label->setToolTip(cut ? text : QString());
}

QString PropertiesDialog::value(const QString &line) const {
    return m_texts.value(line);
}

void PropertiesDialog::showCount() {
    const bool done = m_count->done;
    const qint64 files = m_count->files;
    // A folder on its own doesn't count itself among what it contains.
    const qint64 folders = m_count->folders - (m_singleFolder ? 1 : 0);
    const qint64 unreadable = m_count->unreadable;
    QString size = exactSize(m_count->bytes);
    if (!done)
        size = tr("%1 so far…").arg(FileModel::sizeText(m_count->bytes));
    setLine(QStringLiteral("size"), size);
    QString contains = tr("%n files", "", int(files)) + tr(", ") + tr("%n folders", "", int(qMax<qint64>(0, folders)));
    if (unreadable)
        contains += '\n' + tr("%n folders couldn't be read, so there's more", "", int(unreadable));
    setLine(QStringLiteral("contains"), contains);
    setLine(QStringLiteral("onDisk"), done ? exactSize(m_count->onDisk) : tr("%1 so far…").arg(FileModel::sizeText(m_count->onDisk)));
    if (done) {
        m_poll.stop();
        emit counted();
    }
}
