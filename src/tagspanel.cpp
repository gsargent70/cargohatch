#include "tagspanel.h"

#include "archives.h"
#include "guidewindow.h"
#include "operationlog.h"

#include <QCoreApplication>
#include <QEvent>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMimeDatabase>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace {

const QLatin1String kBetween("; ");

struct Loaded {
    QStringList files;
    QList<FileTags::Values> values;
    QString problem;
    FileTags::Kind kind = FileTags::Kind::None;
    int others = 0;
    int unread = 0;
};

Loaded loadTags(const QStringList &paths) {
    Loaded out;
    const QMimeDatabase mimes;
    QStringList chosen;
    for (const QString &path : paths) {
        const FileTags::Kind kind = Archives::isInside(path)
                                        ? FileTags::Kind::None
                                        : FileTags::kindOf(mimes.mimeTypeForFile(path, QMimeDatabase::MatchExtension).name());
        if (kind == FileTags::Kind::None || !QFileInfo(path).isFile())
            continue;
        if (out.kind == FileTags::Kind::None)
            out.kind = kind;
        if (kind == out.kind)
            chosen << path;
        else
            ++out.others;
    }
    if (chosen.isEmpty())
        return out;
    if (!FileTags::canRead(out.kind)) {
        out.problem = QCoreApplication::translate("TagsPanel", "Install ExifTool to see and change the tags of pictures and PDFs.");
        return out;
    }
    const QList<FileTags::Result> results = FileTags::readAll(chosen, out.kind);
    for (int i = 0; i < chosen.size(); ++i) {
        if (!results.at(i).error.isEmpty()) {
            out.problem = results.at(i).error;
            ++out.unread;
            continue;
        }
        out.files << chosen.at(i);
        out.values << results.at(i).values;
    }
    return out;
}

struct Saved {
    QStringList files;
    QList<LoggedStep> steps;
    QStringList problems;
};

} // namespace

TagsPanel::TagsPanel(QWidget *parent)
    : QWidget(parent), m_note(new QLabel(this)), m_map(new QPushButton(this)), m_save(new QPushButton(this)), m_revert(new QPushButton(this)) {
    setObjectName("tagsPanel");
    m_note->setObjectName("tagsNote");
    m_map->setObjectName("tagsMap");
    m_save->setObjectName("tagsSave");
    m_revert->setObjectName("tagsRevert");
    for (QPushButton *b : {m_map, m_save, m_revert})
        b->setAutoDefault(false);

    // Two columns of fields, scrolled when the panel is low.
    auto *form = new QWidget(this);
    m_grid = new QGridLayout(form);
    m_grid->setContentsMargins(0, 0, 0, 0);
    m_grid->setColumnStretch(1, 1);
    m_grid->setColumnStretch(3, 1);
    auto *scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setWidget(form);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 4, 6, 4);
    layout->addWidget(scroll, 1);
    auto *bottom = new QHBoxLayout;
    m_note->setTextFormat(Qt::PlainText);
    m_note->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    bottom->addWidget(m_note, 1);
    bottom->addWidget(m_map);
    bottom->addWidget(m_save);
    bottom->addWidget(m_revert);
    layout->addLayout(bottom);
    // Only when it's asked for: it tells the map's website the place.
    connect(m_map, &QPushButton::clicked, this, [this] { GuideWindow::openPage(mapPage()); });
    connect(m_save, &QPushButton::clicked, this, &TagsPanel::save);
    connect(m_revert, &QPushButton::clicked, this, &TagsPanel::revert);
    retranslate();
    showFields(FileTags::Kind::Music);
    present();
}

QString TagsPanel::joined(const QStringList &values) {
    return values.join(kBetween);
}

QStringList TagsPanel::split(const QString &field, const QString &text) {
    QStringList values;
    for (const QString &value : FileTags::isList(field) ? text.split(';') : QStringList{text})
        if (!value.trimmed().isEmpty())
            values << value.trimmed();
    return values;
}

