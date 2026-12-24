#pragma once

#include <QList>
#include <QString>
#include <QVector3D>

#include <functional>
#include <memory>

class QIODevice;

// VWR-23: the surfaces of a 3D model, read from STL, OBJ, PLY and 3MF files.
// Safe on any thread.
struct Model3D {
    // Three corners to a triangle, x, y and z to a corner, in millimetres
    // with z up, as printers and slicers have it.
    QList<float> points;
    QVector3D low, high;
    // In cubic millimetres; less than 0 where the surface isn't closed, as
    // there's no inside to measure then.
    double volume = -1;

    qint64 triangles() const { return points.size() / 9; }
    QVector3D size() const { return high - low; }
    QVector3D middle() const { return (low + high) / 2; }

    enum class Problem {
        None,
        NotAModel,  // something else under the name, or damaged
        NoSurfaces, // points or lines only, or nothing at all
        TooBig,     // more than kMostTriangles
        Stopped,    // `wanted` said no
    };
    static constexpr qint64 kMostTriangles = 10'000'000;

    // Whether files of this name are read here, going by the extension.
    static bool isModel(const QString &fileName);
    // Reads the model in `device`, which must be able to seek; `fileName` says
    // which kind it is. Null when there's a `problem`.
    static std::shared_ptr<const Model3D> read(QIODevice *device, const QString &fileName, Problem *problem,
                                               const std::function<bool()> &wanted = {});
};
