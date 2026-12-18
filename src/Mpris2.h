#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusObjectPath>
#include <QObject>
#include <QVariantMap>

class Mpris2;

// Adaptor interface org.mpris.MediaPlayer2 (root).
class Mpris2RootAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ canQuit)
    Q_PROPERTY(bool CanRaise READ canRaise)
    Q_PROPERTY(bool HasTrackList READ hasTrackList)
    Q_PROPERTY(QString Identity READ identity)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry)
    Q_PROPERTY(QStringList SupportedUriSchemes READ supportedUriSchemes)
    Q_PROPERTY(QStringList SupportedMimeTypes READ supportedMimeTypes)
public:
    explicit Mpris2RootAdaptor(Mpris2* owner);

    bool canQuit() const { return true; }
    bool canRaise() const { return true; }
    bool hasTrackList() const { return false; }
    QString identity() const { return QStringLiteral("bMusic"); }
    QString desktopEntry() const { return QStringLiteral("bmusic"); }
    QStringList supportedUriSchemes() const;
    QStringList supportedMimeTypes() const;

public slots:
    void Raise();
    void Quit();

private:
    Mpris2* m_owner;
};

// Adaptor interface org.mpris.MediaPlayer2.Player.
class Mpris2PlayerAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ playbackStatus NOTIFY playbackStatusChanged)
    Q_PROPERTY(QString LoopStatus READ loopStatus)
    Q_PROPERTY(double Rate READ rate)
    Q_PROPERTY(bool Shuffle READ shuffle)
    Q_PROPERTY(QVariantMap Metadata READ metadata NOTIFY metadataChanged)
    Q_PROPERTY(double Volume READ volume WRITE setVolume)
    Q_PROPERTY(qlonglong Position READ position NOTIFY positionChanged)
    Q_PROPERTY(double MinimumRate READ minimumRate)
    Q_PROPERTY(double MaximumRate READ maximumRate)
    Q_PROPERTY(bool CanGoNext READ canGoNext NOTIFY canGoNextChanged)
    Q_PROPERTY(bool CanGoPrevious READ canGoPrevious NOTIFY canGoPreviousChanged)
    Q_PROPERTY(bool CanPlay READ canPlay NOTIFY playbackStatusChanged)
    Q_PROPERTY(bool CanPause READ canPause NOTIFY playbackStatusChanged)
    Q_PROPERTY(bool CanSeek READ canSeek NOTIFY canSeekChanged)
    Q_PROPERTY(bool CanControl READ canControl)
public:
    explicit Mpris2PlayerAdaptor(QObject* parent, Mpris2* owner);

    QString playbackStatus() const;
    QString loopStatus() const;
    double rate() const { return 1.0; }
    bool shuffle() const;
    QVariantMap metadata() const;
    double volume() const;
    void setVolume(double v);
    qlonglong position() const;
    double minimumRate() const { return 1.0; }
    double maximumRate() const { return 1.0; }
    bool canGoNext() const;
    bool canGoPrevious() const;
    bool canPlay() const;
    bool canPause() const;
    bool canSeek() const;
    bool canControl() const { return true; }

public slots:
    void Next();
    void Previous();
    void Pause();
    void PlayPause();
    void Stop();
    void Play();
    void Seek(qlonglong offset);
    void SetPosition(const QDBusObjectPath& trackId, qlonglong position);
    void OpenUri(const QString& uri);

signals:
    void Seeked(qlonglong position);
    void playbackStatusChanged();
    void metadataChanged();
    void positionChanged();
    void canGoNextChanged();
    void canGoPreviousChanged();
    void canSeekChanged();

private:
    Mpris2* m_owner;
};

// Registrasi D-Bus MPRIS2: org.mpris.MediaPlayer2.bMusic di /org/mpris/MediaPlayer2.
// MainWindow memperbarui metadata/status dan menyambungkan sinyal kontrolnya.
class Mpris2 : public QObject {
    Q_OBJECT
public:
    explicit Mpris2(QObject* parent = nullptr);

    // false bila session bus tidak tersedia atau nama layanan sudah dipakai.
    bool registerService();

    // --- state yang dibaca adaptor ---
    QString playbackStatus() const { return m_status; }
    QString loopStatus() const { return m_loopStatus; }
    bool shuffle() const { return m_shuffle; }
    QVariantMap metadata() const { return m_metadata; }
    double volume() const { return m_volume; }
    qlonglong positionUs() const { return m_positionUs; }
    bool canGoNext() const { return m_canGoNext; }
    bool canGoPrevious() const { return m_canGoPrevious; }
    bool canSeek() const { return m_canSeek; }
    bool canPlay() const { return m_canPlay; }

    // --- pembaruan dari MainWindow (memancarkan PropertiesChanged via NOTIFY) ---
    void setPlaybackStatus(const QString& status);  // "Playing" | "Paused" | "Stopped"
    void setMetadata(const QVariantMap& metadata);
    void setVolumeState(double v);
    void setPositionUs(qlonglong us);
    void setCanGoNext(bool can);
    void setCanGoPrevious(bool can);
    void setCanSeek(bool can);
    void setCanPlay(bool can);
    void setShuffleState(bool on);
    void setLoopStatusState(const QString& status);  // "None" | "Playlist" | "Track"

signals:
    // permintaan kontrol dari applet media desktop / keyboard media
    void playPauseRequested();
    void nextRequested();
    void previousRequested();
    void pauseRequested();
    void playRequested();
    void stopRequested();
    void seekRequested(qlonglong offsetUs);
    void setPositionRequested(qlonglong positionUs);
    void raiseRequested();
    void quitRequested();
    void openUriRequested(const QString& uri);
    void shuffleRequested(bool on);
    void loopStatusRequested(const QString& status);
    void volumeRequested(double volume01);

private:
    friend class Mpris2PlayerAdaptor;
    friend class Mpris2RootAdaptor;

    Mpris2PlayerAdaptor* m_playerAdaptor = nullptr;
    QObject* m_playerHost = nullptr;
    QString m_status = QStringLiteral("Stopped");
    QString m_loopStatus = QStringLiteral("None");
    bool m_shuffle = false;
    QVariantMap m_metadata;
    double m_volume = 1.0;
    qlonglong m_positionUs = 0;
    bool m_canGoNext = false;
    bool m_canGoPrevious = false;
    bool m_canSeek = false;
    bool m_canPlay = false;
    bool m_registered = false;
};
