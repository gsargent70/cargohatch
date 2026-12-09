#include "updates.h"

#include "appimage.h"

#include <QApplication>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace Updates {

namespace {

std::optional<bool> s_offered;
std::function<Cadence()> s_asker;

const char *const kCadence = "updates/cadence";
const char *const kLastCheck = "updates/lastCheck";
const char *const kSkipped = "updates/skipped";

// Says what was found, over `parent`, unless it's been skipped.
void tell(QSettings *settings, QWidget *parent, const Release &release) {
    if (compare(release.version, QApplication::applicationVersion()) <= 0 ||
        settings->value(kSkipped).toString() == release.version)
        return;
    auto *dialog = new Dialog(settings, parent);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->showRelease(release);
    dialog->show();
}

} // namespace

bool isOffered() {
    if (s_offered)
        return *s_offered;
    return !AppImage::file().isEmpty();
}

void setOffered(std::optional<bool> offered) {
    s_offered = offered;
}

void setAsker(std::function<Cadence()> asker) {
    s_asker = std::move(asker);
}

QString feedUrl() {
    const QString url = qEnvironmentVariable("CARGOHATCH_UPDATE_URL");
    return !url.isEmpty() ? url : QStringLiteral("https://api.github.com/repos/gsargent70/cargohatch/releases/latest");
}

std::optional<Release> parse(const QByteArray &json) {
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    QString tag = o.value(QStringLiteral("tag_name")).toString();
    if (tag.startsWith('v'))
        tag.remove(0, 1);
    // Drafts and test releases aren't offered.
    if (tag.isEmpty() || o.value(QStringLiteral("draft")).toBool() || o.value(QStringLiteral("prerelease")).toBool())
        return std::nullopt;
    for (const QString &part : tag.split('.'))
        if (part.isEmpty() || !std::all_of(part.cbegin(), part.cend(), [](QChar c) { return c.isDigit(); }))
            return std::nullopt;
    return Release{tag, o.value(QStringLiteral("html_url")).toString()};
}

int compare(const QString &a, const QString &b) {
    const QStringList x = a.split('.');
    const QStringList y = b.split('.');
    for (int i = 0; i < qMax(x.size(), y.size()); ++i) {
        const int p = i < x.size() ? x[i].toInt() : 0;
        const int q = i < y.size() ? y[i].toInt() : 0;
        if (p != q)
            return p < q ? -1 : 1;
    }
    return 0;
}

QString cadenceId(Cadence cadence) {
    switch (cadence) {
    case Cadence::Never:
        return QStringLiteral("never");
    case Cadence::EachStart:
        return QStringLiteral("start");
    case Cadence::Daily:
        return QStringLiteral("daily");
    case Cadence::Weekly:
        return QStringLiteral("weekly");
    case Cadence::Unasked:
        break;
    }
    return {};
}

Cadence cadence(const QSettings &settings) {
    const QString id = settings.value(kCadence).toString();
    for (Cadence c : {Cadence::Never, Cadence::EachStart, Cadence::Daily, Cadence::Weekly})
        if (id == cadenceId(c))
            return c;
    return Cadence::Unasked;
}

void setCadence(QSettings &settings, Cadence cadence) {
    if (cadence == Cadence::Unasked)
        settings.remove(kCadence);
    else
        settings.setValue(kCadence, cadenceId(cadence));
}

bool isDue(Cadence cadence, const QDateTime &last, const QDateTime &now) {
    switch (cadence) {
    case Cadence::EachStart:
        return true;
    case Cadence::Daily:
        return !last.isValid() || last.secsTo(now) >= 24 * 3600 || last > now;
    case Cadence::Weekly:
        return !last.isValid() || last.secsTo(now) >= 7 * 24 * 3600 || last > now;
    case Cadence::Never:
    case Cadence::Unasked:
        break;
    }
    return false;
}

Checker::Checker(QObject *parent) : QObject(parent), m_network(new QNetworkAccessManager(this)) {}

void Checker::check() {
    QNetworkRequest request{QUrl(feedUrl())};
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("CargoHatch/%1").arg(QApplication::applicationVersion()));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setTransferTimeout(15000);
    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit failed(reply->errorString());
            return;
        }
        if (const std::optional<Release> release = parse(reply->readAll()))
            emit found(*release);
        else
            emit failed(tr("The answer from GitHub didn't name a release."));
    });
}

