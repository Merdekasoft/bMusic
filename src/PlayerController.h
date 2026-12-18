#pragma once

#include <QAudioBuffer>
#include <QAudioOutput>
#include <QHash>
#include <QMediaPlayer>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVector>

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
#include <QAudioBufferOutput>
#endif

#include "Track.h"

// Mengatur antrean, acak, ulangi, dan pemutaran lewat QMediaPlayer.
class PlayerController : public QObject {
    Q_OBJECT
public:
    enum class Repeat { Off = 0, All = 1, One = 2 };

    explicit PlayerController(QObject* parent = nullptr);

    bool isPlaying() const { return m_player.playbackState() == QMediaPlayer::PlayingState; }
    // Berbeda dari "tidak playing": Audacious membedakan pause vs stop
    // (playback_stop membersihkan time/posbar/vis; pause tidak).
    bool isPaused() const {
        return m_player.playbackState() == QMediaPlayer::PausedState ||
               (m_live && m_livePaused && !m_liveUrl.isEmpty());
    }
    QMediaPlayer::PlaybackState playbackState() const { return m_player.playbackState(); }
    // Info audio terakhir untuk tampilan Winamp (kbps/kHz/mono-stereo Audacious):
    // diisi dari metadata media dan format buffer audio; 0 = tidak diketahui.
    int audioBitrateKbps() const { return m_audioBitrateKbps; }
    int audioSampleRate() const { return m_audioSampleRate; }
    int audioChannels() const { return m_audioChannels; }
    qint64 positionMs() const { return m_player.position(); }
    bool hasQueue() const { return !m_order.isEmpty(); }
    // Level visualisasi spektrum untuk jendela Winamp (19 bar, 0..1).
    static constexpr int kSpectrumBars = 19;
    const QVector<float>& spectrum() const { return m_spectrum; }
    QString currentPath() const { return (m_index >= 0 && m_index < m_order.size()) ? m_order.at(m_index) : QString(); }
    bool isLiveStream() const { return m_live; }
    QString liveUrl() const { return m_liveUrl; }
    // Antrean remote (mis. YouTube Music): URL http yang bisa di-seek, bukan file lokal.
    bool isRemote() const { return m_remote; }
    const Track* trackForPath(const QString& path) const {
        auto it = m_remoteMeta.constFind(path);
        return it != m_remoteMeta.constEnd() ? &it.value() : nullptr;
    }
    const QStringList& order() const { return m_order; }  // antrean putar saat ini (sama untuk semua jendela)
    int currentIndex() const { return m_index; }
    bool shuffle() const { return m_shuffle; }
    Repeat repeat() const { return m_repeat; }
    int volumePercent() const { return m_volumePercent; }
    bool isMuted() const { return m_audio.isMuted(); }
    // Mode buffer jaringan lambat: buffer audio lebih besar + kesabaran koneksi lebih panjang.
    void setSlowBufferMode(bool on);
    bool slowBufferMode() const { return m_slowBuffer; }

public slots:
    // Memutar antrean `order` mulai dari indeks `startIndex`.
    void playQueue(const QStringList& order, int startIndex);
    void playUrl(const QUrl& url, const QString& displayPath = QString());
    // Memutar antrean remote (URL http) dengan metadata; mendukung seek & durasi.
    void playRemoteQueue(const QVector<Track>& tracks, int startIndex);
    // Mengubah isi antrean dari jendela playlist (tambah, hapus, urut, kosongkan).
    void appendToQueue(const QStringList& paths);
    void removeFromQueue(int index);
    void setQueueOrder(const QStringList& paths);
    void clearQueue();
    // Sisipkan berkas baru ke antrean pada indeks tampilan `index`
    // (-1 = akhir). Dipakai drop ke Playlist Editor Winamp.
    void insertIntoQueue(const QStringList& paths, int index);
    void play();    // seperti tombol Play Winamp: tidak toggle
    void pause();   // seperti tombol Pause Winamp: tidak toggle
    void togglePlayPause();
    void stop();  // stop penuh (dipakai sleep timer radio)
    void next();
    void previous();
    void seek(qint64 ms);
    void setVolume(int percent);  // 0..100 (skala persepsi)
    void setMuted(bool muted);
    void setShuffle(bool on);
    void setRepeat(Repeat mode);

signals:
    void currentChanged(const QString& path);
    void playingChanged(bool playing);
    void positionChanged(qint64 ms);
    void durationChanged(qint64 ms);
    void loadFailed(const QString& path, const QString& message);
    void finished();  // antrean habis / berhenti
    void queueChanged();  // isi antrean berubah (dipakai jendela playlist)
    void streamMetadataChanged(const QString& title);  // ICY / QMediaMetaData::Title
    void streamBuffering(bool buffering);
    void streamReconnectStatus(int attempt, int max);  // 0 = stabil / tidak menyambung ulang
    void streamQualityChanged(const QString& codec, int bitrate);  // AudioCodec / AudioBitRate (kbps)
    // Info audio semua media (kbps, sample rate Hz, kanal) untuk LCD Winamp;
    // dipancarkan bila berubah, 0 = tidak diketahui/kosong.
    void audioInfoChanged(int bitrateKbps, int sampleRate, int channels);

private:
    void loadIndex(int index);
    void advance(bool userInitiated);
    void rebuildOrder(const QString& firstPath);
    void stopAtEnd();
    void handleLiveFailure(const QString& reason);  // auto-reconnect radio (maks 3x)
    void emitStreamQualityIfChanged();             // pancarkan codec/bitrate bila berubah
    void updateAudioInfo();                        // baca metadata audio -> audioInfoChanged
    void setAudioInfo(int kbps, int sampleRate, int channels);
    void resetAudioInfo();
    int reconnectDelayMs(int attempt) const;        // jeda reconnect (digandakan mode lambat)
    void onAudioBuffer(const QAudioBuffer& buffer); // hitung spektrum dari buffer audio
    void decaySpectrum();                           // turunkan bar saat audio berhenti

    QAudioOutput m_audio;
    QMediaPlayer m_player;
    QStringList m_base;   // urutan asli (urutan tampilan saat diputar)
    QStringList m_order;  // urutan putar sebenarnya (teracak bila shuffle)
    int m_index = -1;
    bool m_shuffle = false;
    Repeat m_repeat = Repeat::Off;
    int m_errorStreak = 0;
    int m_volumePercent = 80;
    bool m_live = false;
    bool m_livePaused = false;
    QString m_liveUrl;
    QUrl m_liveSource;      // URL sumber aktual (hasil resolver playlist bila ada)
    bool m_remote = false;               // antrean remote (YouTube Music)
    QHash<QString, Track> m_remoteMeta;  // metadata per URL (judul/artis/album/durasi)
    int m_reconnectAttempt = 0;
    bool m_slowBuffer = false;  // "Koneksi Lambat (Buffer Besar)" — lihat setSlowBufferMode()
    QString m_streamCodec;      // cache kualitas terakhir (hindari pancarkan perubahan kosmetik)
    int m_streamBitrate = 0;
    int m_audioBitrateKbps = 0; // cache info audio untuk LCD Winamp
    int m_audioSampleRate = 0;
    int m_audioChannels = 0;
    QTimer m_reconnectTimer;  // jeda bertahap: 2s, 4s, 6s
    QTimer m_stableTimer;     // reset percobaan setelah 10 detik stabil

    // Spektrum untuk visualisasi Winamp: diambil dari buffer audio QMediaPlayer.
    QVector<float> m_spectrum;
    QTimer m_spectrumDecay;
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    QAudioBufferOutput m_spectrumTap;
#endif
};
