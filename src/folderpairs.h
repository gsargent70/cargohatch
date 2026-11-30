#pragma once

#include <QList>
#include <QString>

class QSettings;

// Folders that go together (LST-25), such as a project and its backup: in
// one of them, the other side can show the other.
namespace FolderPairs {

struct Pair {
    // A folder (which may start with an alias) and its partner; with
    // `pattern`, a regular expression matched against the whole path and
    // what it becomes, where \1 to \9 stand for what its brackets matched.
    QString folder;
    QString partner;
    bool pattern = false;
    // Going into the folder shows its partner on the other side.
    bool automatic = false;
    // …turning on the dual display if need be.
    bool turnsOnDual = true;
    // …and the Navigation Lock (LST-24).
    bool locks = false;
    bool operator==(const Pair &o) const {
        return folder == o.folder && partner == o.partner && pattern == o.pattern && automatic == o.automatic &&
               turnsOnDual == o.turnsOnDual && locks == o.locks;
    }
};

QList<Pair> load(QSettings &settings);
void save(QSettings &settings, const QList<Pair> &pairs);

// What's wrong with a pair, or empty.
QString error(const Pair &pair);

// The folder paired with `path`, or empty if none is. Plain pairs work both
// ways and cover the folders inside too: /work/site/css pairs with
// /backup/site/css. `which`, if given, is set to the pair's index.
QString partnerOf(const QList<Pair> &pairs, const QString &path, int *which = nullptr);

} // namespace FolderPairs
