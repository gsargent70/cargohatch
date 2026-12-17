#pragma once

#include <QPointer>
#include <QWidget>

class OperationRunner;
class QLabel;
class QProgressBar;
class QPushButton;
class QVBoxLayout;

// LST-13: the file operations under way (COPY-07), along the bottom of the
// window: each with its progress, Pause, Stop and Details (its progress
// window), and Start Now for one waiting its turn. Hidden when there are
// none.
class JobsBar : public QWidget {
    Q_OBJECT

public:
    explicit JobsBar(QWidget *parent = nullptr);
    // How many jobs it lists.
    int count() const { return int(m_rows.size()); }
    // A row's status line, for tests.
    QString status(int row) const;
    // CFG-08: what happens once they're all done.
    class QComboBox *afterwards() const { return m_afterwards; }

protected:
    void changeEvent(QEvent *event) override;

private:
    struct Row {
        QPointer<OperationRunner> job;
        QWidget *widget;
        QLabel *title;
        QProgressBar *bar;
        QLabel *status;
        QPushButton *pause, *start, *stop, *details;
    };
    void rebuild();
    void update();
    void fillAfterwards();

    QVBoxLayout *m_layout;
    QList<Row> m_rows;
    class QTimer *m_timer;
    QWidget *m_afterLine;
    QLabel *m_afterLabel;
    class QComboBox *m_afterwards;
};
