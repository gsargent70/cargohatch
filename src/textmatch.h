#pragma once

#include <QRegularExpression>
#include <QString>

#include <atomic>
#include <optional>

// Looking for text inside files (FIND-01, FILT-06).
struct TextMatch {
    QString text;
    bool regex = false;
    bool matchCase = false;
    bool wholeWords = false;
    // Any of the words, rather than the text as it stands.
    bool anyWord = false;

    // Ready for matching many files; empty text gives an empty pattern.
    QRegularExpression pattern() const;

    // Whether `pattern` is in `data`, read as UTF-8.
    static bool in(const QRegularExpression &pattern, const QByteArray &data);
    // Reads the file a piece at a time, each piece overlapping the last so
    // that text across the join is still found. Give it regular files only:
    // a pipe or a device could wait for ever. Nothing if it can't be read to
    // the end, or `stop` came first, so neither answer is known.
    static std::optional<bool> inFile(const QRegularExpression &pattern, const QString &path,
                                      const std::atomic<bool> *stop = nullptr);
};
