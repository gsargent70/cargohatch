#pragma once

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QSize>

#include <functional>

struct Model3D;

// VWR-23: draws a 3D model as a picture, without the graphics card, so it
// looks the same on every computer and can be made on any thread, for a
// thumbnail as well as the viewer.
namespace ModelPicture {

// How the model is looked at. Nothing gets smaller further away, so sizes
// can be compared anywhere in the picture.
struct View {
    // Around the upright, then down towards the top, in degrees.
    double turn = 35;
    double tilt = 30;
    // How many times bigger than fitted, and moved by how many of the
    // picture's shorter side.
    double zoom = 1;
    QPointF moved;

    bool operator==(const View &o) const {
        return turn == o.turn && tilt == o.tilt && zoom == o.zoom && moved == o.moved;
    }
};

struct Look {
    QColor color = QColor(0xb8, 0xc4, 0xd0);
    // The triangles' edges bright, and what's between them dark.
    bool wireframe = false;
    // Smooth edges, at four times the work.
    bool smooth = true;
};

// Pixels to a millimetre in a picture of this size.
double scaleFor(const Model3D &model, const View &view, const QSize &size);
// Where a place in the model comes in the picture.
QPointF place(const Model3D &model, const View &view, const QSize &size, double x, double y, double z);

// The model on nothing (see-through). Null if `wanted` said to stop.
QImage draw(const Model3D &model, const View &view, const QSize &size, const Look &look,
            const std::function<bool()> &wanted = {});

} // namespace ModelPicture
