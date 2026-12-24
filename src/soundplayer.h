#pragma once

#include <atomic>
#include <memory>

#include <QSet>
#include <QStringList>
#include <QWidget>

class QAudioOutput;
class QLabel;
class QMediaPlayer;
class QSlider;
class QToolButton;
class WaveformView;

// FCMD-17: a small window that plays sound files one after another, with
// their waveform, for listening without starting a music program.
class SoundPlayer : public QWidget {
    Q_OBJECT

public:
    explicit SoundPlayer(QWidget *parent = nullptr);

    static bool isSound(const QString &mimeName);

    // Plays `paths` from `index` on.
    void open(const QStringList &paths, int index);
    QStringList paths() const { return m_paths; }
    int index() const { return m_index; }
    QString path() const { return m_paths.value(m_index); }
    // The one after or before; false at either end.
    bool step(int delta);
    void togglePlaying();
    bool isPlaying() const;
    // 0 to 100, as it sounds.
    void setVolume(int percent);
    int volume() const;
    QMediaPlayer *player() const { return m_player; }
    // What's said of the one playing, for tests.
    QString statusText() const;

signals:
    // From the slider or the keys.
    void volumeChanged(int percent);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void changeEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    void play(int index);
    // `file` couldn't be played: on to the next.
    void failed(const QString &file, const QString &why);
    void showText();
    void updateButtons();
    void updateTime();
    void seekBy(int seconds);

    QStringList m_paths;
    int m_index = -1;
    // Those that couldn't be played, so they're passed, but not for ever.
    QSet<QString> m_failed;
    QString m_problem;
    QMediaPlayer *m_player;
    QAudioOutput *m_audio;
    QLabel *m_name, *m_about, *m_time;
    WaveformView *m_waveform;
    QSlider *m_position, *m_volume;
    QToolButton *m_previous, *m_play, *m_next;
    std::shared_ptr<std::atomic<int>> m_latest = std::make_shared<std::atomic<int>>(0);
};
