#pragma once

#include "imageconvert.h"
#include "preview.h"

#include <atomic>
#include <memory>
#include <optional>

#include <QHash>
#include <QPixmap>
#include <QSet>
#include <QStringList>
#include <QWidget>

#include <functional>

class QBuffer;
class QFileSystemWatcher;
class QTimer;
class QLabel;
class QMovie;
class QStackedWidget;
class QMenu;
class QThreadPool;
class QVariantAnimation;
class ImageView;

// VWR-02: a window of its own for looking at pictures, one at a time, with
// the rest of the folder's (or the selection's) a key away. Fits the window
// or zooms, turns and mirrors as the viewer pane does, goes full screen,
// and reads the next picture before it's asked for, so stepping through is
// quick. Only how a picture is shown changes, never the file.
class ImageViewer : public QWidget {
    Q_OBJECT

public:
    explicit ImageViewer(QWidget *parent = nullptr);
    ~ImageViewer() override;

    // Whether the viewer is for a file of this type: any picture, or a file
    // one of the user's converters reads.
    static bool isPicture(const QString &path, const QString &mimeName);

    // Shows `paths[index]`, with the others to step through.
    void open(const QStringList &paths, int index);
    QStringList paths() const { return m_paths; }
    int index() const { return m_index; }
    QString path() const { return m_index >= 0 && m_index < m_paths.size() ? m_paths[m_index] : QString(); }

    // Moves through the pictures, stopping at either end; false if it
    // can't go further.
    bool step(int delta);
    void showFirst();
    void showLast();

    void setFullScreen(bool on);
    bool isFullScreenShown() const { return m_fullScreen; }
    // Fitting enlarges pictures smaller than the window.
    void setEnlarge(bool enlarge);
    bool enlarges() const { return m_enlarge; }

    // VWR-17: the pictures one after another by themselves, full screen.
    struct Slides {
        int seconds = 5;
        bool random = false;
        // Starts again after the last one.
        bool repeat = true;
        bool fade = true;
        bool operator==(const Slides &o) const {
            return seconds == o.seconds && random == o.random && repeat == o.repeat && fade == o.fade;
        }
    };
    void setSlides(const Slides &slides);
    Slides slides() const { return m_slides; }
    void startSlideshow();
    void stopSlideshow();
    bool isSlideshow() const { return m_slideshow; }
    // Holds on the picture shown.
    void pauseSlideshow(bool pause);
    bool isPaused() const { return m_paused; }
    // For tests: how long a slide shows, instead of whole seconds.
    static void setSlideTime(int msecs);
    // Keeps the screen on while slides show; tests put their own here.
    static void setScreenKeeper(std::function<void(bool on)> keeper);

    // VWR-06: what the mouse does.
    enum class Click { Nothing, FullScreen, ActualSize, Close };
    struct Mouse {
        // The wheel goes to the next picture and back; Ctrl still zooms.
        bool wheelSteps = false;
        // A click near the left or right edge does too.
        bool edgeClicks = false;
        Click doubleClick = Click::FullScreen;
        Click middleClick = Click::Nothing;
    };
    void setMouse(const Mouse &mouse);
    static QString clickId(Click click);
    static Click clickFromId(const QString &id, Click otherwise);

    // VWR-03: goes to the picture at `index`.
    void goTo(int index);
    // Whether the list's cursor and the viewer follow each other; the
    // window sees to it, on pictureChanged().
    void setLinked(bool on) { m_linked = on; }
    bool isLinked() const { return m_linked; }

    // CLIP-04: the picture as it's shown, on the clipboard.
    void copyPicture();

    // VWR-04: pictures picked out while looking through them, from any
    // number of folders, in the order they were marked. Kept when the
    // viewer closes, till they're cleared or CargoHatch quits.
    void setMarked(const QString &path, bool on);
    bool isMarked(const QString &path) const { return m_marked.contains(path); }
    QStringList marked() const { return m_marked; }
    void clearMarks();
    // Fills the menu of collections the marked ones can go to.
    void setCollectionFiller(std::function<void(QMenu *)> filler) { m_fillCollections = std::move(filler); }

    // VWR-19: panels over the picture: what's known about it, and how its
    // light and dark are spread.
    void setPanels(bool info, bool histogram);
    bool isInfoShown() const { return m_infoShown; }
    bool isHistogramShown() const { return m_histogramShown; }
    QString infoText() const;
    // How many of the picture's pixels have each value from 0 to 255, for
    // red, green, blue and brightness; counted from a sample of a big one.
    struct Histogram {
        QList<int> red, green, blue, light;
    };
    static Histogram histogramOf(const QImage &image);

