#pragma once

#include "modelpicture.h"

#include <QImage>
#include <QPoint>
#include <QPointer>
#include <QWidget>

#include <atomic>
#include <memory>

class QTimer;

// VWR-23: a 3D model to turn (drag), move (Shift or the middle button) and
// zoom (the wheel). Drawn on a worker thread: roughly while it moves, then
// smoothly once it's still, so the window never waits for a big one.
class ModelView : public QWidget {
    Q_OBJECT

public:
    explicit ModelView(QWidget *parent = nullptr);
    ~ModelView() override;

    // Another state of the same file keeps how it's looked at.
    void setModel(const std::shared_ptr<const Model3D> &model, bool keepView = false);
    const std::shared_ptr<const Model3D> &model() const { return m_model; }

    ModelPicture::View view() const { return m_view; }
    void setView(const ModelPicture::View &view);
    void resetView();
    // About `at`, or the middle of the view.
    void zoomBy(double factor, QPoint at = QPoint(-1, -1));
    void turnBy(double turn, double tilt);

    void setWireframe(bool on);
    bool isWireframe() const { return m_wireframe; }
    // Lines under the model, gridStep() millimetres apart.
    void setGrid(bool on);
    bool hasGrid() const { return m_grid; }
    int gridStep() const;

    // The picture shown, for tests, and whether another is on its way.
    QImage picture() const { return m_picture; }
    bool isDrawing() const;

signals:
    void menuRequested(const QPoint &globalPos);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    // Something changed: draw again, roughly first if it's still moving.
    void changed(bool moving);
    void draw();
    QColor modelColor() const;
    void paintGrid(QPainter &painter) const;

    std::shared_ptr<const Model3D> m_model;
    ModelPicture::View m_view;
    bool m_wireframe = false;
    bool m_grid = true;
    QImage m_picture;
    // What m_picture was drawn as, to stretch it into place till the next.
    ModelPicture::View m_pictureView;
    // Counts the changes; the last one drawn, and whether that was smooth.
    int m_change = 0;
    int m_drawn = -1;
    bool m_smooth = false;
    bool m_running = false;
    bool m_moving = false;
    std::shared_ptr<std::atomic<bool>> m_gone = std::make_shared<std::atomic<bool>>(false);
    std::shared_ptr<std::atomic<int>> m_modelNumber = std::make_shared<std::atomic<int>>(0);
    QTimer *m_still;
    QPoint m_last;
};
