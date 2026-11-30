#pragma once

#include <QElapsedTimer>
#include <QWidget>

class ViewerPane;

// VWR-05: Space in a file list shows what's under the cursor big, in a
// frameless popup over the window. Tapping Space keeps it open until Space
// or Escape; holding Space shows it only while held. The arrow keys move
// through the folder with it open.
class QuickShow : public QWidget {
    Q_OBJECT

public:
    explicit QuickShow(QWidget *parent);
    ViewerPane *pane() const { return m_pane; }

    // Shows `path` over `window`. `byKey` is true when Space opened it, so
    // letting go of a held Space closes it.
    void open(const QString &path, QWidget *window, bool byKey);
    // Holding Space at least this long counts as holding rather than tapping.
    static constexpr int kHoldMs = 400;

signals:
    void previousRequested();
    void nextRequested();
    void closed();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    ViewerPane *m_pane;
    QElapsedTimer m_opened;
    // Space is still down from opening it.
    bool m_spaceHeld = false;
};