    // VWR-18: choosing the part of the picture to keep.
    void setCropping(bool on);
    // Whether turning, mirroring or cropping has left something to save.
    bool isEdited() const;
    // Saves it in the picture's place; the one before goes to the trash.
    void save();
    // As another file, of the kind its name says; asks for the name if not
    // given.
    void saveAs(const QString &path = {});
    // The answer to saveRequested(), once it's done or has failed.
    void savingDone(const QString &path, bool ok);

    ImageView *view() const { return m_view; }
    const Preview &preview() const { return m_preview; }
    bool isLoading() const { return m_loading; }
    // What's said in place of a picture, and the line under it, for tests.
    QString messageText() const;
    QString detailsText() const;
    // Whether `path` has been read already, for tests of reading ahead.
    bool hasRead(const QString &path) const { return m_cache.contains(path); }

signals:
    // A picture has been shown, or said it can't be.
    void loaded();
    void enlargeChanged(bool enlarge);
    // Changed from the viewer's menu or keys.
    void slidesChanged(const ImageViewer::Slides &slides);
    void slideshowChanged(bool on);
    // Another picture is to be shown; it may still have to be read.
    void pictureChanged(const QString &path);
    // From the viewer's menu.
    void linkedChanged(bool on);
    // The marked pictures are to be selected in the list.
    void selectMarkedWanted();
    void panelsChanged(bool info, bool histogram);
    // VWR-18: `path` is to be saved as `target`, which is itself for
    // replacing it.
    void saveRequested(const QString &path, const ImageConvert::Options &options, const QString &target);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void changeEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void showCurrent();
    void request(const QString &path);
    void present(const Preview &preview);
    void readAhead();
    void showMessage(const QString &text);
    void updateDetails();
    void updateTitle();
    bool m_linked = false;
    QStringList m_marked;
    QLabel *m_mark;
    std::function<void(QMenu *)> m_fillCollections;
    // Which way a click at `x`, across the picture's space, goes: 0 for not
    // at an edge.
    int edgeStep(int x) const;
    void act(Click click);
    Mouse m_mouse;
    void updatePanels();
    void placePanels();
    void changeGamma(int steps);
    void readFacts(const QString &path);
    bool m_infoShown = false;
    bool m_histogramShown = false;
    QLabel *m_info, *m_histogram;
    // What ExifTool said about each picture near, by path, as rows.
    QHash<QString, QList<QPair<QString, QString>>> m_facts;
    QSet<QString> m_askedFacts;
    std::shared_ptr<std::atomic<int>> m_latestFacts = std::make_shared<std::atomic<int>>(0);
    bool canEdit() const;
    ImageConvert::Options edits() const;
    // Being saved in its own place, so what's seen is kept till it's there.
    QString m_saving;
    // Saved: it starts upright and whole once it's been read again.
    bool m_startAfresh = false;
    void showMenu(const QPoint &at);
    void clearMovie();
    // The picture `delta` steps on in the order they're shown, or -1.
    int indexAt(int delta) const;
    // Worth keeping: the one shown, and those next to it.
    bool isNear(const QString &path) const;
    void shuffle();
    void nextSlide();
    void waitForNextSlide();
    void changeSlides(const Slides &slides);
    void hidePointer();
    void coverWithLast();
    // VWR-20: the picture shown is watched, and read again when it changes
    // on disk; one deleted or moved away is stepped past.
    void watch();
    void checkFiles();

    QStringList m_paths;
    int m_index = -1;
    // Which way the last step went, so the next picture that way is read
    // first.
    int m_direction = 1;
    Preview m_preview;
    bool m_loading = false;
    bool m_fullScreen = false;
    bool m_enlarge = false;
    bool m_wasMaximized = false;
    // Pictures read, kept for the one shown and its neighbours.
    QHash<QString, Preview> m_cache;
    QSet<QString> m_reading;
    QThreadPool *m_pool;
    QFileSystemWatcher *m_watcher;
    QTimer *m_changed;
    Slides m_slides;
    bool m_slideshow = false;
    bool m_paused = false;
    // Full screen was the slideshow's doing, so it goes with it.
    bool m_slidesFilled = false;
    // Pictures in a row that couldn't be shown.
    int m_unshown = 0;
    // The pictures in the order drawn from the hat; empty when it's the
    // list's.
    QStringList m_shuffled;
    QTimer *m_slideTimer;
    QTimer *m_pointerTimer;
    // The last slide, fading away over the one shown.
    QLabel *m_cover;
    QPixmap m_last;
    QVariantAnimation *m_fade;
    QStackedWidget *m_pages;
    QLabel *m_message;
    ImageView *m_view;
    QLabel *m_details;
    QMovie *m_movie = nullptr;
    QBuffer *m_movieData = nullptr;
};
