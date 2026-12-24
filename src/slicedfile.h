#pragma once

#include <QImage>
#include <QString>

#include <memory>

class QIODevice;

// VWR-25: what a slicer says about a print inside the file it made: its
// picture and a few facts. Read from G-code, Prusa's binary G-code, Bambu's
// .gcode.3mf, and the resin printers' .ctb, .cbddlp, .photon and .goo. Safe
// on any thread.
struct SlicedFile {
    // Null when the slicer put none in.
    QImage picture;
    // Less than 0, all of them, where the file doesn't say.
    qint64 seconds = -1;
    double layerHeight = -1; // millimetres
    qint64 layers = -1;
    double grams = -1;       // of filament or resin
    double metres = -1;      // of filament
    double millilitres = -1; // of resin
    // How many plates the facts are for, where the file holds several.
    int plates = 1;
    // Encrypted by the slicer, so nothing else is known.
    bool encrypted = false;

    bool hasFacts() const;

    // Whether files of this name are read here.
    static bool isSliced(const QString &fileName);
    // Null when there's nothing to say about it. `device` must be able to seek.
    static std::shared_ptr<const SlicedFile> read(QIODevice *device, const QString &fileName);
};
