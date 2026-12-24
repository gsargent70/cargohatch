#include "model3d.h"

#include <QFileInfo>
#include <QHash>
#include <QIODevice>
#include <QXmlStreamReader>
#include <QtEndian>

#include <archive.h>
#include <archive_entry.h>

#include <array>
#include <charconv>
#include <cmath>
#include <cstring>

namespace {

using Problem = Model3D::Problem;
using Wanted = std::function<bool()>;

constexpr qint64 kPiece = 1 << 20;
// Further out than this isn't a place, but a damaged number.
constexpr float kFurthest = 1e9f;

// Collects the triangles, leaving out what can't be drawn.
class Builder {
public:
    explicit Builder(const Wanted &wanted) : m_wanted(wanted) {}

    void add(const QVector3D &a, const QVector3D &b, const QVector3D &c) {
        if (!good(a) || !good(b) || !good(c))
            return;
        if (m_points.size() / 9 >= Model3D::kMostTriangles) {
            m_problem = Problem::TooBig;
            return;
        }
        m_points << a.x() << a.y() << a.z() << b.x() << b.y() << b.z() << c.x() << c.y() << c.z();
    }
    void reserve(qint64 triangles) { m_points.reserve(qMin(triangles, Model3D::kMostTriangles) * 9); }
    // Whether to go on; asked now and then.
    bool goOn() {
        if (m_problem == Problem::None && m_wanted && !m_wanted())
            m_problem = Problem::Stopped;
        return m_problem == Problem::None;
    }
    void fail(Problem problem) {
        if (m_problem == Problem::None)
            m_problem = problem;
    }
    Problem problem() const { return m_problem; }

    std::shared_ptr<const Model3D> finish() {
        if (m_problem == Problem::None && m_points.isEmpty())
            m_problem = Problem::NoSurfaces;
        if (m_problem != Problem::None)
            return {};
        auto model = std::make_shared<Model3D>();
        model->points = std::move(m_points);
        measure(model.get());
        return model;
    }

private:
    static bool good(const QVector3D &p) {
        // False for what isn't a number, too.
        return std::abs(p.x()) < kFurthest && std::abs(p.y()) < kFurthest && std::abs(p.z()) < kFurthest;
    }

    static void measure(Model3D *model) {
        const float *p = model->points.constData();
        const qint64 count = model->points.size();
        float low[3] = {p[0], p[1], p[2]}, high[3] = {p[0], p[1], p[2]};
        for (qint64 i = 0; i < count; ++i) {
            low[i % 3] = std::min(low[i % 3], p[i]);
            high[i % 3] = std::max(high[i % 3], p[i]);
        }
        model->low = {low[0], low[1], low[2]};
        model->high = {high[0], high[1], high[2]};
        // The sum of the pieces between each triangle and one point. Around a
        // closed surface the triangles' directions cancel out, and only then
        // is the sum the volume, wherever that point is.
        double volume = 0, area = 0, way[3] = {0, 0, 0};
        for (qint64 i = 0; i < count; i += 9) {
            double v[9];
            for (int k = 0; k < 9; ++k)
                v[k] = double(p[i + k]) - low[k % 3];
            const double ux = v[3] - v[0], uy = v[4] - v[1], uz = v[5] - v[2];
            const double wx = v[6] - v[0], wy = v[7] - v[1], wz = v[8] - v[2];
            const double nx = uy * wz - uz * wy, ny = uz * wx - ux * wz, nz = ux * wy - uy * wx;
            volume += v[0] * nx + v[1] * ny + v[2] * nz;
            area += std::sqrt(nx * nx + ny * ny + nz * nz);
            way[0] += nx;
            way[1] += ny;
            way[2] += nz;
        }
        const double left = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
        if (area > 0 && left < area * 1e-4 && std::abs(volume) > 0)
            model->volume = std::abs(volume) / 6;
    }

    QList<float> m_points;
    Problem m_problem = Problem::None;
    const Wanted &m_wanted;
};

// --- Text ------------------------------------------------------------------

struct Words {
    const char *at;
    const char *end;

