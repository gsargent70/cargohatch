#pragma once

#include <QImage>
#include <QScrollArea>

#include "imageconvert.h"

class ImageCanvas;

// A picture in a scroll area, as the viewer pane, QuickShow and the image
// viewer show it: fitted to the space (never enlarged, unless asked), or
// zoomed and scrolled (VWR-15), turned and mirrored as seen, with a
// checkerboard behind see-through parts. The wheel zooms about the mouse
// and dragging moves a zoomed picture about. Only how it's shown changes,
// never the file.
class ImageView : public QScrollArea {
    Q_OBJECT

public:
    explicit ImageView(QWidget *parent = nullptr);

    void setImage(const QImage &image);
    // Back to upright and unmirrored, for a new file.
    void resetOrientation();
    // Fitted to the space, or at its own size.
    void setFit(bool fit);
    bool isFit() const;
    // Fitting enlarges pictures smaller than the space too (VWR-02).
    void setEnlarge(bool enlarge);
    // Zooms by `factor` about `at` (in the canvas), or the middle; from
    // fitting the space down to a few pixels across, up to 16 times.
    void zoomBy(double factor, QPoint at = QPoint(-1, -1));
    // The scale the picture is drawn at, fitted or not.
    double scale() const;
    // Each turn or mirror applies to the picture as it's seen now;
    // clockwise for positive.
    void rotate(int quarters);
    void flip(bool horizontal);
    int quarterTurns() const;
    // Both together, as ImageConvert says it.
    ImageConvert::Turn turned() const;
    // VWR-06: the wheel asks for another picture rather than zooming, which
    // it still does with Ctrl.
    void setWheelSteps(bool on) { m_wheelSteps = on; }
    // Adds to what the wheel has turned, and steps once that's a notch.
    void turnWheel(double notches);

    // VWR-19: 1 shows the picture as it is; more is lighter, less darker.
    // From 0.2 to 5.
    void setGamma(double gamma);
    double gamma() const;
    // A square about the mouse shows the picture three times as big.
    void setMagnifying(bool on);
    bool isMagnifying() const;
    // The picture as it's painted, for tests.
    QImage painted() const;
    // Nothing is clicked when the button that's down comes up.
    void endClick();

    // VWR-18: dragging chooses a part of the picture, and moves or resizes
    // the part chosen; with Shift, it keeps the picture's shape.
    void setCropping(bool on);
    bool isCropping() const;
    // The part chosen, of the picture as it's seen, in its pixels; empty for
    // none.
    void setCrop(const QRect &crop);
    QRect crop() const;
    // The same of the picture upright and unmirrored, each side from 0 to 1.
    QRectF uprightCrop() const;
    // The picture's size as turned, before scaling.
    QSize shownSize() const;
    // Where the picture is drawn in the canvas.
    QRect imageRect() const;
    // What's drawn under the picture where it's not covering: the window's
    // colour, or another (black for full screen).
    void setBackdrop(const QColor &colour);
    // Whether see-through parts have a checkerboard behind them, as at first.
    void setCheckered(bool on);

signals:
    void clicked();
    void doubleClicked();
    // The same with where, in the visible part.
    void clickedAt(const QPoint &at);
    void doubleClickedAt(const QPoint &at);
    void middleClicked();
    // The wheel, when it's for that, or the mouse's back and forward
    // buttons: -1 for the one before, 1 for the next.
    void stepWanted(int delta);
    void menuRequested(const QPoint &globalPos);
    // The scale or fit changed.
    void zoomChanged();
    void cropChanged();

private:
    ImageCanvas *m_canvas;
    bool m_wheelSteps = false;
    // Turns too small to count yet, from wheels finer than a notch.
    double m_turnedBy = 0;
};
