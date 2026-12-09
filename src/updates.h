#pragma once

#include <QDateTime>
#include <QDialog>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>
#include <optional>

class QComboBox;
class QLabel;
class QNetworkAccessManager;
class QPushButton;
class QSettings;

// CFG-09: telling the AppImage's users about a new release. The Arch package
// is updated by pacman, so only the AppImage asks. It's off until the user
// says yes, asked once; then it looks at GitHub's latest release at the
// chosen cadence and says so only when there's a version newer than this
// one that hasn't been skipped. It never downloads anything itself: it
// offers the release's page.
namespace Updates {

// Whether this copy offers update checks: it's an AppImage.
bool isOffered();
// For tests: offered or not, whatever the copy is; nullopt goes back.
void setOffered(std::optional<bool> offered);

// Where the latest release is described: GitHub's API, or
// $CARGOHATCH_UPDATE_URL (a file:// URL works) for tests.
QString feedUrl();

struct Release {
    QString version; // "1.1.0", from the tag "v1.1.0"
    QString page;    // the release's page on GitHub
};
// The release in GitHub's answer; nullopt if it isn't one.
std::optional<Release> parse(const QByteArray &json);
// Compares dotted versions number by number: negative, 0 or positive.
int compare(const QString &a, const QString &b);

// How often to look, as kept in the settings ("updates/cadence"); Unasked
// before the user has said.
enum class Cadence { Unasked, Never, EachStart, Daily, Weekly };
Cadence cadence(const QSettings &settings);
void setCadence(QSettings &settings, Cadence cadence);
QString cadenceId(Cadence cadence);
// Whether a look is due, last done at `last` (invalid for never).
bool isDue(Cadence cadence, const QDateTime &last, const QDateTime &now);

// One look at the feed.
class Checker : public QObject {
    Q_OBJECT

public:
    explicit Checker(QObject *parent = nullptr);
    void check();

signals:
    void found(const Updates::Release &release);
    void failed(const QString &why);

private:
    QNetworkAccessManager *m_network;
};

// Help → Check for Updates: how often, Check Now, and what was found, with
// the release's page and Skip This Version when it's newer.
class Dialog : public QDialog {
    Q_OBJECT

public:
    Dialog(QSettings *settings, QWidget *parent = nullptr);
    // Shows `release`, as a look at start found it.
    void showRelease(const Release &release);
    void checkNow();
    QString statusText() const;
    QComboBox *cadenceBox() const { return m_cadence; }
    QPushButton *pageButton() const { return m_page; }
    QPushButton *skipButton() const { return m_skip; }

private:
    void retranslate();
    QSettings *m_settings;
    Checker *m_checker;
    Release m_release;
    QComboBox *m_cadence;
    QLabel *m_status;
    QPushButton *m_checkNow;
    QPushButton *m_page;
    QPushButton *m_skip;
};

// At start: asks once whether to look (unless `mayAsk` is false: the
// program was started to open something, which a question shouldn't
// cover; it's asked at a later start), then looks if it's due. `parent`
// gives the window any question or news is shown over.
void atStart(QSettings *settings, QWidget *parent, bool mayAsk);
// For tests: answers the question at start in place of a person.
void setAsker(std::function<Cadence()> asker);

} // namespace Updates
