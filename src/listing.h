#pragma once

#include <QDateTime>
#include <QDialog>
#include <QList>
#include <QStringList>

class QCheckBox;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPrinter;
class QPushButton;
class QSettings;

// FCMD-14: a file list as a table of text, to save, copy or print.
struct Listing {
    enum class Format { Text, Tabs, Csv, WebPage, Count };

    // The folder it's of, and when.
    QString folder;
    QDateTime when;
    QStringList headings;
    // Columns whose text is lined up on the right, such as sizes.
    QList<bool> right;
    QList<QStringList> rows;

    // With `headings`, the columns' titles come first; with `top`, in Text
    // and WebPage, the folder and the date before that.
    // With `noFormulas` (VIEW-29), Tabs and Csv put a ' before a cell that a
    // spreadsheet would take for a formula.
    QString toText(Format format, bool headings, bool top, bool noFormulas = false) const;
    // Onto as many sheets as it takes, the headings again on each.
    void print(QPrinter *printer, bool headings, bool top) const;

    static QString extension(Format format);
};

class ListingDialog : public QDialog {
    Q_OBJECT

public:
    // `selected` has only the items selected, and no rows when none are.
    ListingDialog(const Listing &all, const Listing &selected, const QString &saveIn, QSettings *settings,
                  QWidget *parent = nullptr);

    // As it's set now.
    QString text() const;
    bool saveTo(const QString &path, QString *error) const;

    QComboBox *formatBox() const { return m_format; }
    QCheckBox *headingsBox() const { return m_headings; }
    QCheckBox *topBox() const { return m_top; }
    QCheckBox *selectedBox() const { return m_onlySelected; }
    QCheckBox *noFormulasBox() const { return m_noFormulas; }
    QPlainTextEdit *preview() const { return m_preview; }

private:
    Listing::Format format() const;
    const Listing &listing() const;
    void update();
    void askToSave();
    void askToPrint();

    Listing m_all, m_selected;
    QString m_saveIn;
    QSettings *m_settings;
    QComboBox *m_format;
    QCheckBox *m_headings;
    QCheckBox *m_top;
    QCheckBox *m_onlySelected;
    QCheckBox *m_noFormulas;
    QPlainTextEdit *m_preview;
    QLabel *m_result;
};
