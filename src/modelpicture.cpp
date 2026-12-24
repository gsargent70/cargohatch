#include "modelpicture.h"

#include "model3d.h"

#include <QThread>
#include <QtMath>

#include <atomic>
#include <cmath>
#include <memory>
#include <system_error>
#include <thread>
#include <vector>

namespace {

// Across, up and towards whoever looks, as rows.
struct Turned {
    float m[3][3];
    explicit Turned(const ModelPicture::View &view) {
        const double a = qDegreesToRadians(view.turn), b = qDegreesToRadians(view.tilt);
        const double ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b);
        const double rows[3][3] = {{ca, sa, 0}, {-sa * sb, ca * sb, cb}, {sa * cb, -ca * cb, sb}};
        for (int i = 0; i < 3; ++i)
            for (int k = 0; k < 3; ++k)
                m[i][k] = float(rows[i][k]);
    }
};

// `work` on every one of `threads` at once, this one included.
template <typename Work> void together(int threads, Work work) {
    std::vector<std::thread> others;
    try {
        for (int i = 1; i < threads; ++i)
            others.emplace_back(work);
    } catch (const std::system_error &) {
        // No more to be had: those there are share it.
    }
    work();
    for (std::thread &t : others)
        t.join();
}

constexpr quint64 kNothing = ~0ull;

} // namespace

double ModelPicture::scaleFor(const Model3D &model, const View &view, const QSize &size) {
    // Fitted as it's first seen. It stays that size as it's turned, rather
    // than growing and shrinking.
    const Turned t{View()};
    const QVector3D half = model.size() / 2;
    double across = 1e-9, up = 1e-9;
    for (int k = 0; k < 3; ++k) {
        across += std::abs(t.m[0][k]) * half[k];
        up += std::abs(t.m[1][k]) * half[k];
    }
    return qMin(size.width() / 2.0 / across, size.height() / 2.0 / up) * 0.9 * view.zoom;
}

QPointF ModelPicture::place(const Model3D &model, const View &view, const QSize &size, double x, double y, double z) {
    const Turned t(view);
    const QVector3D middle = model.middle();
    const double scale = scaleFor(model, view, size), side = qMin(size.width(), size.height());
    x -= middle.x();
    y -= middle.y();
    z -= middle.z();
    return {size.width() / 2.0 + (x * t.m[0][0] + y * t.m[0][1] + z * t.m[0][2]) * scale + view.moved.x() * side,
            size.height() / 2.0 - (x * t.m[1][0] + y * t.m[1][1] + z * t.m[1][2]) * scale + view.moved.y() * side};
}

