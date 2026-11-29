#pragma once

#include <QDialog>
#include <QStringList>

class QLabel;
class QLineEdit;
class QTextBrowser;
class QTreeWidget;

// The user guide (CFG-17), under Help → User Guide: docs/GUIDE.md, built
// into the program so it matches the version installed and works offline.
// Its sections are listed down the side, and a field finds text in it. Like
// the Keyboard Shortcuts window, it stays open beside the main window.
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

    // The section and sub-section headings, in order.
    QStringList headings() const;
    // Scrolls to the heading called `title`, or whose slug is `title`.
    bool showHeading(const QString &title);
    // Selects the next place `text` appears, from the start again after the
    // end; false if it's nowhere.
    bool find(const QString &text, bool backwards = false);

    QTextBrowser *browser() const { return m_browser; }
    QLineEdit *findField() const { return m_find; }

private:
    void fillContents();

    QLineEdit *m_find;
    QLabel *m_noMatch;
    QTreeWidget *m_contents;
    QTextBrowser *m_browser;
};
