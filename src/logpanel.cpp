#include "logpanel.h"

#include "mainwindow.h"
#include "operationlog.h"

#include <QCoreApplication>
#include <QEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

QString result(const LoggedOperation &op) {
    if (op.undone)
        return QCoreApplication::translate("LogPanel", "Undone");
    if (op.stopped)
        return QCoreApplication::translate("LogPanel", "Stopped");
    if (!op.problems.isEmpty())
        return QCoreApplication::translate("LogPanel", "%n problems", "", int(op.problems.size()));
    return QCoreApplication::translate("LogPanel", "Done");
}

} // namespace

LogPanel::LogPanel(QWidget *parent)
    : QWidget(parent), m_list(new QTreeWidget(this)), m_undo(new QPushButton(this)), m_redo(new QPushButton(this)),
      m_clear(new QPushButton(this)), m_note(new QLabel(this)) {
    setObjectName("logPanel");
    m_list->setObjectName("logList");
    m_list->setColumnCount(3);
    m_list->setUniformRowHeights(true);
    const int ch = fontMetrics().averageCharWidth();
    m_list->header()->resizeSection(0, ch * 20);
    m_list->header()->resizeSection(1, ch * 60);
    for (QPushButton *b : {m_undo, m_redo, m_clear})
        b->setAutoDefault(false);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 4, 6, 4);
    layout->addWidget(m_list, 1);
    auto *bottom = new QHBoxLayout;
    bottom->addWidget(m_note, 1);
    bottom->addWidget(m_undo);
    bottom->addWidget(m_redo);
    bottom->addWidget(m_clear);
    layout->addLayout(bottom);
    connect(m_undo, &QPushButton::clicked, this, &LogPanel::undoRequested);
    connect(m_redo, &QPushButton::clicked, this, &LogPanel::redoRequested);
    connect(m_clear, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, tr("Clear the Log"),
                                  tr("Forget every operation in the log? What's there to undo goes too.")) ==
            QMessageBox::Yes)
            OperationLog::instance()->clear();
    });
    connect(OperationLog::instance(), &OperationLog::changed, this, &LogPanel::fill);
    retranslate();
}

void LogPanel::retranslate() {
    m_list->setHeaderLabels({tr("When"), tr("What"), tr("Result")});
    m_undo->setText(tr("Undo"));
    m_redo->setText(tr("Redo"));
    m_clear->setText(tr("Clear the Log"));
    m_note->setText(tr("Operations from before CargoHatch last started are kept here, but can't be undone."));
    m_note->setWordWrap(true);
    fill();
}

void LogPanel::changeEvent(QEvent *event) {
    if (event->type() == QEvent::LanguageChange)
        retranslate();
    QWidget::changeEvent(event);
}

void LogPanel::fill() {
    m_list->clear();
    const OperationLog *log = OperationLog::instance();
    const QList<LoggedOperation> &entries = log->entries();
    QList<QTreeWidgetItem *> rows;
    for (auto it = entries.crbegin(); it != entries.crend(); ++it) {
        auto *row = new QTreeWidgetItem({QLocale().toString(it->when, QLocale::ShortFormat),
                                         it->what.isEmpty() ? it->title : it->what, result(*it)});
        for (const LoggedStep &step : it->steps)
            new QTreeWidgetItem(row, {QString(), step.text()});
        for (const QString &problem : it->problems)
            new QTreeWidgetItem(row, {QString(), problem, tr("Problem")});
        rows << row;
    }
    m_list->addTopLevelItems(rows);
    const LoggedOperation *undo = log->nextUndo();
    const LoggedOperation *redo = log->nextRedo();
    m_undo->setText(!undo                 ? tr("Undo")
                    : undo->canBeUndone() ? tr("Undo %1").arg(undo->title)
                                          : tr("Can't Undo %1").arg(undo->title));
    m_redo->setText(redo ? tr("Redo %1").arg(redo->title) : tr("Redo"));
    m_undo->setEnabled(undo && undo->canBeUndone() && !MainWindow::isTurning());
    m_redo->setEnabled(redo && !MainWindow::isTurning());
    m_clear->setEnabled(!entries.isEmpty());
}

QStringList LogPanel::listed() const {
    QStringList list;
    for (int i = 0; i < m_list->topLevelItemCount(); ++i)
        list << m_list->topLevelItem(i)->text(1) + ": " + m_list->topLevelItem(i)->text(2);
    return list;
}