QImage ModelPicture::draw(const Model3D &model, const View &view, const QSize &size, const Look &look,
                          const std::function<bool()> &wanted) {
    if (size.isEmpty() || model.points.isEmpty())
        return {};
    const int fine = look.smooth ? 2 : 1;
    const int width = size.width() * fine, height = size.height() * fine;
    const Turned t(view);
    const QVector3D middle = model.middle();
    const float scale = float(scaleFor(model, view, size) * fine);
    const double side = qMin(size.width(), size.height()) * fine;
    const float left = float(width / 2.0 + view.moved.x() * side), top = float(height / 2.0 + view.moved.y() * side);
    const float ball = qMax(1e-9f, model.size().length());
    // How near it is, then its colour, in one number: the smallest wins, and
    // all threads can write to one picture without waiting for each other.
    const qsizetype pixels = qsizetype(width) * height;
    std::unique_ptr<std::atomic<quint64>[]> buffer(new std::atomic<quint64>[size_t(pixels)]);
    const qint64 triangles = model.triangles();
    const int threads = qBound(1, int(qMin<qint64>(QThread::idealThreadCount(), 1 + triangles / 5000 + pixels / 500000)), 12);
    std::atomic<qsizetype> nextRow{0};
    together(threads, [&] {
        for (qsizetype row; (row = nextRow++) < height;)
            for (qsizetype x = 0; x < width; ++x)
                buffer[size_t(row * width + x)].store(kNothing, std::memory_order_relaxed);
    });
    const float red = float(look.color.redF()), green = float(look.color.greenF()), blue = float(look.color.blueF());
    const float *points = model.points.constData();
    std::atomic<qint64> nextTriangle{0};
    std::atomic<bool> stopped{false};
    constexpr qint64 kBatch = 4096;
    together(threads, [&] {
        for (qint64 from; !stopped && (from = nextTriangle.fetch_add(kBatch)) < triangles;) {
            if (wanted && !wanted()) {
                stopped = true;
                return;
            }
            const qint64 to = qMin(triangles, from + kBatch);
            for (qint64 i = from; i < to; ++i) {
                const float *p = points + i * 9;
                float x[3], y[3], z[3];
                for (int k = 0; k < 3; ++k) {
                    const float px = p[k * 3] - middle.x(), py = p[k * 3 + 1] - middle.y(), pz = p[k * 3 + 2] - middle.z();
                    x[k] = left + (px * t.m[0][0] + py * t.m[0][1] + pz * t.m[0][2]) * scale;
                    y[k] = top - (px * t.m[1][0] + py * t.m[1][1] + pz * t.m[1][2]) * scale;
                    // 0 nearest, 1 furthest.
                    z[k] = 0.5f - (px * t.m[2][0] + py * t.m[2][1] + pz * t.m[2][2]) / ball;
                }
                const float lowX = std::min({x[0], x[1], x[2]}), highX = std::max({x[0], x[1], x[2]});
                const float lowY = std::min({y[0], y[1], y[2]}), highY = std::max({y[0], y[1], y[2]});
                if (!(highX >= 0 && lowX < width && highY >= 0 && lowY < height))
                    continue;
                // The middles of the pixels that can be in it.
                const int x0 = std::max(0, int(std::ceil(lowX - 0.5f))), x1 = std::min(width - 1, int(std::floor(highX - 0.5f)));
                const int y0 = std::max(0, int(std::ceil(lowY - 0.5f))), y1 = std::min(height - 1, int(std::floor(highY - 0.5f)));
                if (x0 > x1 || y0 > y1)
                    continue;
                const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
                if (area == 0)
                    continue;
                // Lit from over the left shoulder; both sides alike, as many
                // files have some triangles the wrong way round.
                float nx = (p[4] - p[1]) * (p[8] - p[2]) - (p[5] - p[2]) * (p[7] - p[1]);
                float ny = (p[5] - p[2]) * (p[6] - p[0]) - (p[3] - p[0]) * (p[8] - p[2]);
                float nz = (p[3] - p[0]) * (p[7] - p[1]) - (p[4] - p[1]) * (p[6] - p[0]);
                const float length = std::sqrt(nx * nx + ny * ny + nz * nz);
                if (!(length > 0))
                    continue;
                const float across = (nx * t.m[0][0] + ny * t.m[0][1] + nz * t.m[0][2]) / length;
                const float up = (nx * t.m[1][0] + ny * t.m[1][1] + nz * t.m[1][2]) / length;
                const float near = (nx * t.m[2][0] + ny * t.m[2][1] + nz * t.m[2][2]) / length;
                const float facing = near < 0 ? -1.0f : 1.0f;
                const float key = std::max(0.0f, facing * (-0.45f * across + 0.60f * up + 0.66f * near));
                const float fill = std::max(0.0f, facing * (0.70f * across + 0.10f * up + 0.70f * near));
                const float light = 0.20f + 0.72f * key + 0.20f * fill;
                const auto colored = [&](float by) {
                    const auto channel = [by](float c) { return quint32(std::min(255.0f, c * by * 255.0f + 0.5f)); };
                    return (channel(red) << 16) | (channel(green) << 8) | channel(blue);
                };
                const quint32 color = colored(light), inner = colored(light * 0.28f);
                const float by = 1 / area;
                // How the three shares, and with them the depth, change from
                // one pixel to the next.
                const float ax = (y[1] - y[2]) * by, bx = (y[2] - y[0]) * by, cx = (y[0] - y[1]) * by;
                const float ay = (x[2] - x[1]) * by, byy = (x[0] - x[2]) * by, cy = (x[1] - x[0]) * by;
                // Shares to pixels, for how far an edge is.
                const float edgeA = 1 / std::max(1e-12f, std::hypot(ax, ay)), edgeB = 1 / std::max(1e-12f, std::hypot(bx, byy)),
                            edgeC = 1 / std::max(1e-12f, std::hypot(cx, cy));
                for (int row = y0; row <= y1; ++row) {
                    const float dy = float(row) + 0.5f;
                    for (int column = x0; column <= x1; ++column) {
                        const float dx = float(column) + 0.5f;
                        const float a = (dx - x[1]) * ax + (dy - y[1]) * ay;
                        const float b = (dx - x[2]) * bx + (dy - y[2]) * byy;
                        const float c = (dx - x[0]) * cx + (dy - y[0]) * cy;
                        // A hair over, so no gap shows between two.
                        if (a < -1e-5f || b < -1e-5f || c < -1e-5f)
                            continue;
                        const bool inside =
                            look.wireframe && std::min({a * edgeA, b * edgeB, c * edgeC}) > 0.55f * float(fine);
                        const float depth = a * z[0] + b * z[1] + c * z[2];
                        const quint64 mine =
                            (quint64(std::clamp(double(depth), 0.0, 1.0) * 4294967000.0) << 32) | (inside ? inner : color);
                        std::atomic<quint64> &pixel = buffer[size_t(qsizetype(row) * width + column)];
                        quint64 there = pixel.load(std::memory_order_relaxed);
                        while (mine < there && !pixel.compare_exchange_weak(there, mine, std::memory_order_relaxed)) {
                        }
                    }
                }
            }
        }
    });
    if (stopped)
        return {};
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    if (image.isNull())
        return {};
    uchar *bits = image.bits();
    const qsizetype stride = image.bytesPerLine();
    std::atomic<int> nextLine{0};
    together(threads, [&] {
        for (int row; (row = nextLine++) < size.height();) {
            auto *line = reinterpret_cast<QRgb *>(bits + row * stride);
            for (int column = 0; column < size.width(); ++column) {
                int r = 0, g = 0, b = 0, there = 0;
                for (int k = 0; k < fine * fine; ++k) {
                    const quint64 v = buffer[size_t((qsizetype(row) * fine + k / fine) * width + column * fine + k % fine)]
                                          .load(std::memory_order_relaxed);
                    if (v == kNothing)
                        continue;
                    r += (v >> 16) & 0xff;
                    g += (v >> 8) & 0xff;
                    b += v & 0xff;
                    ++there;
                }
                const int all = fine * fine;
                line[column] = qRgba(r / all, g / all, b / all, 255 * there / all);
            }
        }
    });
    return image;
}
