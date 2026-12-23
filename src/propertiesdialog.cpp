#include "propertiesdialog.h"

#include "archives.h"
#include "attributes.h"
#include "filetags.h"
#include "fileicons.h"
#include "filemodel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTimeEdit>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QPointer>
#include <QPushButton>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMimeDatabase>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QThreadPool>

#include <sys/stat.h>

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
        return FileIcons::folder();
    return FileIcons::forFile(entry.name, entry.mimeName, entry.size);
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

        if (m_local && found && !Attributes::canChange(paths)) {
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
                                         FileIcons::file()).pixmap(48, 48));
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

    bool anyFolder = false;
    for (const QString &p : paths)
        anyFolder = anyFolder || QFileInfo(p).isDir();
    if (Attributes::canChange(paths))
        addEditor(layout, anyFolder);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    if (m_apply)
        buttons->addButton(m_apply, QDialogButtonBox::ApplyRole);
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

namespace {

// The permission bit for who (owner, group, others) and what (read,
// write, run).
mode_t bitFor(int who, int what) {
    static const mode_t bits[3][3] = {{S_IRUSR, S_IWUSR, S_IXUSR}, {S_IRGRP, S_IWGRP, S_IXGRP}, {S_IROTH, S_IWOTH, S_IXOTH}};
    return bits[who][what];
}

} // namespace

void PropertiesDialog::addEditor(QVBoxLayout *layout, bool anyFolder) {
    // In the same form as the details, so the labels line up; the boxes
    // stay together on the left rather than spreading across.
    auto *access = new QWidget(this);
    auto *grid = new QGridLayout(access);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(2);
    const QString run = anyFolder ? (m_paths.size() == 1 ? tr("Open") : tr("Run or open")) : tr("Run");
    const QStringList whats{tr("Read"), tr("Write"), run};
    for (int what = 0; what < 3; ++what) {
        auto *heading = new QLabel(whats.at(what), access);
        heading->setAlignment(Qt::AlignCenter);
        grid->addWidget(heading, 0, what + 1);
    }
    const QFileInfo info(m_paths.first());
    const QString owner = info.owner().isEmpty() ? QString::number(info.ownerId()) : info.owner();
    const QStringList whos{tr("Owner (%1)").arg(owner), tr("Group"), tr("Everyone else")};
    for (int who = 0; who < 3; ++who) {
        grid->addWidget(new QLabel(whos.at(who), access), who + 1, 0);
        for (int what = 0; what < 3; ++what) {
            auto *box = new QCheckBox(access);
            box->setAccessibleName(whos.at(who) + ' ' + whats.at(what));
            m_bits[who][what] = box;
            grid->addWidget(box, who + 1, what + 1, Qt::AlignCenter);
        }
    }
    grid->setColumnStretch(4, 1);
    m_form->addRow(tr("Access:"), access);

    m_group = new QComboBox(this);
    m_group->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    auto *groupRow = new QHBoxLayout;
    groupRow->addWidget(m_group);
    groupRow->addStretch(1);
    m_form->addRow(tr("Group:"), groupRow);
    m_setDate = new QCheckBox(tr("Change the modified date to"), this);
    // FCMD-23: a date, the one a picture was taken on, or so much later or
    // earlier than it is.
    m_dateHow = new QComboBox(this);
    m_dateHow->setObjectName("dateHow");
    m_dateHow->addItem(tr("this date"), QStringLiteral("date"));
    if (FileTags::canRead(FileTags::Kind::Picture))
        m_dateHow->addItem(tr("the date taken (pictures)"), QStringLiteral("taken"));
    m_dateHow->addItem(tr("later, by"), QStringLiteral("later"));
    m_dateHow->addItem(tr("earlier, by"), QStringLiteral("earlier"));
    m_dateHow->setEnabled(false);
    m_dateBy = new QSpinBox(this);
    m_dateBy->setObjectName("dateBy");
    m_dateBy->setRange(1, 99999);
    m_dateBy->setEnabled(false);
    m_dateUnit = new QComboBox(this);
    m_dateUnit->setObjectName("dateUnit");
    m_dateUnit->addItem(tr("minutes"), 60);
    m_dateUnit->addItem(tr("hours"), 3600);
    m_dateUnit->addItem(tr("days"), 0);
    m_dateUnit->setCurrentIndex(1);
    m_dateUnit->setEnabled(false);
    m_date = new QDateTimeEdit(this);
    m_date->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    m_date->setCalendarPopup(true);
    m_date->setEnabled(false);
    for (QWidget *w : {static_cast<QWidget *>(m_dateHow), static_cast<QWidget *>(m_dateBy), static_cast<QWidget *>(m_dateUnit),
                       static_cast<QWidget *>(m_date)})
        connect(m_setDate, &QCheckBox::toggled, w, &QWidget::setEnabled);
    const auto showHow = [this] {
        const QString how = m_dateHow->currentData().toString();
        const bool by = how == QLatin1String("later") || how == QLatin1String("earlier");
        m_date->setVisible(how == QLatin1String("date"));
        m_dateBy->setVisible(by);
        m_dateUnit->setVisible(by);
    };
    connect(m_dateHow, &QComboBox::currentIndexChanged, this, showHow);
    showHow();
    auto *dateRow = new QHBoxLayout;
    dateRow->addWidget(m_setDate);
    dateRow->addWidget(m_dateHow);
    dateRow->addWidget(m_date);
    dateRow->addWidget(m_dateBy);
    dateRow->addWidget(m_dateUnit);
    dateRow->addStretch(1);
    m_form->addRow(QString(), dateRow);
    if (anyFolder) {
        m_inside = new QCheckBox(tr("Change everything inside the folders too"), this);
        m_inside->setToolTip(tr("Files inside keep whether they can be run; the date changes only on what's chosen."));
        m_form->addRow(QString(), m_inside);
    }
    m_result = new QLabel(this);
    m_result->setWordWrap(true);
    m_result->setFixedWidth(m_valueWidth + fontMetrics().averageCharWidth() * 14);
    m_result->setMinimumHeight(fontMetrics().lineSpacing() * 2);
    layout->addWidget(m_result);
    m_apply = new QPushButton(tr("Apply"), this);
    connect(m_apply, &QPushButton::clicked, this, &PropertiesDialog::apply);
    readAccess();
}