    explicit Words(const QByteArray &line) : at(line.constData()), end(line.constData() + line.size()) {}
    static bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
    QByteArrayView next() {
        while (at < end && isSpace(*at))
            ++at;
        const char *from = at;
        while (at < end && !isSpace(*at))
            ++at;
        return {from, at - from};
    }
    bool number(float *value) {
        QByteArrayView word = next();
        if (word.startsWith('+'))
            word = word.sliced(1);
        const auto [stop, error] = std::from_chars(word.begin(), word.end(), *value);
        // Too small to hold is as good as nothing.
        if (error == std::errc::result_out_of_range)
            *value = 0;
        return !word.isEmpty() && error != std::errc::invalid_argument;
    }
    bool point(QVector3D *p) {
        float x = 0, y = 0, z = 0;
        if (!number(&x) || !number(&y) || !number(&z))
            return false;
        *p = {x, y, z};
        return true;
    }
};

// A line, but never more than so much: a file with none isn't text.
constexpr qint64 kLongestLine = 1 << 20;

// --- STL -------------------------------------------------------------------

void readTextStl(QIODevice *device, Builder *out) {
    QVector3D corners[3];
    int have = 0;
    bool facets = false;
    for (qint64 lines = 0; !device->atEnd(); ++lines) {
        if (lines % 4096 == 0 && !out->goOn())
            return;
        const QByteArray line = device->readLine(kLongestLine);
        if (line.isEmpty())
            break;
        Words words(line);
        const QByteArrayView first = words.next();
        if (first.compare("vertex", Qt::CaseInsensitive) == 0) {
            QVector3D p;
            if (!words.point(&p))
                return out->fail(Problem::NotAModel);
            if (have < 3)
                corners[have] = p;
            ++have;
        } else if (first.compare("endloop", Qt::CaseInsensitive) == 0 || first.compare("endfacet", Qt::CaseInsensitive) == 0) {
            if (have == 3)
                out->add(corners[0], corners[1], corners[2]);
            have = 0;
            facets = true;
        }
    }
    if (!facets)
        out->fail(Problem::NotAModel);
}

void readStl(QIODevice *device, Builder *out) {
    const QByteArray head = device->read(1024);
    if (head.size() < 15)
        return out->fail(Problem::NotAModel);
    const quint32 said = head.size() >= 84 ? qFromLittleEndian<quint32>(head.constData() + 80) : 0;
    const qint64 room = (device->size() - 84) / 50;
    // Programs write "solid" at the start of binary ones too, so the length
    // decides.
    const bool exact = head.size() >= 84 && device->size() == 84 + qint64(said) * 50;
    if (!exact && head.trimmed().left(5).toLower() == "solid" && head.toLower().contains("facet")) {
        device->seek(0);
        return readTextStl(device, out);
    }
    // Cut short, or with something after it, as much as there is.
    if (head.size() < 84 || said == 0 || (!exact && (room < 1 || said > quint32(room) * 2ull + 1000)))
        return out->fail(head.size() >= 84 && said == 0 ? Problem::NoSurfaces : Problem::NotAModel);
    if (said > Model3D::kMostTriangles)
        return out->fail(Problem::TooBig);
    device->seek(84);
    qint64 left = qMin<qint64>(said, room);
    out->reserve(left);
    while (left > 0 && out->goOn()) {
        const QByteArray piece = device->read(qMin<qint64>(left, 20000) * 50);
        const qint64 count = piece.size() / 50;
        if (count == 0)
            break;
        for (qint64 i = 0; i < count; ++i) {
            float v[9];
            qFromLittleEndian<float>(piece.constData() + i * 50 + 12, 9, v);
            out->add({v[0], v[1], v[2]}, {v[3], v[4], v[5]}, {v[6], v[7], v[8]});
        }
        left -= count;
    }
}

// --- OBJ -------------------------------------------------------------------

void readObj(QIODevice *device, Builder *out) {
    QList<QVector3D> points;
    QList<qint64> face;
    QByteArray pending;
    bool known = false;
    qint64 strange = 0;
    for (qint64 lines = 0; !device->atEnd(); ++lines) {
        if (lines % 4096 == 0 && !out->goOn())
            return;
        QByteArray line = device->readLine(kLongestLine);
        if (line.isEmpty())
            break;
        // A compiler's .obj is no text at all.
        if (!known && line.contains('\0'))
            return out->fail(Problem::NotAModel);
        if (line.endsWith("\\\n") || line.endsWith("\\\r\n")) {
            pending += line.left(line.lastIndexOf('\\')) + ' ';
            if (pending.size() > kLongestLine)
                return out->fail(Problem::NotAModel);
            continue;
        }
        if (!pending.isEmpty()) {
            line = pending + line;
            pending.clear();
        }
        Words words(line);
        const QByteArrayView first = words.next();
        if (first == "v") {
            QVector3D p;
            if (!words.point(&p))
                return out->fail(Problem::NotAModel);
            if (points.size() > Model3D::kMostTriangles * 3)
                return out->fail(Problem::TooBig);
            points << p;
            known = true;
        } else if (first == "f") {
            face.clear();
            for (QByteArrayView word = words.next(); !word.isEmpty(); word = words.next()) {
                qint64 at = 0;
                std::from_chars(word.begin(), word.end(), at);
                // Less than nothing counts back from the last one.
                at = at < 0 ? points.size() + at : at - 1;
                if (at < 0 || at >= points.size()) {
                    face.clear();
                    break;
                }
                face << at;
            }
            for (qsizetype i = 2; i < face.size(); ++i)
                out->add(points.at(face.at(0)), points.at(face.at(i - 1)), points.at(face.at(i)));
        } else if (!known && !first.isEmpty() && !first.startsWith('#') && first != "mtllib" && first != "o" &&
                   first != "g" && first != "s" && first != "usemtl" && first != "vn" && first != "vt" && ++strange > 20) {
            return out->fail(Problem::NotAModel);
        }
    }
    if (!known)
        out->fail(Problem::NotAModel);
}

// --- PLY -------------------------------------------------------------------

struct PlyProperty {
    QByteArray name;
    char type = 0;      // c C s S i I f d
    char countType = 0; // for a list
};

struct PlyElement {
    QByteArray name;
    qint64 count = 0;
    QList<PlyProperty> properties;
};

char plyType(QByteArrayView word) {
    static const std::pair<const char *, char> kTypes[] = {
        {"char", 'c'},  {"int8", 'c'},   {"uchar", 'C'}, {"uint8", 'C'}, {"short", 's'},   {"int16", 's'},
        {"ushort", 'S'}, {"uint16", 'S'}, {"int", 'i'},   {"int32", 'i'}, {"uint", 'I'},    {"uint32", 'I'},
        {"float", 'f'}, {"float32", 'f'}, {"double", 'd'}, {"float64", 'd'}};
    for (const auto &[name, type] : kTypes)
        if (word == QByteArrayView(name))
            return type;
    return 0;
}

int plySize(char type) {
    switch (type) {
    case 'c':
    case 'C':
        return 1;
    case 's':
    case 'S':
        return 2;
    case 'd':
        return 8;
    default:
        return 4;
    }
}

// The numbers after a PLY's header, one after another.
class PlyNumbers {
public:
    PlyNumbers(QIODevice *device, bool text, bool big) : m_device(device), m_text(text), m_big(big) {}