Dialog::Dialog(QSettings *settings, QWidget *parent)
    : QDialog(parent),
      m_settings(settings),
      m_checker(new Checker(this)),
      m_cadence(new QComboBox(this)),
      m_status(new QLabel(this)),
      m_checkNow(new QPushButton(this)),
      m_page(new QPushButton(this)),
      m_skip(new QPushButton(this)) {
    setObjectName(QStringLiteral("updatesDialog"));
    m_status->setWordWrap(true);
    m_status->setTextFormat(Qt::PlainText);
    m_status->setMinimumWidth(360);
    m_page->hide();
    m_skip->hide();

    auto *form = new QFormLayout;
    form->addRow(tr("Look for a new version:"), m_cadence);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_checkNow);
    buttons->addStretch();
    buttons->addWidget(m_skip);
    buttons->addWidget(m_page);
    auto *close = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(close, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_status);
    layout->addLayout(buttons);
    layout->addWidget(close);

    retranslate();
    connect(m_cadence, &QComboBox::activated, this, [this] {
        setCadence(*m_settings, Cadence(m_cadence->currentData().toInt()));
    });
    connect(m_checkNow, &QPushButton::clicked, this, &Dialog::checkNow);
    connect(m_page, &QPushButton::clicked, this, [this] { QDesktopServices::openUrl(QUrl(m_release.page)); });
    connect(m_skip, &QPushButton::clicked, this, [this] {
        m_settings->setValue(kSkipped, m_release.version);
        m_status->setText(tr("CargoHatch %1 is skipped: you'll hear of the next version after it.").arg(m_release.version));
        m_skip->hide();
    });
    connect(m_checker, &Checker::found, this, [this](const Release &release) {
        m_checkNow->setEnabled(true);
        m_settings->setValue(kLastCheck, QDateTime::currentDateTimeUtc());
        if (compare(release.version, QApplication::applicationVersion()) > 0) {
            showRelease(release);
        } else {
            m_page->hide();
            m_skip->hide();
            m_status->setText(tr("CargoHatch %1 is the newest version.").arg(QApplication::applicationVersion()));
        }
    });
    connect(m_checker, &Checker::failed, this, [this](const QString &why) {
        m_checkNow->setEnabled(true);
        m_status->setText(tr("Couldn't find out: %1").arg(why));
    });
}

void Dialog::retranslate() {
    setWindowTitle(tr("Check for Updates"));
    m_cadence->clear();
    const QList<QPair<Cadence, QString>> choices{{Cadence::Never, tr("Never")},
                                                 {Cadence::EachStart, tr("Each time CargoHatch starts")},
                                                 {Cadence::Daily, tr("Once a day")},
                                                 {Cadence::Weekly, tr("Once a week")}};
    for (const auto &[c, title] : choices)
        m_cadence->addItem(title, int(c));
    const Cadence current = cadence(*m_settings);
    m_cadence->setCurrentIndex(qMax(0, m_cadence->findData(int(current == Cadence::Unasked ? Cadence::Never : current))));
    m_checkNow->setText(tr("Check Now"));
    m_page->setText(tr("Open the Download Page"));
    m_skip->setText(tr("Skip This Version"));
    m_status->setText(tr("This is CargoHatch %1. Looking asks GitHub which version is the newest; nothing is "
                         "downloaded or sent but the version you have.")
                          .arg(QApplication::applicationVersion()));
}

void Dialog::showRelease(const Release &release) {
    m_release = release;
    m_status->setText(tr("CargoHatch %1 is out. You have %2.").arg(release.version, QApplication::applicationVersion()));
    m_page->setVisible(!release.page.isEmpty());
    m_skip->show();
    m_page->setDefault(true);
}

void Dialog::checkNow() {
    m_checkNow->setEnabled(false);
    m_page->hide();
    m_skip->hide();
    m_status->setText(tr("Looking…"));
    m_checker->check();
}

QString Dialog::statusText() const {
    return m_status->text();
}

void atStart(QSettings *settings, QWidget *parent, bool mayAsk) {
    if (!isOffered())
        return;
    Cadence c = cadence(*settings);
    if (c == Cadence::Unasked) {
        if (!mayAsk)
            return;
        if (s_asker) {
            c = s_asker();
        } else {
            QMessageBox box(QMessageBox::Question, QCoreApplication::translate("Updates", "Check for Updates"),
                            QCoreApplication::translate("Updates", "Should CargoHatch look for new versions?"),
                            QMessageBox::NoButton, parent);
            box.setInformativeText(QCoreApplication::translate(
                "Updates", "It asks GitHub once a week which version is the newest, and tells you when there's a "
                           "new one. Nothing is downloaded, and Help → Check for Updates changes this."));
            QPushButton *weekly = box.addButton(QCoreApplication::translate("Updates", "Look Once a Week"),
                                                QMessageBox::AcceptRole);
            box.addButton(QCoreApplication::translate("Updates", "Don't Look"), QMessageBox::RejectRole);
            box.setDefaultButton(weekly);
            box.exec();
            c = box.clickedButton() == weekly ? Cadence::Weekly : Cadence::Never;
        }
        setCadence(*settings, c);
    }
    if (!isDue(c, settings->value(kLastCheck).toDateTime(), QDateTime::currentDateTimeUtc()))
        return;
    // A look at start says nothing unless there's news.
    auto *checker = new Checker(parent);
    QPointer<QWidget> window = parent;
    QObject::connect(checker, &Checker::found, checker, [settings, window, checker](const Release &release) {
        checker->deleteLater();
        settings->setValue(kLastCheck, QDateTime::currentDateTimeUtc());
        tell(settings, window, release);
    });
    QObject::connect(checker, &Checker::failed, checker, &QObject::deleteLater);
    checker->check();
}

} // namespace Updates
