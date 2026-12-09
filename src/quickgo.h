#pragma once

#include <QFrame>
#include <QList>
#include <QString>

class QLineEdit;
class QTreeWidget;

// NAV-11, Quick Go (Ctrl+G): a box to type a few letters of a folder's name
// into, listing the folders it could mean from the open tabs, aliases,
// favourites and the folders visited, best match first. Enter goes there.
class QuickGo : public QFrame {
    Q_OBJECT

public:
    // Where a folder in the list comes from; the order is also how ties
    // are broken, so open tabs come before folders only visited once.
    enum class Kind { Typed, Tab, Alias, Favorite, Frequent, Recent };
    struct Place {
        QString path;
        // What it's called there: an alias's ~name, a favourite's title,
        // otherwise the folder's own name.
        QString label;
        Kind kind = Kind::Recent;
    };
    // Enter, Ctrl+Enter and Shift+Enter.
    enum class Where { Here, NewTab, OtherSide };

    // The places that fit `typed`, best first and at most `max`: every
    // word typed must be in the label or the path, ignoring case and
    // accents. A name that is the word, then one that starts with it, then
    // one with a word starting with it, beat a match anywhere; a match only
    // in the path comes last. A folder offered twice is kept once, from the
    // earliest kind. Nothing typed keeps the order given.
    static QList<Place> rank(const QList<Place> &places, const QString &typed, int max = 50);

    explicit QuickGo(QWidget *parent);

    // Shows the box centred near the top of the window, empty, listing
    // `places` (in the order wanted when nothing is typed).
    void open(const QList<Place> &places);
    QLineEdit *field() const { return m_field; }
    // What is listed now.
    QList<Place> shown() const { return m_shown; }
    int currentRow() const;
    void step(int delta);
    // Closes the box and emits chosen() for the highlighted folder.
    void commit(Where where = Where::Here);

    static QString kindName(Kind kind);

signals:
    void chosen(const QString &path, QuickGo::Where where);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void refresh();

    QLineEdit *m_field;
    QTreeWidget *m_list;
    QList<Place> m_places;
    QList<Place> m_shown;
};