    double next(char type) {
        if (m_text) {
            for (;;) {
                while (m_at < m_piece.size() && Words::isSpace(m_piece.at(m_at)))
                    ++m_at;
                if (m_at < m_piece.size())
                    break;
                m_piece = m_device->readLine(kLongestLine);
                m_at = 0;
                if (m_piece.isEmpty()) {
                    m_ended = true;
                    return 0;
                }
            }
            double value = 0;
            const char *from = m_piece.constData() + m_at, *end = m_piece.constData() + m_piece.size();
            const char *stop = std::from_chars(from + (*from == '+'), end, value).ptr;
            while (stop < end && !Words::isSpace(*stop))
                ++stop;
            m_at = stop - m_piece.constData();
            return value;
        }
        const int size = plySize(type);
        if (m_piece.size() - m_at < size) {
            m_piece = m_piece.mid(m_at) + m_device->read(kPiece);
            m_at = 0;
            if (m_piece.size() < size) {
                m_ended = true;
                return 0;
            }
        }
        const char *p = m_piece.constData() + m_at;
        m_at += size;
        switch (type) {
        case 'c':
            return qint8(*p);
        case 'C':
            return quint8(*p);
        case 's':
            return get<qint16>(p);
        case 'S':
            return get<quint16>(p);
        case 'i':
            return get<qint32>(p);
        case 'I':
            return get<quint32>(p);
        case 'f':
            return get<float>(p);
        default:
            return get<double>(p);
        }
    }
    bool ended() const { return m_ended; }

private:
    template <typename T> T get(const char *p) const {
        return m_big ? qFromBigEndian<T>(p) : qFromLittleEndian<T>(p);
    }

