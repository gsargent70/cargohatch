#pragma once

#include <QFrame>
#include <QList>
#include <QPointer>
#include <QString>

class QAction;
class QLineEdit;
class QMenuBar;
class QTreeWidget;

// CFG-26: Help → Search Help (Ctrl+F1). Type what you want to do, such as
// "undo a copy", and it lists the menu commands to run and the parts of
// the user guide that fit, best first. Enter runs the command, or opens the
// guide at that part.
class HelpSearch : public QFrame {
    Q_OBJECT

public:
    struct Entry {
        enum class Kind { Command, Section };
        Kind kind = Kind::Section;
        // A command's name, or a heading.
        QString title;
        // The menu it's in, or the section a sub-section is in.
        QString where;
        // More words that find it: a command's tip, a section's text.
        QString text;
        QPointer<QAction> action;
    };

    // Every command in the menus that's shown there.
    static QList<Entry> commands(const QMenuBar *bar);
    // Every heading in the guide, with what's under it.
    static QList<Entry> sections(const QString &markdown);
    // What fits `typed`, best first and at most `max`. Every word typed
    // must be somewhere in the entry, except one-letter words and the
    // likes of "how" and "the". One in the name or heading beats one only
    // in the text; a command comes before a section that fits as well.
    // Nothing typed lists the guide's sections in order.
    static QList<Entry> rank(const QList<Entry> &entries, const QString &typed, int max = 60);

    explicit HelpSearch(QWidget *parent);

    // Shows the box near the top of the window, empty.
    void open(const QList<Entry> &entries);
    QLineEdit *field() const { return m_field; }
    QList<Entry> shown() const { return m_shown; }
    int currentRow() const;
    void step(int delta);
    // Closes the box and runs or shows the highlighted entry. A command
    // that can't be used now leaves the box open.
    void commit();

signals:
    void commandChosen(QAction *action);
    void sectionChosen(const QString &heading);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void refresh();

    QLineEdit *m_field;
    QTreeWidget *m_list;
    QList<Entry> m_entries;
    QList<Entry> m_shown;
};
