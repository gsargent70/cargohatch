#include "waveform.h"

#include "filefacts.h"
#include "thumbnails.h"

#include <QAudioBuffer>
#include <QAudioDecoder>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace {

// An hour of music takes a second or two; a file that takes longer than
// this has no waveform.
constexpr int kMostMs = 15000;
// The loudest sample of so many goes into one value while reading, as the
// length isn't known until the end.
constexpr int kFramesPerValue = 256;

float loudest(const QAudioBuffer &buffer, qsizetype from, qsizetype to) {
    const QAudioFormat format = buffer.format();
    const int bytes = format.bytesPerSample();
    const char *data = buffer.constData<char>();
    float most = 0;
    for (qsizetype i = from * format.channelCount(); i < to * format.channelCount(); ++i)
        most = qMax(most, std::abs(format.normalizedSampleValue(data + i * bytes)));
    return most;
}

// Every kFramesPerValue frames' loudest sample; empty if it can't be read.
QList<float> decode(const QString &path) {
    QList<float> values;
    float most = 0;
    qsizetype inValue = 0;
    QAudioDecoder decoder;
    QEventLoop loop;
    bool finished = false;
    // Left in its own format: asking Qt for another one gives nothing at
    // all for MP3 and FLAC (seen in 6.12).
    QObject::connect(&decoder, &QAudioDecoder::bufferReady, &loop, [&] {
        while (decoder.bufferAvailable()) {
            const QAudioBuffer buffer = decoder.read();
            if (!buffer.isValid() || buffer.format().bytesPerSample() <= 0)
                continue;
            for (qsizetype at = 0; at < buffer.frameCount();) {
                const qsizetype take = qMin<qsizetype>(kFramesPerValue - inValue, buffer.frameCount() - at);
                most = qMax(most, loudest(buffer, at, at + take));
                at += take;
                inValue += take;
                if (inValue == kFramesPerValue) {
                    values << most;
                    most = 0;
                    inValue = 0;
                }
            }
        }
    });
    QObject::connect(&decoder, &QAudioDecoder::finished, &loop, [&] {
        finished = true;
        loop.quit();
    });
    QObject::connect(&decoder, qOverload<QAudioDecoder::Error>(&QAudioDecoder::error), &loop, &QEventLoop::quit);
    QElapsedTimer taken;
    taken.start();
    QTimer stop;
    QObject::connect(&stop, &QTimer::timeout, &loop, [&] {
        if (MediaWork::stopping || taken.elapsed() > kMostMs)
            loop.quit();
    });
    stop.start(50);
    decoder.setSource(QUrl::fromLocalFile(path));
    decoder.start();
    if (decoder.error() == QAudioDecoder::NoError)
        loop.exec();
    decoder.stop();
    if (inValue > 0)
        values << most;
    return finished ? values : QList<float>();
}

} // namespace

QList<uchar> Waveform::peaks(const QString &path, bool save) {
    if (!QFileInfo(path).isFile())
        return {};
    QList<uchar> peaks;
    const QImage kept = Thumbnails::ownCached(path, QStringLiteral("waveforms"));
    if (kept.width() == kPeaks) {
        for (int x = 0; x < kPeaks; ++x)
            peaks << uchar(qGray(kept.pixel(x, 0)));
        return peaks;
    }
    // A picture one pixel wide says it couldn't be read.
    if (!kept.isNull())
        return {};
    const QList<float> values = decode(path);
    if (MediaWork::stopping)
        return {};
    if (!values.isEmpty()) {
        const float most = qMax(0.0001f, *std::max_element(values.cbegin(), values.cend()));
        for (int i = 0; i < kPeaks; ++i) {
            const qsizetype from = i * values.size() / kPeaks;
            const qsizetype to = qMax(from + 1, (i + 1) * values.size() / kPeaks);
            peaks << uchar(qRound(255 * *std::max_element(values.cbegin() + from, values.cbegin() + to) / most));
        }
    }
    if (save) {
        QImage image(peaks.isEmpty() ? 1 : kPeaks, 1, QImage::Format_RGB32);
        image.fill(Qt::black);
        for (int x = 0; x < peaks.size(); ++x)
            image.setPixel(x, 0, qRgb(peaks.at(x), peaks.at(x), peaks.at(x)));
        Thumbnails::keepOwn(path, QStringLiteral("waveforms"), image);
    }
    return peaks;
}

void Waveform::draw(QPainter *painter, const QRect &rect, const QList<uchar> &peaks, const QColor &color,
                    const QColor &done, double played) {
    if (peaks.isEmpty() || rect.width() < 3)
        return;
    const int step = qMax(3, rect.width() / 160);
    const int bars = rect.width() / step;
    for (int i = 0; i < bars; ++i) {
        const qsizetype from = i * peaks.size() / bars;
        const qsizetype to = qMax(from + 1, (i + 1) * peaks.size() / bars);
        const int most = *std::max_element(peaks.cbegin() + from, peaks.cbegin() + qMin(to, peaks.size()));
        const int height = qMax(2, rect.height() * most / 255);
        const bool passed = done.isValid() && i < played * bars;
        painter->fillRect(QRect(rect.left() + i * step, rect.center().y() - height / 2, step - 1, height),
                          passed ? done : color);
    }
}

WaveformView::WaveformView(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("waveform"));
    setMinimumHeight(40);
    setMaximumHeight(160);
}

QSize WaveformView::sizeHint() const {
    return {240, 72};
}

void WaveformView::setPeaks(const QList<uchar> &peaks) {
    m_peaks = peaks;
    m_played = 0;
    setVisible(!peaks.isEmpty());
    update();
}

void WaveformView::setPlayed(double played) {
    m_played = played;
    update();
}

void WaveformView::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    QColor rest = palette().color(QPalette::Text);
    rest.setAlphaF(0.45f);
    Waveform::draw(&painter, rect().adjusted(8, 4, -8, -4), m_peaks, rest, palette().color(QPalette::Accent), m_played);
}

void WaveformView::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton)
        emit seekRequested(qBound(0.0, (event->position().x() - 8) / qMax(1, width() - 16), 1.0));
}

void WaveformView::mouseMoveEvent(QMouseEvent *event) {
    if (event->buttons() & Qt::LeftButton)
        emit seekRequested(qBound(0.0, (event->position().x() - 8) / qMax(1, width() - 16), 1.0));
}
