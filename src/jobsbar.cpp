#include "jobsbar.h"

#include "afterjobs.h"
#include "jobs.h"
#include "operationrunner.h"

#include <QComboBox>
#include <QEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

JobsBar::JobsBar(QWidget *parent) : QWidget(parent), m_layout(new QVBoxLayout(this)), m_timer(new QTimer(this)) {
    setObjectName("jobsBar");
    m_layout->setContentsMargins(6, 2, 6, 2);
    m_layout->setSpacing(2);
    m_timer->setInterval(250);
    connect(m_timer, &QTimer::timeout, this, &JobsBar::update);
    connect(Jobs::instance(), &Jobs::changed, this, &JobsBar::rebuild);
    // CFG-08, under the jobs.
    m_afterLine = new QWidget(this);
    auto *line = new QHBoxLayout(m_afterLine);
    line->setContentsMargins(0, 0, 0, 0);
    m_afterLabel = new QLabel(m_afterLine);
    m_afterwards = new QComboBox(m_afterLine);
    m_afterwards->setObjectName("afterJobs");
    m_afterLabel->setBuddy(m_afterwards);
    line->addStretch(1);
    line->addWidget(m_afterLabel);
    line->addWidget(m_afterwards);
    m_layout->addWidget(m_afterLine);
    connect(m_afterwards, &QComboBox::activated, this, [this] {
        Jobs::instance()->setAfterwards(Jobs::Afterwards(m_afterwards->currentData().toInt()));
    });
    connect(Jobs::instance(), &Jobs::afterwardsChanged, this, [this] {
        m_afterwards->setCurrentIndex(m_afterwards->findData(int(Jobs::instance()->afterwards())));
    });
    fillAfterwards();
    rebuild();
}

void JobsBar::rebuild() {
    for (const Row &row : std::as_const(m_rows))
        delete row.widget;
    m_rows.clear();
    for (OperationRunner *job : Jobs::instance()->jobs()) {
        Row row;
        row.job = job;
        row.widget = new QWidget(this);
        auto *line = new QHBoxLayout(row.widget);
        line->setContentsMargins(0, 0, 0, 0);
        row.title = new QLabel(row.widget);
        row.title->setMinimumWidth(fontMetrics().averageCharWidth() * 24);
        row.bar = new QProgressBar(row.widget);
        row.bar->setRange(0, 1000);
        row.bar->setTextVisible(false);
        row.bar->setMaximumHeight(fontMetrics().height() * 2 / 3);
        row.status = new QLabel(row.widget);
        row.status->setMinimumWidth(fontMetrics().averageCharWidth() * 30);
        row.pause = new QPushButton(row.widget);
        row.start = new QPushButton(tr("Start Now"), row.widget);
        row.start->setToolTip(tr("Start it now, rather than after the job before it going to the same drive"));
        row.stop = new QPushButton(tr("Stop"), row.widget);
        row.stop->setToolTip(tr("Stop it, keeping what's done"));
        row.details = new QPushButton(tr("Details"), row.widget);
        row.details->setToolTip(tr("Show its progress window"));
        line->addWidget(row.title);
        line->addWidget(row.bar, 1);
        line->addWidget(row.status);
        for (QPushButton *b : {row.pause, row.start, row.stop, row.details}) {
            b->setAutoDefault(false);
            b->setFocusPolicy(Qt::NoFocus);
            line->addWidget(b);
        }
        QPointer<OperationRunner> guard = job;
        connect(row.pause, &QPushButton::clicked, this, [guard] {
            if (guard)
                guard->operation()->setPaused(!guard->operation()->isPaused());
        });
        connect(row.start, &QPushButton::clicked, this, [guard] {
            if (guard)
                guard->startNow();
        });
        connect(row.stop, &QPushButton::clicked, this, [guard] {
            if (guard)
                guard->stop();
        });
        connect(row.details, &QPushButton::clicked, this, [guard] {
            if (guard)
                guard->showProgress();
        });
        m_layout->insertWidget(m_layout->indexOf(m_afterLine), row.widget);
        m_rows << row;
    }
    setVisible(!m_rows.isEmpty());
    if (m_rows.isEmpty())
        m_timer->stop();
    else
        m_timer->start();
    update();
}

void JobsBar::update() {
    for (const Row &row : std::as_const(m_rows)) {
        OperationRunner *job = row.job;
        if (!job)
            continue;
        const QString destination = job->operation()->destination();
        row.title->setText(destination.isEmpty() ? job->title()
                                                 : tr("%1 to %2").arg(job->title(), QFileInfo(destination).fileName()));
        row.title->setToolTip(destination);
        const qint64 total = job->progressTotal();
        const bool paused = job->operation()->isPaused();
        // COPY-09: how much there is isn't known while it counts, or when it
        // doesn't.
        const bool counting = job->isCounting();
        const bool uncounted = !counting && total == 0 && !job->operation()->countsFirst();
        row.bar->setRange(0, (counting || uncounted) && !paused && !job->isWaiting() ? 0 : 1000);
        row.bar->setValue(total > 0 ? int(job->progressDone() * 1000 / total) : 0);
        QString status;
        if (job->isWaiting())
            status = tr("Waiting for the job before it going to the same drive");
        else if (paused)
            status = tr("Paused");
        else if (counting)
            status = tr("Counting: %n items", "", job->countedItems());
        else if (uncounted && !job->currentPath().isEmpty())
            status = QFileInfo(job->currentPath()).fileName();
        else if (total > 0)
            status = tr("%1% · %2").arg(job->progressDone() * 100 / total).arg(QFileInfo(job->currentPath()).fileName());
        else
            status = tr("Starting…");
        row.status->setText(status);
        row.pause->setText(paused ? tr("Resume") : tr("Pause"));
        row.pause->setVisible(!job->isWaiting());
        row.start->setVisible(job->isWaiting());
        row.details->setVisible(!job->isWaiting());
    }
}

void JobsBar::fillAfterwards() {
    using A = Jobs::Afterwards;
    m_afterLabel->setText(tr("When they're all done:"));
    m_afterwards->clear();
    const QList<std::pair<A, QString>> choices = {{A::Nothing, tr("Do nothing")},
                                                  {A::Quit, tr("Quit CargoHatch")},
                                                  {A::Sleep, tr("Put the computer to sleep")},
                                                  {A::ShutDown, tr("Shut down the computer")}};
    for (const auto &[what, text] : choices)
        if (AfterJobs::can(what))
            m_afterwards->addItem(text, int(what));
    m_afterwards->setToolTip(tr("Once every job is done. It counts down first, so you can stop it, and does nothing if "
                                "a job had a problem or was stopped"));
    m_afterwards->setCurrentIndex(m_afterwards->findData(int(Jobs::instance()->afterwards())));
}

QString JobsBar::status(int row) const {
    return row < m_rows.size() ? m_rows.at(row).status->text() : QString();
}

void JobsBar::changeEvent(QEvent *event) {
    if (event->type() == QEvent::LanguageChange) {
        fillAfterwards();
        rebuild();
    }
    QWidget::changeEvent(event);
}
