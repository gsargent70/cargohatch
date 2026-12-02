#pragma once

#include <QWidget>

class QStackedWidget;
class QTabBar;
class QToolButton;

// LST-11: a panel along the bottom of the window for the tools that work
// across folders (Find, and later Duplicates and Synchronise), one page at
// a time, picked from its tabs.
class UtilityPanel : public QWidget {
    Q_OBJECT

public:
    explicit UtilityPanel(QWidget *parent = nullptr);

    // `id` names the page in settings ("find").
    void addPage(const QString &id, QWidget *page);
    void setPageTitle(const QString &id, const QString &title);
    void showPage(const QString &id);
    QString currentPage() const;
    QWidget *page(const QString &id) const;

signals:
    void closeRequested();
    void pageChanged(const QString &id);

protected:
    void changeEvent(QEvent *event) override;

private:
    QTabBar *m_tabs;
    QStackedWidget *m_stack;
    QToolButton *m_close;
    QStringList m_ids;
};
