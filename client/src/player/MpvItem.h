#pragma once

#include <QQuickFramebufferObject>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <memory>

struct MpvCore;

// Qt Quick item that plays video through libmpv's OpenGL render API.
class MpvItem : public QQuickFramebufferObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(double duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged)
    Q_PROPERTY(bool hasMedia READ hasMedia NOTIFY hasMediaChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(double volume READ volume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ muted NOTIFY mutedChanged)
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY tracksChanged)
    Q_PROPERTY(double subDelay READ subDelay NOTIFY subDelayChanged)
    Q_PROPERTY(QString mediaTitle READ mediaTitle NOTIFY mediaTitleChanged)
    Q_PROPERTY(bool buffering READ buffering NOTIFY bufferingChanged)
    Q_PROPERTY(double speed READ speed NOTIFY speedChanged)
    Q_PROPERTY(bool fileLoaded READ fileLoaded NOTIFY fileLoadedChanged)
    Q_PROPERTY(QString fileName READ fileName NOTIFY fileLoadedChanged)
    Q_PROPERTY(QString path READ path NOTIFY fileLoadedChanged)
    Q_PROPERTY(bool eofReached READ eofReached NOTIFY eofReachedChanged) // held on the last frame
    Q_PROPERTY(double subScale READ subScale NOTIFY subScaleChanged)
    Q_PROPERTY(bool hwdecEnabled READ hwdecEnabled WRITE setHwdecEnabled NOTIFY hwdecEnabledChanged)
    Q_PROPERTY(QString hwdecCurrent READ hwdecCurrent NOTIFY hwdecCurrentChanged)

public:
    explicit MpvItem(QQuickItem *parent = nullptr);
    ~MpvItem() override;

    Renderer *createRenderer() const override;

    double position() const { return m_position; }
    double duration() const { return m_duration; }
    bool paused() const { return m_paused; }
    bool hasMedia() const { return m_hasMedia; }
    bool playing() const { return m_hasMedia && !m_paused; }
    double volume() const { return m_volume; }
    bool muted() const { return m_muted; }
    QVariantList tracks() const { return m_tracks; }
    double subDelay() const { return m_subDelay; }
    QString mediaTitle() const { return m_mediaTitle; }
    bool buffering() const { return m_buffering; }
    double speed() const { return m_speed; }
    bool fileLoaded() const { return m_fileLoaded; }
    QString fileName() const { return m_fileName; } // basename of the loaded file (stable, unlike media-title)

    QString path() const { return m_path; } // full path or URL of the loaded file
    bool eofReached() const { return m_eofReached; }
    double subScale() const { return m_subScale; }

    bool hwdecEnabled() const { return m_hwdecEnabled; }
    void setHwdecEnabled(bool enabled);
    QString hwdecCurrent() const { return m_hwdecCurrent; } // "" / "no" = software

    // `path` may be a local path, a file:// URL or another URL.
    Q_INVOKABLE void loadFile(const QString &path);
    Q_INVOKABLE void stop(); // unloads the file (its position is remembered)
    Q_INVOKABLE void togglePause();
    Q_INVOKABLE void seek(double seconds); // absolute
    // Used by the sync controller (engine-issued commands).
    Q_INVOKABLE void setPaused(bool paused);
    Q_INVOKABLE void setSpeed(double speed);
    Q_INVOKABLE void seekExact(double seconds); // "seek <s> absolute+exact"
    // Fresh time-pos read straight from mpv (the observed `position` lags by up to one update);
    // used for sync sampling.
    Q_INVOKABLE double currentPosition() const;
    Q_INVOKABLE void setVolume(double volume);
    Q_INVOKABLE void toggleMute();
    Q_INVOKABLE void setAudioTrack(int id);
    Q_INVOKABLE void setSubTrack(int id); // 0 = off
    Q_INVOKABLE void addSubtitle(const QString &path);
    Q_INVOKABLE void adjustSubDelay(double delta);
    Q_INVOKABLE void resetSubDelay();
    Q_INVOKABLE void setSubScale(double scale);
    void saveStill(const QString &jpgPath); // current frame without subtitles, written in the background
    // Forwards a Qt key event to mpv's input system. Returns true if it was sent.
    Q_INVOKABLE bool sendKey(int qtKey, int modifiers, const QString &text);
    Q_INVOKABLE void sendKeyName(const QString &mpvKey);
    // Persists the playback position of the current file (watch-later entry).
    Q_INVOKABLE void saveWatchLater();

    // Drains the mpv event queue; runs on the Qt thread (queued from mpv's wakeup callback).
    void processEvents();
    // Called on the Qt thread once the renderer has created mpv's render context.
    void onRenderContextReady();

signals:
    void positionChanged();
    void durationChanged();
    void pausedChanged();
    void hasMediaChanged();
    void playingChanged();
    void volumeChanged();
    void mutedChanged();
    void tracksChanged();
    void subDelayChanged();
    void mediaTitleChanged();
    void bufferingChanged();
    void speedChanged();
    void fileLoadedChanged();
    void eofReachedChanged();
    void subScaleChanged();
    void stillSaved();
    void loadFailed(const QString &reason);
    void hwdecEnabledChanged();
    void hwdecCurrentChanged();
    // mpv events, for SyncController.
    void fileStarted();       // MPV_EVENT_START_FILE
    void seekStarted();       // MPV_EVENT_SEEK
    void playbackRestart(double position); // MPV_EVENT_PLAYBACK_RESTART; position = time-pos queried right then
    void shutdown(); // mpv quit (e.g. the "q" key); the UI should close

private:
    void command(const QStringList &args);
    void setPropertyString(const char *name, const QString &value);
    void setPropertyDouble(const char *name, double value);

    std::shared_ptr<MpvCore> m_core;
    double m_position = 0.0;
    double m_duration = 0.0;
    bool m_paused = false;
    bool m_hasMedia = false;
    double m_volume = 100.0;
    bool m_muted = false;
    QVariantList m_tracks;
    double m_subDelay = 0.0;
    QString m_mediaTitle;
    bool m_buffering = false;
    double m_speed = 1.0;
    bool m_fileLoaded = false;
    QString m_fileName;
    QString m_path;
    bool m_eofReached = false;
    double m_subScale = 1.0;
    bool m_hwdecEnabled = false;
    QString m_hwdecCurrent;
    bool m_shutdown = false;
    bool m_renderReady = false;
    QString m_pendingFile; // loadfile before the render context exists leaves mpv with no video output
};
