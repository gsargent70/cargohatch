#pragma once

#include <QList>
#include <QRect>
#include <QString>
#include <QWidget>

class QPainter;

// The shape of a sound file (VWR-09): how loud it is along its length, drawn
// as bars, for thumbnails of music and for the viewer pane.
namespace Waveform {

constexpr int kPeaks = 512;

// kPeaks values from 0 to 255, the loudest part of the file at 255 unless
// it's all silent; empty if it can't be read in a reasonable time. Read once
// and kept in CargoHatch's own cache until the file changes. Not for the main
// thread.
QList<uchar> peaks(const QString &path, bool save = true);

// Bars across `rect`, a pixel of space between them. Those before `played`
// (0 to 1) are drawn in `done`.
void draw(QPainter *painter, const QRect &rect, const QList<uchar> &peaks, const QColor &color,
          const QColor &done = {}, double played = 0);

} // namespace Waveform

// The waveform of what the viewer pane is playing; a click or a drag goes to
// that place in it.
class WaveformView : public QWidget {
    Q_OBJECT

public:
    explicit WaveformView(QWidget *parent = nullptr);
    void setPeaks(const QList<uchar> &peaks);
    const QList<uchar> &peaks() const { return m_peaks; }
    void setPlayed(double played);
    double played() const { return m_played; }
    QSize sizeHint() const override;

signals:
    // From 0, the start, to 1.
    void seekRequested(double place);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private:
    QList<uchar> m_peaks;
    double m_played = 0;
};
