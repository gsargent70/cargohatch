#include "viewerexclusions.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFontDatabase>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

ViewerExclusionsDialog::ViewerExclusionsDialog(const QStringList &patterns, bool network, const QString &current,
                                               QWidget *parent)
    : QDialog(parent),
      m_patterns(new QPlainTextEdit(this)),
      m_network(new QCheckBox(tr("Network drives, such as shares from another computer"), this)),
      m_current(current) {
    setWindowTitle(tr("Folders Without Previews"));
    auto *about = new QLabel(tr("In these folders, and the folders inside them, the viewer pane shows only a "
                                "file's name, type, size and date, without opening it. One folder to a line; "
                                "* and ? stand for any characters, and ~ for your home folder."),
                             this);
    about->setWordWrap(true);
    m_patterns->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_patterns->setPlaceholderText(tr("~/Private\n/mnt/backup*"));
    m_patterns->setPlainText(patterns.join('\n'));
    m_network->setChecked(network);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    QPushButton *add = buttons->addButton(tr("Add Current Folder"), QDialogButtonBox::ActionRole);
    add->setEnabled(!current.isEmpty());
    connect(add, &QPushButton::clicked, this, &ViewerExclusionsDialog::addCurrentFolder);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(about);
    layout->addWidget(m_patterns, 1);
    layout->addWidget(m_network);
    layout->addWidget(buttons);
    resize(520, 340);
}

void ViewerExclusionsDialog::addCurrentFolder() {
    // Written with ~ where it fits, as the user would.
    QString folder = m_current;
    const QString home = QDir::homePath();
    if (folder == home || folder.startsWith(home + '/'))
        folder = '~' + folder.mid(home.size());
    if (patterns().contains(folder))
        return;
    QString text = m_patterns->toPlainText();
    if (!text.isEmpty() && !text.endsWith('\n'))
        text += '\n';
    m_patterns->setPlainText(text + folder);
}

QStringList ViewerExclusionsDialog::patterns() const {
    QStringList list;
    for (const QString &line : m_patterns->toPlainText().split('\n')) {
        const QString pattern = line.trimmed();
        if (!pattern.isEmpty() && !list.contains(pattern))
            list << pattern;
    }
    return list;
}

bool ViewerExclusionsDialog::network() const {
    return m_network->isChecked();
}
