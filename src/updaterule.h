#pragma once

#include <QDateTime>

class QSettings;

// COPY-04: which files an update copy takes: those not at the other end yet,
// and those that differ from the one there in a way that counts.
struct UpdateRule {
    // Files (and folders) that aren't there yet.
    bool missing = true;
    bool newer = true;
    bool larger = false;
    bool smaller = false;
    // Dates no further apart than this are the same: USB sticks keep them
    // to two seconds, and some drives less closely still.
    int seconds = 2;
    // Dates an hour apart are the same, as in Synchronise.
    bool ignoreHour = false;
    // Sizes no further apart than this are the same.
    int kilobytes = 0;

    struct File {
        // Not for a link: what it takes up says nothing.
        bool hasSize = true;
        qint64 size = 0;
        QDateTime modified;
    };
    // Whether `from` should be copied over `to`, which is there already.
    bool replaces(const File &from, const File &to) const;
    // Whether there's anything it could copy at all.
    bool isEmpty() const { return !missing && !newer && !larger && !smaller; }

    void save(QSettings &settings) const;
    static UpdateRule load(QSettings &settings);

    static constexpr int kMostSeconds = 24 * 3600;
    static constexpr int kMostKilobytes = 1024 * 1024;
};