void TagsPanel::showFields(FileTags::Kind kind) {
    if (kind == m_kind)
        return;
    m_kind = kind;
    qDeleteAll(m_fields);
    qDeleteAll(m_labels);
    m_fields.clear();
    m_labels.clear();
    const QStringList fields = FileTags::fields(kind);
    for (int row = 0; row < m_grid->rowCount(); ++row)
        m_grid->setRowStretch(row, 0);
    const int rows = int(fields.size() + 1) / 2;
    QWidget *form = m_grid->parentWidget();
    QWidget *last = nullptr;
    for (int i = 0; i < fields.size(); ++i) {
        const QString id = fields.at(i);
        auto *label = new QLabel(form);
        auto *edit = new QLineEdit(form);
        edit->setObjectName("tag-" + id);
        label->setBuddy(edit);
        m_labels.insert(id, label);
        m_fields.insert(id, edit);
        m_grid->addWidget(label, i % rows, i / rows * 2);
        m_grid->addWidget(edit, i % rows, i / rows * 2 + 1);
        // Tab goes through them in order, then to the buttons.
        if (last)
            setTabOrder(last, edit);
        last = edit;
        // Comments can be long, and a cut one would be saved cut.
        edit->setMaxLength(1 << 28);
        connect(edit, &QLineEdit::textEdited, this, [this, id](const QString &text) {
            // Put back as it was, it isn't a change. Where the files differ
            // that's empty: having typed there and thought better of it
            // mustn't take the field out of them all.
            m_touched.removeAll(id);
            if (text != m_shown.value(id))
                m_touched << id;
            updateButtons();
        });
        connect(edit, &QLineEdit::returnPressed, this, &TagsPanel::save);
    }
    setTabOrder(last, m_map);
    setTabOrder(m_map, m_save);
    m_map->setVisible(m_fields.contains("position"));
    setTabOrder(m_save, m_revert);
    m_grid->setRowStretch(rows, 1);
    retranslate();
}

QString TagsPanel::note() const {
    return m_note->text();
}

QUrl TagsPanel::mapPage() const {
    const QLineEdit *edit = m_fields.value("position");
    QString error;
    const QString place = edit ? FileTags::checked("position", {edit->text()}, &error).value(0) : QString();
    const QStringList parts = place.split(", ");
    if (parts.size() != 2)
        return {};
    return QUrl(QStringLiteral("https://www.openstreetmap.org/?mlat=%1&mlon=%2#map=16/%1/%2").arg(parts.at(0), parts.at(1)));
}

void TagsPanel::setFiles(const QStringList &paths) {
    if (paths == m_selected)
        return;
    m_selected = paths;
    reload();
}

void TagsPanel::reload() {
    m_stale = true;
    // Read only while it's on show, and never over what's been typed.
    if (isVisible() && !isChanged() && !m_saving)
        load();
}

void TagsPanel::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    if (m_stale && !isChanged() && !m_saving)
        load();
}

void TagsPanel::load() {
    m_stale = false;
    m_loading = true;
    // What's shown is of the last files: not to be typed in now.
    for (QLineEdit *edit : std::as_const(m_fields))
        edit->setEnabled(false);
    const int request = ++m_request;
    auto *watcher = new QFutureWatcher<Loaded>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, request] {
        watcher->deleteLater();
        if (request != m_request)
            return;
        const Loaded out = watcher->result();
        m_loading = false;
        m_files = out.files;
        m_values = out.values;
        m_problem = out.problem;
        m_others = out.others;
        m_unread = out.unread;
        if (out.kind != FileTags::Kind::None)
            showFields(out.kind);
        m_touched.clear();
        present();
        emit loaded();
    });
    watcher->setFuture(QtConcurrent::run(loadTags, m_selected));
}

void TagsPanel::present() {
    for (auto it = m_fields.cbegin(); it != m_fields.cend(); ++it) {
        QLineEdit *edit = it.value();
        const QSignalBlocker blocker(edit);
        const QStringList first = m_values.isEmpty() ? QStringList() : m_values.first().value(it.key());
        const bool same = std::all_of(m_values.cbegin(), m_values.cend(),
                                      [&](const FileTags::Values &v) { return v.value(it.key()) == first; });
        edit->setText(same ? joined(first) : QString());
        m_shown.insert(it.key(), edit->text());
        edit->setCursorPosition(0);
        edit->setPlaceholderText(same ? FileTags::hint(it.key()) : tr("Several values"));
        edit->setEnabled(!m_files.isEmpty() && !m_saving);
    }
    updateButtons();
}

