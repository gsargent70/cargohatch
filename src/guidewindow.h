#pragma once

#include <QDialog>
#include <QStringList>
#include <QUrl>

#include <functional>

class QLabel;
class QPushButton;
class QLineEdit;
class QTextBrowser;
class QTreeWidget;

// The user guide (CFG-17), under Help → User Guide: docs/GUIDE.md, built
// into the program so it matches the version installed and works offline.
// Its sections are listed down the side, and a field finds text in it. Like
// the Keyboard Shortcuts window, it stays open beside the main window.
// Open in Browser (CFG-25) shows the same file on GitHub, for this version,
// at the section on screen: there's only ever the one guide.
class GuideWindow : public QDialog {
    Q_OBJECT

public:
    explicit GuideWindow(QWidget *parent = nullptr);

    // The guide as written, in Markdown.
    static QString markdown();
    // The anchor GitHub gives a heading, so links within the guide work
    // there and here: "Sides, source and destination" is
    // "sides-source-and-destination".
    static QString slug(const QString &heading);

    // The guide on GitHub for `version`: its release tag, or master for a
    // version that isn't a release, at `anchor` if there is one.
    static QUrl onlineUrl(const QString &version, const QString &anchor = {});
    // What opens a web page: the desktop's browser, unless a test puts its own.
    static void setUrlOpener(std::function<bool(const QUrl &)> opener);
    // Opens a web page that way.
    static bool openPage(const QUrl &url);

    // GitHub's anchor for the heading at the top of the page now, "" above
    // the first. (No two headings share one: a test sees to it.)
    QString shownAnchor() const;
    // Opens the guide in the browser where it's scrolled to. If none opens,
    // says so with the address, to copy.
    bool openInBrowser();

    // The section and sub-section headings, in order.
    QStringList headings() const;
    // Scrolls to the heading called `title`, or whose slug is `title`.
    bool showHeading(const QString &title);
    // Selects the next place `text` appears, from the start again after the
    // end; false if it's nowhere.
    bool find(const QString &text, bool backwards = false);

    QTextBrowser *browser() const { return m_browser; }
    QLineEdit *findField() const { return m_find; }
    QPushButton *browserButton() const { return m_inBrowser; }
    QLabel *notOpened() const { return m_notOpened; }

private:
    void fillContents();

    QLineEdit *m_find;
    QLabel *m_noMatch;
    QTreeWidget *m_contents;
    QTextBrowser *m_browser;
    QPushButton *m_inBrowser;
    QLabel *m_notOpened;
};