    QIODevice *m_device;
    bool m_text, m_big;
    bool m_ended = false;
    QByteArray m_piece;
    qsizetype m_at = 0;
};

void readPly(QIODevice *device, Builder *out) {
    if (device->readLine(100).trimmed() != "ply")
        return out->fail(Problem::NotAModel);
    QList<PlyElement> elements;
    bool text = false, big = false, ready = false;
    for (int lines = 0; lines < 10000 && !device->atEnd(); ++lines) {
        const QByteArray line = device->readLine(10000);
        Words words(line);
        const QByteArrayView first = words.next();
        if (first == "format") {
            const QByteArrayView format = words.next();
            text = format == "ascii";
            big = format == "binary_big_endian";
            if (!text && !big && format != "binary_little_endian")
                return out->fail(Problem::NotAModel);
        } else if (first == "element") {
            PlyElement element;
            element.name = words.next().toByteArray();
            element.count = words.next().toByteArray().toLongLong();
            if (element.count < 0)
                return out->fail(Problem::NotAModel);
            elements << element;
        } else if (first == "property") {
            PlyProperty property;
            QByteArrayView type = words.next();
            if (type == "list") {
                property.countType = plyType(words.next());
                if (!property.countType)
                    return out->fail(Problem::NotAModel);
                type = words.next();
            }
            property.type = plyType(type);
            property.name = words.next().toByteArray();
            if (!property.type || elements.isEmpty())
                return out->fail(Problem::NotAModel);
            elements.last().properties << property;
        } else if (first == "end_header") {
            ready = true;
            break;
        }
    }
    if (!ready)
        return out->fail(Problem::NotAModel);
    PlyNumbers numbers(device, text, big);
    QList<QVector3D> points;
    QList<qint64> face;
    for (const PlyElement &element : std::as_const(elements)) {
        // Without properties there's nothing to read, however many it says.
        if (element.properties.isEmpty())
            continue;
        const bool vertices = element.name == "vertex", faces = element.name == "face";
        if (vertices && element.count > Model3D::kMostTriangles * 3)
            return out->fail(Problem::TooBig);
        for (qint64 i = 0; i < element.count; ++i) {
            if (i % 4096 == 0 && !out->goOn())
                return;
            QVector3D point;
            face.clear();
            for (const PlyProperty &property : element.properties) {
                if (!property.countType) {
                    const double value = numbers.next(property.type);
                    if (vertices && property.name.size() == 1 && property.name.at(0) >= 'x' && property.name.at(0) <= 'z')
                        point[property.name.at(0) - 'x'] = float(value);
                    continue;
                }
                const qint64 many = qint64(numbers.next(property.countType));
                const bool corners = faces && (property.name == "vertex_indices" || property.name == "vertex_index");
                for (qint64 k = 0; k < many && !numbers.ended(); ++k) {
                    const qint64 at = qint64(numbers.next(property.type));
                    if (corners && k < 100000)
                        face << at;
                }
            }
            if (numbers.ended())
                return; // cut short: as much as there is
            if (vertices)
                points << point;
            for (qsizetype k = 2; k < face.size(); ++k) {
                const qint64 a = face.at(0), b = face.at(k - 1), c = face.at(k);
                if (qMin(a, qMin(b, c)) >= 0 && qMax(a, qMax(b, c)) < points.size())
                    out->add(points.at(a), points.at(b), points.at(c));
            }
        }
    }
}

// --- 3MF -------------------------------------------------------------------

// Where a part is put: x, y and z each from the three before, and a move.
struct Placing {
    std::array<double, 12> m{1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};