void TagsPanel::updateButtons() {
    m_save->setEnabled(isChanged() && !m_saving);
    m_revert->setEnabled(isChanged() && !m_saving);
    m_map->setEnabled(!mapPage().isEmpty());
    QString text;
    if (m_files.isEmpty())
        text = m_problem.isEmpty() ? tr("Select music, pictures or PDFs to see and change their tags.") : m_problem;
    else if (m_files.size() == 1)
        text = QFileInfo(m_files.first()).fileName();
    else
        text = tr("%n files", nullptr, int(m_files.size()));
    if (!m_files.isEmpty() && m_others > 0)
        text = tr("%1 (not %n of another kind)", nullptr, m_others).arg(text);
    if (!m_files.isEmpty() && m_unread > 0)
        text = tr("%1 (%n couldn't be read)", nullptr, m_unread).arg(text);
    if (m_saving)
        text = tr("%1: saving…").arg(text);
    else if (isChanged())
        text = tr("%1: changes not saved yet").arg(text);
    m_note->setText(text);
    m_note->setToolTip(m_files.size() == 1 ? m_files.first() : QString());
}

void TagsPanel::revert() {
    if (m_saving)
        return;
    m_touched.clear();
    if (m_stale)
        load();
    else
        present();
}

void TagsPanel::save() {
    if (!isChanged() || isBusy() || (m_refuses && m_refuses()))
        return;
    FileTags::Values changes;
    for (const QString &id : std::as_const(m_touched)) {
        QString error;
        changes.insert(id, FileTags::checked(id, split(id, m_fields.value(id)->text()), &error));
        if (!error.isEmpty()) {
            m_note->setText(error);
            m_fields.value(id)->setFocus();
            m_fields.value(id)->selectAll();
            return;
        }
    }
    m_saving = true;
    for (QLineEdit *edit : std::as_const(m_fields))
        edit->setEnabled(false);
    updateButtons();

    auto *watcher = new QFutureWatcher<Saved>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        watcher->deleteLater();
        const Saved out = watcher->result();
        const QString what = m_files.size() == 1 ? tr("Change the tags of %1").arg(QFileInfo(m_files.first()).fileName())
                                                 : tr("Change the tags of %n files", nullptr, int(m_files.size()));
        OperationLog::instance()->record(tr("Tag Changes"), out.steps, out.problems, false, what);
        m_saving = false;
        if (out.problems.isEmpty()) {
            m_touched.clear();
            load();
        } else {
            // What was typed stays, to try again or to revert.
            m_stale = true;
            for (QLineEdit *edit : std::as_const(m_fields))
                edit->setEnabled(true);
            updateButtons();
        }
        emit saved(out.files, out.problems);
    });
    watcher->setFuture(QtConcurrent::run([files = m_files, changes] {
        Saved out;
        for (const QString &file : files) {
            QString error;
            FileTags::Values before;
            if (FileTags::write(file, changes, &error, &before)) {
                // One that said so already wasn't written.
                if (before.isEmpty())
                    continue;
                out.files << file;
                out.steps << LoggedStep::tagged(file, before);
            } else {
                out.problems << error;
            }
        }
        return out;
    }));
}

void TagsPanel::changeEvent(QEvent *event) {
    if (event->type() == QEvent::LanguageChange)
        retranslate();
    QWidget::changeEvent(event);
}

void TagsPanel::retranslate() {
    for (auto it = m_labels.cbegin(); it != m_labels.cend(); ++it)
        it.value()->setText(tr("%1:").arg(FileTags::title(it.key())));
    m_map->setText(tr("Show on Map"));
    m_map->setToolTip(tr("Opens the position on openstreetmap.org in your browser"));
    m_save->setText(tr("Save"));
    m_revert->setText(tr("Revert"));
    updateButtons();
}
