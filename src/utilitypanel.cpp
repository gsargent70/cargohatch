#include "utilitypanel.h"

#include "icons.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

UtilityPanel::UtilityPanel(QWidget *parent)
    : QWidget(parent), m_tabs(new QTabBar(this)), m_stack(new QStackedWidget(this)), m_close(new QToolButton(this)) {
    setObjectName("utilityPanel");
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto *top = new QHBoxLayout;
    top->setContentsMargins(4, 2, 4, 0);
    m_tabs->setDrawBase(false);
    m_tabs->setExpanding(false);
    m_tabs->setDocumentMode(true);
    top->addWidget(m_tabs);
    top->addStretch(1);
    m_close->setAutoRaise(true);
    m_close->setIcon(Icons::close(palette()));
    m_close->setToolTip(tr("Close the panel"));
    top->addWidget(m_close);
    layout->addLayout(top);
    layout->addWidget(m_stack, 1);
    connect(m_close, &QToolButton::clicked, this, &UtilityPanel::closeRequested);
    connect(m_tabs, &QTabBar::currentChanged, this, [this](int index) {
        if (index < 0)
            return;
        m_stack->setCurrentIndex(index);
        emit pageChanged(m_ids.at(index));
    });
}

void UtilityPanel::addPage(const QString &id, QWidget *page) {
    m_ids << id;
    m_stack->addWidget(page);
    m_tabs->addTab(QString());
}

void UtilityPanel::setPageTitle(const QString &id, const QString &title) {
    const int i = int(m_ids.indexOf(id));
    if (i >= 0)
        m_tabs->setTabText(i, title);
}

void UtilityPanel::showPage(const QString &id) {
    const int i = int(m_ids.indexOf(id));
    if (i >= 0)
        m_tabs->setCurrentIndex(i);
}

QString UtilityPanel::currentPage() const {
    const int i = m_tabs->currentIndex();
    return i >= 0 ? m_ids.at(i) : QString();
}

QWidget *UtilityPanel::page(const QString &id) const {
    const int i = int(m_ids.indexOf(id));
    return i >= 0 ? m_stack->widget(i) : nullptr;
}

void UtilityPanel::changeEvent(QEvent *event) {
    if (event->type() == QEvent::PaletteChange)
        m_close->setIcon(Icons::close(palette()));
    QWidget::changeEvent(event);
}