    QVector3D of(const QVector3D &p) const {
        return {float(p.x() * m[0] + p.y() * m[3] + p.z() * m[6] + m[9]),
                float(p.x() * m[1] + p.y() * m[4] + p.z() * m[7] + m[10]),
                float(p.x() * m[2] + p.y() * m[5] + p.z() * m[8] + m[11])};
    }
    // This one, then `next`.
    Placing then(const Placing &next) const {
        Placing out;
        for (int row = 0; row < 4; ++row)
            for (int column = 0; column < 3; ++column) {
                double sum = row == 3 ? next.m[9 + column] : 0;
                for (int k = 0; k < 3; ++k)
                    sum += m[row * 3 + k] * next.m[k * 3 + column];
                out.m[row * 3 + column] = sum;
            }
        return out;
    }
    static Placing read(QStringView text) {
        Placing out, plain;
        const QByteArray bytes = text.toLatin1();
        Words words(bytes);
        for (double &value : out.m) {
            float number = 0;
            if (!words.number(&number))
                return plain;
            value = number;
        }
        return out;
    }
};

struct Part {
    QString file; // empty: the same one
    QString id;
    Placing placing;
};

struct Object {
    QList<QVector3D> points;
    QList<std::array<quint32, 3>> triangles;
    QList<Part> parts;
};

struct ModelFile {
    QHash<QString, Object> objects;
    QList<Part> build;
    double unit = 1;
};

// One file in a 3MF, a zip, read as it's unpacked.
class ZipEntry : public QIODevice {
public:
    explicit ZipEntry(archive *from) : m_archive(from) { QIODevice::open(QIODevice::ReadOnly); }
    bool isSequential() const override { return true; }
    bool atEnd() const override { return m_ended && QIODevice::atEnd(); }

protected:
    qint64 readData(char *data, qint64 size) override {
        if (m_ended)
            return -1;
        // Qt asks for nothing at times, which isn't the end.
        if (size <= 0)
            return 0;
        const la_ssize_t got = archive_read_data(m_archive, data, size_t(size));
        if (got > 0)
            return got;
        m_ended = true;
        return got < 0 ? -1 : 0;
    }
    qint64 writeData(const char *, qint64) override { return -1; }

private:
    archive *m_archive;
    bool m_ended = false;
};

double unitOf(QStringView name) {
    if (name == u"micron")
        return 0.001;
    if (name == u"centimeter")
        return 10;
    if (name == u"inch")
        return 25.4;
    if (name == u"foot")
        return 304.8;
    if (name == u"meter")
        return 1000;
    return 1;
}

ModelFile readModelFile(QIODevice *device, Builder *out, qint64 *counted) {
    ModelFile file;
    QXmlStreamReader xml(device);
    Object *object = nullptr;
    const auto partOf = [](const QXmlStreamAttributes &attributes) {
        Part part;
        for (const QXmlStreamAttribute &a : attributes) {
            if (a.name() == u"objectid")
                part.id = a.value().toString();
            else if (a.name() == u"transform")
                part.placing = Placing::read(a.value());
            else if (a.name() == u"path")
                part.file = a.value().toString();
        }
        while (part.file.startsWith('/'))
            part.file.remove(0, 1);
        return part;
    };
    for (qint64 i = 0; !xml.atEnd(); ++i) {
        if (i % 4096 == 0 && !out->goOn())
            return file;
        const QXmlStreamReader::TokenType token = xml.readNext();
        if (token == QXmlStreamReader::EndElement && xml.name() == u"object")
            object = nullptr;
        if (token != QXmlStreamReader::StartElement)
            continue;
        const QStringView name = xml.name();
        const QXmlStreamAttributes attributes = xml.attributes();
        if (name == u"vertex" && object) {
            if (++*counted > Model3D::kMostTriangles * 3) {
                out->fail(Problem::TooBig);
                return file;
            }
            object->points << QVector3D(attributes.value(u"x").toFloat(), attributes.value(u"y").toFloat(),
                                        attributes.value(u"z").toFloat());
        } else if (name == u"triangle" && object) {
            if (++*counted > Model3D::kMostTriangles * 3) {
                out->fail(Problem::TooBig);
                return file;
            }
            object->triangles << std::array<quint32, 3>{attributes.value(u"v1").toUInt(), attributes.value(u"v2").toUInt(),
                                                        attributes.value(u"v3").toUInt()};
        } else if (name == u"model") {
            file.unit = unitOf(attributes.value(u"unit"));
        } else if (name == u"object") {
            object = &file.objects[attributes.value(u"id").toString()];
        } else if (name == u"component" && object) {
            object->parts << partOf(attributes);
        } else if (name == u"item") {
            file.build << partOf(attributes);
        }
    }
    return file;
}

// Puts an object and the ones it's made of where they go. `steps` counts
// every one, as a few that hold each other many times over are a great many.
void place(const QHash<QString, ModelFile> &files, const QString &inFile, const Part &part, const Placing &around,
           double unit, int depth, int *steps, Builder *out) {
    if (depth > 20 || ++*steps > 100000 || !out->goOn())
        return;
    const QString name = part.file.isEmpty() ? inFile : part.file;
    const auto file = files.constFind(name);
    if (file == files.cend())
        return;
    const auto object = file->objects.constFind(part.id);
    if (object == file->objects.cend())
        return;
    const Placing here = part.placing.then(around);
    QList<QVector3D> points;
    points.reserve(object->points.size());
    for (const QVector3D &p : object->points)
        points << here.of(p) * float(unit);
    qint64 i = 0;
    for (const auto &[a, b, c] : object->triangles) {
        if (++i % 65536 == 0 && !out->goOn())
            return;
        if (qMax(a, qMax(b, c)) < points.size())
            out->add(points.at(a), points.at(b), points.at(c));
    }
    for (const Part &inner : object->parts)
        place(files, name, inner, here, unit, depth + 1, steps, out);
}

struct Source {
    QIODevice *device;
    QByteArray piece;
};

void read3mf(QIODevice *device, Builder *out) {
    Source source{device, {}};
    archive *zip = archive_read_new();
    archive_read_support_format_zip(zip);
    archive_read_set_callback_data(zip, &source);
    archive_read_set_read_callback(zip, [](archive *, void *data, const void **buffer) -> la_ssize_t {
        auto *from = static_cast<Source *>(data);
        from->piece = from->device->read(kPiece);
        *buffer = from->piece.constData();
        return from->piece.size();
    });
    archive_read_set_seek_callback(zip, [](archive *, void *data, la_int64_t offset, int whence) -> la_int64_t {
        QIODevice *from = static_cast<Source *>(data)->device;
        const qint64 to = offset + (whence == SEEK_SET ? 0 : whence == SEEK_CUR ? from->pos() : from->size());
        return to >= 0 && from->seek(to) ? to : ARCHIVE_FATAL;
    });
    archive_read_set_skip_callback(zip, [](archive *, void *data, la_int64_t request) -> la_int64_t {
        QIODevice *from = static_cast<Source *>(data)->device;
        const qint64 step = qMin<qint64>(request, from->size() - from->pos());
        return step > 0 && from->seek(from->pos() + step) ? step : 0;
    });
    QHash<QString, ModelFile> files;
    QString main;
    qint64 counted = 0;
    if (archive_read_open1(zip) == ARCHIVE_OK) {
        archive_entry *entry = nullptr;
        while (out->goOn() && archive_read_next_header(zip, &entry) == ARCHIVE_OK) {
            const char *utf8 = archive_entry_pathname_utf8(entry);
            QString name = QString::fromUtf8(utf8 ? utf8 : archive_entry_pathname(entry));
            while (name.startsWith('/'))
                name.remove(0, 1);
            if (name.endsWith(QLatin1String(".model"), Qt::CaseInsensitive)) {
                ZipEntry contents(zip);
                files.insert(name, readModelFile(&contents, out, &counted));
            } else if (name == QLatin1String("_rels/.rels")) {
                ZipEntry contents(zip);
                QXmlStreamReader xml(&contents);
                while (!xml.atEnd())
                    if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == u"Relationship" &&
                        xml.attributes().value(u"Type").endsWith(u"/3dmodel")) {
                        main = xml.attributes().value(u"Target").toString();
                        while (main.startsWith('/'))
                            main.remove(0, 1);
                    }
            }
        }
    }
    archive_read_free(zip);
    if (files.isEmpty())
        return out->fail(Problem::NotAModel);
    if (!files.contains(main)) {
        main.clear();
        QStringList names = files.keys();
        names.sort();
        for (const QString &name : std::as_const(names))
            if (main.isEmpty() || (files.value(main).build.isEmpty() && !files.value(name).build.isEmpty()))
                main = name;
    }
    const ModelFile &first = files[main];
    int steps = 0;
    for (const Part &item : first.build)
        place(files, main, item, {}, first.unit, 0, &steps, out);
}

QString kindOf(const QString &fileName) {
    return QFileInfo(fileName).suffix().toLower();
}

} // namespace

bool Model3D::isModel(const QString &fileName) {
    static const QStringList kinds{"stl", "obj", "ply", "3mf"};
    return kinds.contains(kindOf(fileName));
}

std::shared_ptr<const Model3D> Model3D::read(QIODevice *device, const QString &fileName, Problem *problem,
                                             const std::function<bool()> &wanted) {
    Builder out(wanted);
    const QString kind = kindOf(fileName);
    if (kind == QLatin1String("stl"))
        readStl(device, &out);
    else if (kind == QLatin1String("obj"))
        readObj(device, &out);
    else if (kind == QLatin1String("ply"))
        readPly(device, &out);
    else if (kind == QLatin1String("3mf"))
        read3mf(device, &out);
    else
        out.fail(Problem::NotAModel);
    auto model = out.finish();
    if (problem)
        *problem = out.problem();
    return model;
}