void PropertiesDialog::readAccess() {
    // Each box is ticked if every item has the bit, clear if none does,
    // and in between (left alone) if some do.
    int have[3][3] = {};
    QList<gid_t> groups;
    QDateTime date;
    int counted = 0;
    for (const QString &path : std::as_const(m_paths)) {
        struct stat st;
        if (lstat(QFile::encodeName(path).constData(), &st) != 0 || S_ISLNK(st.st_mode))
            continue;
        ++counted;
        for (int who = 0; who < 3; ++who)
            for (int what = 0; what < 3; ++what)
                have[who][what] += (st.st_mode & bitFor(who, what)) ? 1 : 0;
        if (!groups.contains(st.st_gid))
            groups << st.st_gid;
        if (!date.isValid())
            date = QDateTime::fromSecsSinceEpoch(st.st_mtim.tv_sec);
    }
    for (int who = 0; who < 3; ++who)
        for (int what = 0; what < 3; ++what) {
            QCheckBox *box = m_bits[who][what];
            const bool mixed = have[who][what] > 0 && have[who][what] < counted;
            box->setTristate(mixed);
            box->setCheckState(mixed ? Qt::PartiallyChecked : have[who][what] ? Qt::Checked : Qt::Unchecked);
            box->setEnabled(counted > 0);
        }
    m_group->clear();
    if (groups.size() != 1)
        m_group->addItem(tr("As they are"), -1);
    QList<QPair<gid_t, QString>> choices = Attributes::userGroups();
    if (groups.size() == 1 && std::none_of(choices.cbegin(), choices.cend(), [&](const auto &g) { return g.first == groups.first(); })) {
        // A group the user isn't in: shown, but only theirs can be chosen.
        const QFileInfo info(m_paths.first());
        choices.prepend({groups.first(), info.group().isEmpty() ? QString::number(groups.first()) : info.group()});
    }
    for (const auto &[id, name] : std::as_const(choices))
        m_group->addItem(name, uint(id));
    if (groups.size() == 1)
        m_group->setCurrentIndex(m_group->findData(uint(groups.first())));
    m_setDate->setChecked(false);
    m_date->setDateTime(date.isValid() ? date : QDateTime::currentDateTime());
}

void PropertiesDialog::apply() {
    Attributes::Change change;
    for (int who = 0; who < 3; ++who)
        for (int what = 0; what < 3; ++what) {
            const Qt::CheckState state = m_bits[who][what]->checkState();
            if (state == Qt::PartiallyChecked)
                continue;
            mode_t &set = what == 2 ? change.setRun : change.set;
            mode_t &clear = what == 2 ? change.clearRun : change.clear;
            (state == Qt::Checked ? set : clear) |= bitFor(who, what);
        }
    const QVariant group = m_group->currentData();
    if (group.toInt() != -1)
        change.group = gid_t(group.toUInt());
    if (m_setDate->isChecked()) {
        const QString how = m_dateHow->currentData().toString();
        const int by = m_dateBy->value() * (how == QLatin1String("earlier") ? -1 : 1);
        const int unit = m_dateUnit->currentData().toInt();
        if (how == QLatin1String("date"))
            change.modified = m_date->dateTime();
        else if (how == QLatin1String("taken"))
            change.taken = true;
        else if (unit)
            change.shiftSeconds = qint64(by) * unit;
        else
            change.shiftDays = by;
    }
    change.inside = m_inside && m_inside->isChecked();
    m_apply->setEnabled(false);
    m_result->setText(tr("Changing…"));
    QPointer<PropertiesDialog> self = this;
    QThreadPool::globalInstance()->start([self, paths = m_paths, change] {
        const QStringList errors = Attributes::apply(paths, change);
        QMetaObject::invokeMethod(qApp, [self, errors] {
            if (!self)
                return;
            self->m_apply->setEnabled(true);
            self->m_result->setText(errors.isEmpty() ? tr("Changed.")
                                    : errors.size() == 1 ? errors.first()
                                    : tr("%1 (and %n more problems)", "", int(errors.size() - 1)).arg(errors.first()));
            self->readAccess();
            // The dates shown above follow the change.
            if (self->m_paths.size() == 1) {
                const QFileInfo info(self->m_paths.first());
                self->setLine(QStringLiteral("modified"), longDate(info.lastModified()));
            }
            emit self->applied(errors);
        }, Qt::QueuedConnection);
    });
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
