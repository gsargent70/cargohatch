#pragma once

#include <QDialog>
#include <QList>
#include <QVariant>

#include <functional>

class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QVBoxLayout;

// CFG-01: every setting in one window, in pages, with a search field that
// narrows the pages and the settings on them to those that match.
//
// The window knows nothing about what the settings are: whoever opens it
// passes a function that adds the pages, groups and rows, each row with a
// function that reads its value and one that changes it. A change applies at
// once; refresh() reads every value again after a change made elsewhere.
class PreferencesDialog : public QDialog {
    Q_OBJECT

public:
    using Builder = std::function<void(PreferencesDialog *)>;
    using Items = QList<std::pair<QString, QVariant>>;

    explicit PreferencesDialog(Builder build, QWidget *parent = nullptr);

    // For the builder. Rows go in the last group of the last page.
    // `guide` is the user guide's heading about the page, for Shift+F1
    // (CFG-26).
    void addPage(const QString &title, const QString &guide = {});
    void addGroup(const QString &title);
    QCheckBox *addCheck(const QString &text, std::function<bool()> get, std::function<void(bool)> set,
                        const QString &tip = {});
    // A drop-down list; `items` is read again on each refresh, so the
    // choices can change (tab groups, say).
    QComboBox *addChoice(const QString &text, std::function<Items()> items, std::function<QVariant()> get,
                         std::function<void(const QVariant &)> set, const QString &tip = {});
    QSpinBox *addNumber(const QString &text, int min, int max, const QString &suffix, std::function<int()> get,
                        std::function<void(int)> set);
    // A text field; `set` hears the text when editing finishes.
    QLineEdit *addText(const QString &text, std::function<QString()> get, std::function<void(const QString &)> set,
                       const QString &tip = {});
    // A line of text, read again on each refresh.
    QLabel *addNote(std::function<QString()> text, const QString &words = {});
    QPushButton *addButton(const QString &text, std::function<void()> run, const QString &tip = {});
    // The last row is only enabled while `when` holds.
    void enableWhen(std::function<bool()> when);
    // More words the last row is found by.
    // Words a search finds the last row by: `english` (marked with
    // QT_TR_NOOP) and its translation, so English words find it in any
    // language.
    void addKeywords(const char *english);

    // Reads every value again.
    void refresh();

    void setSearch(const QString &text);
    QString search() const;
    // The pages listed: all of them, or while searching, those with a match.
    QStringList pages() const;
    QString currentPage() const;
    // The guide's heading for the page shown, if it has one.
    QString guideHeading() const;
    bool showPage(const QString &title);
    // The settings shown on the current page, by their text.
    QStringList shownSettings() const;
    // The control for the setting with this text, on any page.
    QWidget *control(const QString &text) const;

protected:
    void changeEvent(QEvent *event) override;

private:
    int rowWidth() const;
    QString broken(const QString &text) const;
    struct Page {
        QString title;
        QWidget *content;
        QVBoxLayout *layout;
        QString guide;
    };
    struct Row {
        QWidget *widget;
        QWidget *control;
        QString text;
        QString words;
        int page;
        QGroupBox *group;
        std::function<void()> read;
        std::function<bool()> enabled;
    };

    void rebuild();
    Row &addRow(QWidget *widget, QWidget *control, const QString &text, const QString &tip);
    void applySearch();
    static QString simplified(const QString &text);

    Builder m_build;
    QLineEdit *m_search;
    QListWidget *m_pageList;
    QStackedWidget *m_stack;
    QLabel *m_nothing;
    QList<Page> m_pages;
    QList<Row> m_rows;
    QList<std::pair<QGroupBox *, QString>> m_groups;
    bool m_reading = false;
};
