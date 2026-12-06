#include "openwithdialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeDatabase>
#include <QPushButton>
#include <QVBoxLayout>

OpenWithDialog::OpenWithDialog(const QStringList &files, const QString &mimeName, QWidget *parent)
    : QDialog(parent), m_filter(new QLineEdit(this)), m_list(new QListWidget(this)) {
    setWindowTitle(tr("Open With"));
    auto *layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetFixedSize); // see ChooseFolderDialog

    auto *what = new QLabel(files.size() == 1 ? tr("Open %1 with:").arg(QFileInfo(files.first()).fileName())
                                              : tr("Open %n files with:", "", int(files.size())), this);
    what->setTextFormat(Qt::PlainText);
    layout->addWidget(what);
    m_filter->setPlaceholderText(tr("Type to find an application"));
    m_filter->setClearButtonEnabled(true);
    layout->addWidget(m_filter);

    // The ones for the type first, then everything else.
    const QList<Applications::App> suited = mimeName.isEmpty() ? Applications::forFiles(files)
                                                                : Applications::forType(mimeName);
    m_apps = suited;
    for (const Applications::App &app : Applications::all())
        if (std::none_of(suited.cbegin(), suited.cend(), [&](const auto &s) { return s.id == app.id; }))
            m_apps << app;
    const QStringList labels = Applications::labels(m_apps);
    for (int i = 0; i < m_apps.size(); ++i) {
        const Applications::App &app = m_apps.at(i);
        auto *item = new QListWidgetItem(QIcon::fromTheme(app.icon, QIcon::fromTheme(QStringLiteral("application-x-executable"))),
                                         labels.at(i), m_list);
        item->setData(Qt::UserRole, i);
        item->setToolTip(app.id);
        if (i < suited.size()) {
            QFont font = item->font();
            font.setBold(true);
            item->setFont(font);
        }
    }
    m_list->setCurrentRow(0);
    m_list->setIconSize(QSize(24, 24));
    m_list->setFixedSize(fontMetrics().averageCharWidth() * 48, fontMetrics().lineSpacing() * 16);
    layout->addWidget(m_list);

    if (!mimeName.isEmpty()) {
        const QString type = QMimeDatabase().mimeTypeForName(mimeName).comment();
        m_default = new QCheckBox(tr("Always open %1 files with it").arg(type.isEmpty() ? mimeName : type), this);
        layout->addWidget(m_default);
    }

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    QPushButton *open = buttons->addButton(tr("Open"), QDialogButtonBox::AcceptRole);
    open->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_list, &QListWidget::itemActivated, this, &QDialog::accept);
    connect(m_list, &QListWidget::currentItemChanged, this, [open](QListWidgetItem *now) { open->setEnabled(now); });
    connect(m_filter, &QLineEdit::textChanged, this, &OpenWithDialog::refilter);
    layout->addWidget(buttons);

    // Up and down in the filter move through the list.
    m_filter->installEventFilter(this);
    m_filter->setFocus();
}

void OpenWithDialog::refilter() {
    const QString text = m_filter->text().trimmed();
    QListWidgetItem *first = nullptr;
    for (int i = 0; i < m_list->count(); ++i) {
        QListWidgetItem *item = m_list->item(i);
        const Applications::App &app = m_apps.at(item->data(Qt::UserRole).toInt());
        const bool show = text.isEmpty() || item->text().contains(text, Qt::CaseInsensitive) ||
                          app.id.contains(text, Qt::CaseInsensitive);
        item->setHidden(!show);
        if (show && !first)
            first = item;
    }
    m_list->setCurrentItem(first);
}

Applications::App OpenWithDialog::chosen() const {
    const QListWidgetItem *item = m_list->currentItem();
    return item && !item->isHidden() ? m_apps.value(item->data(Qt::UserRole).toInt()) : Applications::App();
}

bool OpenWithDialog::makeDefault() const {
    return m_default && m_default->isChecked();
}

bool OpenWithDialog::eventFilter(QObject *watched, QEvent *event) {
    if (watched == m_filter && event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(event)->key();
        if (key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_PageUp || key == Qt::Key_PageDown) {
            QApplication::sendEvent(m_list, event);
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}
