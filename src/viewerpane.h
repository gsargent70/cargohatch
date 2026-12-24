#pragma once

#include "filefacts.h"
#include "preview.h"

#include <QPointer>
#include <QWidget>

#include <atomic>
#include <memory>

class QAudioOutput;
class QFileSystemWatcher;
class QBuffer;
class QLabel;
class QMediaPlayer;
class QMovie;
class QPlainTextEdit;
class QScrollArea;
class QSlider;
class WaveformView;
class QStackedWidget;
class QThreadPool;
class QTimer;
class QToolButton;
class QVideoWidget;
class FindBar;
class ImageView;
class ModelView;

// The window's viewer pane (LST-09, VWR-01): a preview of the file or folder
// under the cursor in the active side's list. Images, text, a hex dump of
// anything else, the first page of a PDF, audio and video, and the details
// of folders. Files are read on worker threads, so a slow mount never holds
// up the window; only the newest request is shown.
class ViewerPane : public QWidget {
    Q_OBJECT

public:
    explicit ViewerPane(QWidget *parent = nullptr);
    ~ViewerPane() override;

    // Shows `path`, or nothing for an empty path. While locked the pane
    // keeps what it has, unless `force`.
    void showPath(const QString &path, bool force = false);
    QString path() const { return m_path; }
    // What's on show now; None while loading.
    Preview::Kind kind() const { return m_preview.kind; }
    const Preview &preview() const { return m_preview; }
    bool isLoading() const { return m_loading; }

    // A locked pane keeps its file while the selection moves.
    // Puts the keyboard in what's shown, so the arrow keys scroll it.
    void takeFocus();
    void setLocked(bool locked);
    // Whether the lock button shows; QuickShow has no use for it.
    void setLockable(bool lockable);
    bool isLocked() const { return m_locked; }

    // VWR-07, in text: opens the field to find something in it (Ctrl+F there),
    // goes to the next match (1) or the one before (-1), and to a line,
    // counting from 1.
    void openFind();
    void findStep(int step);
    void goToLine(int line);
    FindBar *findBar() const { return m_find; }
    QPlainTextEdit *textView() const { return m_text; }

    void setWrapText(bool wrap);
    // Text files as a hex dump instead.
    void setHex(bool hex);
    bool isHex() const { return m_hex; }
    // Images at their own size, scrolled, rather than fitted to the pane.
    void setActualSize(bool actual);
    bool isActualSize() const { return m_actualSize; }
    // VWR-15: zooms by `factor` about `at` (in the image's own widget), or
    // the middle of the pane; turns by quarter turns, clockwise for
    // positive; mirrors left to right, or top to bottom. Only how it's
    // shown changes, never the file, and a new file starts upright.
    void zoomBy(double factor, QPoint at = QPoint(-1, -1));
    double zoom() const;
    void rotate(int quarters);
    void flip(bool horizontal);
    int quarterTurns() const;
    QSize shownImageSize() const;

    // VWR-23: the 3D model on show, if one is.
    ModelView *modelView() const { return m_model; }
    void setModelGrid(bool on);

    // Stops any playing audio or video.
    void stop();
    // Audio and video start playing when shown, rather than waiting for
    // Play (VWR-16).
    void setAutoPlay(bool on) { m_autoPlay = on; }
    // Folders whose files show only their details (VWR-12): patterns as
    // TabOptions::matchesFolder takes them, and whether network drives
    // count too.
    void setExclusions(const QStringList &patterns, bool network);
    // Whether `path` is somewhere previews are turned off; it may look at
    // the drive, so it's called off the main thread.
    static bool isExcluded(const QString &path, const QStringList &expanded, bool network);
    bool autoPlay() const { return m_autoPlay; }
    // For tests: whether media is playing, and whether a video's picture
    // has been shown.
    bool isPlaying() const;
    bool hasVideoFrame() const;

    // What's shown, for tests: the message, the text, the details line.
    QString messageText() const;
    QString contentText() const;
    QString detailsText() const;

signals:
    void previousRequested();
    void nextRequested();
    void lockChanged(bool locked);
    // Chosen in a 3D model's menu.
    void gridChosen(bool on);
    // A preview has been shown (or a load failed).
    void loaded();
    // The file shown was deleted or moved away (VWR-14).
    void fileRemoved(const QString &path);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void startLoad();
    void present(const Preview &preview);
    void showMessage(const QString &text, const QString &iconName = {});
    void showMessage(const QString &text, const QIcon &icon);
    void showImage(const QImage &image);
    void showText();
    // 16 bytes to a row of the hex dump when they fit, otherwise 8.
    int hexPerRow() const;
    void showMedia();
    void updateButtons();
    void updateDetails();
    void retranslate();
    void clearMovie();
    // VWR-14: watches the file shown, and its folder, which sees it replaced
    // by a program that saves to a new file and renames it over the old.
    void watch();
    void checkFile();

    QString m_path;
    Preview m_preview;
    bool m_loading = false;
    bool m_locked = false;
    bool m_hex = false;
    bool m_wrap = false;
    bool m_actualSize = false;
    bool m_autoPlay = false;
    QStringList m_exclusions; // expanded
    bool m_skipNetwork = false;
    // The file the image's zoom and orientation belong to.
    QString m_orientedPath;
    // A video is played silently until its first picture shows, then
    // paused there (VWR-16).
    bool m_priming = false;
    int m_shownPerRow = 0;
    quint64 m_generation = 0;
    // The same, for the worker threads to see.
    std::shared_ptr<std::atomic<quint64>> m_latest = std::make_shared<std::atomic<quint64>>(0);

    QFileSystemWatcher *m_watcher;
    QTimer *m_changed;
    // Where the text was scrolled to, kept when the file is read again.
    int m_keepScroll = -1;
    QThreadPool *m_pool;
    QTimer *m_delay;
    QLabel *m_title;
    QToolButton *m_previous;
    QToolButton *m_next;
    QToolButton *m_fit;
    QToolButton *m_hexButton;
    QToolButton *m_wireframe;
    QToolButton *m_play;
    QToolButton *m_lock;
    QStackedWidget *m_pages;
    QLabel *m_message;
    ImageView *m_image;
    ModelView *m_model;
    QPlainTextEdit *m_text;
    FindBar *m_find;
    // Where the matches start, and the one gone to.
    QList<int> m_matches;
    int m_match = -1;
    bool m_lockable = true;
    bool canFind() const;
    void findMatches();
    void showMatch(int match);
    void showMatches();
    void closeFind(bool refocus);
    void askForLine();
    void showTextMenu(const QPoint &at);
    QWidget *m_mediaPage = nullptr;
    QVideoWidget *m_video = nullptr;
    QLabel *m_audioLabel = nullptr;
    QSlider *m_position = nullptr;
    // VWR-09: the shape of the sound, and the tags of what's playing.
    WaveformView *m_waveform = nullptr;
    FileFacts m_facts;
    int m_factsRequest = 0;
    void readMediaFacts();
    QLabel *m_time = nullptr;
    QMediaPlayer *m_player = nullptr;
    QAudioOutput *m_audio = nullptr;
    QMovie *m_movie = nullptr;
    QBuffer *m_movieData = nullptr;
    QLabel *m_details;
};
