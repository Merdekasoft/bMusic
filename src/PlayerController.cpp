#include "PlayerController.h"

#include <QAudio>
#include <QDebug>
#include <QMediaMetaData>
#include <QRandomGenerator>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace {
constexpr int kMaxReconnect = 3;
constexpr int kReconnectDelaysMs[kMaxReconnect] = {2000, 4000, 6000};
constexpr int kStableAfterMs = 10000;
constexpr int kSpectrumFrames = 1024;  // sampel per hitungan

// Besar amplitudo pada satu frekuensi (algoritma Goertzel).
float goertzelMagnitude(const float* x, int n, float freq, float sampleRate) {
    const float w = 2.0f * float(M_PI) * freq / sampleRate;
    const float coeff = 2.0f * std::cos(w);
    float s1 = 0.0f;
    float s2 = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float s0 = x[i] + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    const float power = s1 * s1 + s2 * s2 - coeff * s1 * s2;
    return std::sqrt(std::max(0.0f, power)) * 2.0f / float(n);
}
}  // namespace

PlayerController::PlayerController(QObject* parent) : QObject(parent) {
    m_player.setAudioOutput(&m_audio);
    setVolume(m_volumePercent);

    m_spectrum.fill(0.0f, kSpectrumBars);
    m_spectrumDecay.setInterval(80);
    connect(&m_spectrumDecay, &QTimer::timeout, this, &PlayerController::decaySpectrum);
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    // Tap buffer audio: sumber data visualisasi spektrum di jendela Winamp.
    connect(&m_spectrumTap, &QAudioBufferOutput::audioBufferReceived, this,
            [this](const QAudioBuffer& buffer) { onAudioBuffer(buffer); });
    m_player.setAudioBufferOutput(&m_spectrumTap);
#endif

    m_reconnectTimer.setSingleShot(true);
    connect(&m_reconnectTimer, &QTimer::timeout, this, [this]() {
        if (!m_live) return;
        m_player.stop();
        // Kosongkan dulu: setSource() dengan URL identik diabaikan Qt bila media sebelumnya
        // berstatus InvalidMedia, sehingga reload tidak pernah mencoba koneksi baru.
        m_player.setSource(QUrl());
        m_player.setSource(m_liveSource);
        m_player.play();
        emit streamBuffering(true);
    });
    m_stableTimer.setSingleShot(true);
    m_stableTimer.setInterval(kStableAfterMs);
    connect(&m_stableTimer, &QTimer::timeout, this, [this]() {
        if (m_live && isPlaying() && m_reconnectAttempt > 0) {
            m_reconnectAttempt = 0;  // stream stabil 10 detik: hitungan percobaan di-reset
            emit streamReconnectStatus(0, kMaxReconnect);
        }
    });

    connect(&m_player, &QMediaPlayer::positionChanged, this, &PlayerController::positionChanged);
    connect(&m_player, &QMediaPlayer::durationChanged, this, &PlayerController::durationChanged);
    connect(&m_player, &QMediaPlayer::playbackStateChanged, this, [this](QMediaPlayer::PlaybackState s) {
        emit playingChanged(s == QMediaPlayer::PlayingState);
        if (m_live && s == QMediaPlayer::PlayingState) m_stableTimer.start();
        else m_stableTimer.stop();
    });
    connect(&m_player, &QMediaPlayer::metaDataChanged, this, [this]() {
        updateAudioInfo();  // kbps/kHz/kanal untuk semua media (LCD Winamp)
        if (!m_live) return;  // judul streams (ICY) hanya dipakai mode radio
        emit streamMetadataChanged(m_player.metaData().stringValue(QMediaMetaData::Title).trimmed());
        emitStreamQualityIfChanged();  // codec/bitrate di sebelah indikator LIVE
    });
    connect(&m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus s) {
        if (m_live) {
            const bool buffering = (s == QMediaPlayer::LoadingMedia || s == QMediaPlayer::BufferingMedia ||
                                    s == QMediaPlayer::StalledMedia);
            if (buffering) emit streamBuffering(true);
            else if (s == QMediaPlayer::LoadedMedia || s == QMediaPlayer::BufferedMedia) {
                emit streamBuffering(false);
                emitStreamQualityIfChanged();  // codec/bitrate sering terisi setelah stream termuat
            }
            if (s == QMediaPlayer::EndOfMedia && !m_livePaused && !m_reconnectTimer.isActive())
                handleLiveFailure(QStringLiteral("stream ended"));  // putus tak terduga saat seharusnya memutar
            return;
        }
        if (s == QMediaPlayer::LoadedMedia || s == QMediaPlayer::BufferedMedia) {
            m_errorStreak = 0;
        } else if (s == QMediaPlayer::EndOfMedia) {
            if (m_repeat == Repeat::One) {
                m_player.setPosition(0);
                m_player.play();
            } else {
                advance(false);
            }
        }
    });
    connect(&m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString& message) {
        qWarning() << "[Player] QMediaPlayer error:" << message << "| source:" << m_player.source().toString();
        if (m_live) {
            handleLiveFailure(message);  // radio: auto-reconnect dulu, offline hanya setelah 3x gagal
            return;
        }
        emit loadFailed(currentPath(), message);
        if (++m_errorStreak >= m_order.size()) {  // semua lagu di antrean gagal: berhenti
            m_errorStreak = 0;
            m_player.stop();
            emit finished();
            return;
        }
        QTimer::singleShot(0, this, [this]() { advance(false); });
    });
}

void PlayerController::playQueue(const QStringList& order, int startIndex) {
    if (order.isEmpty() || startIndex < 0 || startIndex >= order.size()) return;
    m_live = false;
    m_livePaused = false;
    m_liveUrl.clear();
    m_remote = false;
    m_remoteMeta.clear();
    m_reconnectTimer.stop();
    m_stableTimer.stop();
    m_reconnectAttempt = 0;
    emit streamBuffering(false);
    emit streamMetadataChanged(QString());
    emit streamReconnectStatus(0, kMaxReconnect);
    m_base = order;
    m_errorStreak = 0;
    if (!m_streamCodec.isEmpty() || m_streamBitrate > 0) {
        m_streamCodec.clear();
        m_streamBitrate = 0;
        emit streamQualityChanged(QString(), 0);  // bukan radio: info kualitas tidak relevan
    }
    rebuildOrder(order.at(startIndex));
    loadIndex(m_index);
    emit queueChanged();
}

void PlayerController::playUrl(const QUrl& url, const QString& displayPath) {
    if (!url.isValid()) return;
    m_live = true;
    m_livePaused = false;
    m_remote = false;
    m_remoteMeta.clear();
    m_liveUrl = displayPath.isEmpty() ? url.toString() : displayPath;
    m_liveSource = url;
    m_reconnectTimer.stop();
    m_stableTimer.stop();
    m_reconnectAttempt = 0;
    m_base.clear();
    m_order.clear();
    m_index = -1;
    m_errorStreak = 0;
    emit streamMetadataChanged(QString());
    emit streamBuffering(true);
    emit streamReconnectStatus(0, kMaxReconnect);
    m_streamCodec.clear();      // stream baru: kualitas dibaca ulang dari metadata
    m_streamBitrate = 0;
    resetAudioInfo();
    m_player.stop();
    m_player.setSource(url);
    m_player.play();
    emit currentChanged(m_liveUrl);
}

// Antrean remote (YouTube Music): URL http yang seek-able + metadata. Berbeda dari
// mode live (radio) karena durasi diketahui dan seek/next/previous berfungsi normal.
void PlayerController::playRemoteQueue(const QVector<Track>& tracks, int startIndex) {
    if (tracks.isEmpty() || startIndex < 0 || startIndex >= tracks.size()) return;
    m_live = false;
    m_livePaused = false;
    m_liveUrl.clear();
    m_remote = true;
    m_reconnectTimer.stop();
    m_stableTimer.stop();
    m_reconnectAttempt = 0;
    emit streamBuffering(false);
    emit streamMetadataChanged(QString());
    emit streamReconnectStatus(0, kMaxReconnect);
    m_base.clear();
    m_remoteMeta.clear();
    for (const Track& t : tracks) {
        m_base.append(t.path);
        m_remoteMeta.insert(t.path, t);
    }
    m_errorStreak = 0;
    if (!m_streamCodec.isEmpty() || m_streamBitrate > 0) {
        m_streamCodec.clear();
        m_streamBitrate = 0;
        emit streamQualityChanged(QString(), 0);
    }
    rebuildOrder(m_base.at(startIndex));
    loadIndex(m_index);
    emit queueChanged();
}

// ---- Ubah isi antrean dari Playlist Editor Winamp ----
void PlayerController::appendToQueue(const QStringList& paths) {
    QStringList add;
    for (const QString& p : paths) {
        if (!p.isEmpty() && !m_base.contains(p)) add.append(p);
    }
    if (add.isEmpty()) return;
    const bool idle = m_order.isEmpty();
    m_base.append(add);
    if (idle) {
        // Belum ada yang diputar: cukup isi antrean, tidak langsung berbunyi.
        m_order = m_base;
    } else if (m_shuffle) {
        m_order.append(add);
    } else {
        m_order = m_base;
    }
    emit queueChanged();
}

void PlayerController::removeFromQueue(int index) {
    if (index < 0 || index >= m_order.size()) return;
    const QString path = m_order.at(index);
    const bool wasCurrent = (index == m_index);
    m_order.removeAt(index);
    m_base.removeAll(path);
    if (wasCurrent) {
        if (m_order.isEmpty()) {
            m_index = -1;
            m_player.stop();
            emit currentChanged(QString());
        } else {
            loadIndex(qMin(index, int(m_order.size()) - 1));
        }
    } else if (index < m_index) {
        --m_index;
    }
    emit queueChanged();
}

void PlayerController::setQueueOrder(const QStringList& paths) {
    if (paths.isEmpty()) return;
    const QString current = currentPath();
    m_base = paths;
    m_order = paths;
    m_index = qMax(0, int(m_order.indexOf(current)));
    if (m_index == 0 && current.isEmpty()) m_index = -1;
    emit queueChanged();
}

void PlayerController::clearQueue() {
    m_player.stop();
    m_base.clear();
    m_order.clear();
    m_index = -1;
    emit currentChanged(QString());
    emit queueChanged();
}

// Sisipkan pada indeks tampilan antrean (order putar yang dilihat playlist).
// Saat shuffle aktif, berkas baru masuk order pada posisi itu dan di akhir
// daftar dasar; indeks lagu berjalan digeser bila sisipan di depannya.
void PlayerController::insertIntoQueue(const QStringList& paths, int index) {
    QStringList add;
    for (const QString& p : paths) {
        if (!p.isEmpty() && !m_base.contains(p) && !add.contains(p)) add.append(p);
    }
    if (add.isEmpty()) return;
    if (m_order.isEmpty()) {
        m_base = add;
        m_order = add;
        m_index = -1;
        emit queueChanged();
        return;
    }
    const int at = index < 0 ? m_order.size() : qBound(0, index, m_order.size());
    for (int i = 0; i < add.size(); ++i) m_order.insert(at + i, add.at(i));
    if (m_shuffle) m_base.append(add);
    else for (int i = 0; i < add.size(); ++i) m_base.insert(at + i, add.at(i));
    if (m_index >= at) m_index += add.size();
    emit queueChanged();
}

// Auto-reconnect radio: maks 3 percobaan (2s, 4s, 6s); setelah itu dianggap offline.
void PlayerController::handleLiveFailure(const QString& reason) {
    if (!m_live) return;
    if (m_reconnectAttempt >= kMaxReconnect) {
        m_reconnectTimer.stop();
        m_stableTimer.stop();
        m_player.stop();
        emit loadFailed(m_liveUrl, reason);  // MainWindow menampilkan "Stream offline / gagal terhubung"
        return;
    }
    ++m_reconnectAttempt;
    m_reconnectTimer.start(reconnectDelayMs(m_reconnectAttempt));
    emit streamReconnectStatus(m_reconnectAttempt, kMaxReconnect);
    emit streamBuffering(true);
}

// Info audio untuk LCD Winamp (Audacious mainwin_set_song_info): bitrate dari
// metadata bila ada; sample rate/kanal dilengkapi dari buffer audio.
void PlayerController::setAudioInfo(int kbps, int sampleRate, int channels) {
    if (kbps == m_audioBitrateKbps && sampleRate == m_audioSampleRate && channels == m_audioChannels)
        return;
    m_audioBitrateKbps = kbps;
    m_audioSampleRate = sampleRate;
    m_audioChannels = channels;
    emit audioInfoChanged(kbps, sampleRate, channels);
}

void PlayerController::resetAudioInfo() { setAudioInfo(0, 0, 0); }

void PlayerController::updateAudioInfo() {
    const QMediaMetaData md = m_player.metaData();
    const QVariant br = md.value(QMediaMetaData::AudioBitRate);
    const int kbps = br.isValid() && br.toDouble() > 0 ? qRound(br.toDouble() / 1000.0) : 0;
    // Qt6 QMediaMetaData tidak punya kunci sample rate/kanal: keduanya diisi
    // dari format buffer audio pada onAudioBuffer(), di sini dipertahankan.
    setAudioInfo(kbps > 0 ? kbps : m_audioBitrateKbps, m_audioSampleRate, m_audioChannels);
}

// Codec/bitrate dari metadata backend (QMediaMetaData::AudioCodec / AudioBitRate).
// Dipanggil saat stream termuat dan ketika metadata berubah; hanya memancarkan bila berubah.
void PlayerController::emitStreamQualityIfChanged() {
    if (!m_live) return;
    const QMediaMetaData md = m_player.metaData();
    QString codec = md.stringValue(QMediaMetaData::AudioCodec).trimmed();
    // FFmpeg kadang mengisi "mp4a.40.2" — ramah tampilkan nama umumnya.
    if (codec.contains(QLatin1String("mp4a"), Qt::CaseInsensitive) ||
        codec.contains(QLatin1String("aac"), Qt::CaseInsensitive))
        codec = QStringLiteral("AAC");
    else if (codec.contains(QLatin1String("mp3"), Qt::CaseInsensitive) ||
             codec.contains(QLatin1String("mpeg"), Qt::CaseInsensitive))
        codec = QStringLiteral("MP3");
    else if (codec.contains(QLatin1String("opus"), Qt::CaseInsensitive))
        codec = QStringLiteral("Opus");
    else if (codec.contains(QLatin1String("vorbis"), Qt::CaseInsensitive))
        codec = QStringLiteral("Vorbis");
    const QVariant br = md.value(QMediaMetaData::AudioBitRate);
    const int kbps = br.isValid() && br.toDouble() > 0 ? qRound(br.toDouble() / 1000.0) : 0;
    if (codec == m_streamCodec && kbps == m_streamBitrate) return;
    m_streamCodec = codec;
    m_streamBitrate = kbps;
    emit streamQualityChanged(codec, kbps);
}

// Mode buffer "Koneksi Lambat": buat aliran lebih stabil di jaringan lambat dengan
// (a) kesabaran koneksi lebih panjang — jeda auto-reconnect digandakan (2/4/6s -> 4/8/12s)
//     dan watchdog koneksi radio lebih sabar (lihat MainWindow), serta
// (b) timeout unduhan playlist resolver lebih panjang.
// Catatan: Qt6 QAudioOutput/QMediaPlayer tidak mengekspos ukuran buffer audio jaringan,
// jadi yang dikonfigurasi adalah lapisan jaringan yang kami kendalikan langsung.
void PlayerController::setSlowBufferMode(bool on) {
    if (m_slowBuffer == on) return;
    m_slowBuffer = on;
    // Jeda reconnect berjalan ulang dengan kesabaran baru pada percobaan berikutnya.
    if (m_reconnectTimer.isActive())
        m_reconnectTimer.start(reconnectDelayMs(m_reconnectAttempt));
}

int PlayerController::reconnectDelayMs(int attempt) const {
    if (attempt < 1 || attempt > kMaxReconnect) return kReconnectDelaysMs[0];
    const int base = kReconnectDelaysMs[attempt - 1];
    return m_slowBuffer ? base * 2 : base;  // mode lambat: beri waktu stream pulih lebih lama
}

void PlayerController::rebuildOrder(const QString& firstPath) {
    if (!m_shuffle) {
        m_order = m_base;
        m_index = qMax(0, int(m_order.indexOf(firstPath)));
        return;
    }
    QStringList rest = m_base;
    rest.removeOne(firstPath);
    QRandomGenerator rng = QRandomGenerator::securelySeeded();
    std::shuffle(rest.begin(), rest.end(), rng);
    m_order = QStringList{firstPath} + rest;
    m_index = 0;
}

void PlayerController::loadIndex(int index) {
    if (index < 0 || index >= m_order.size()) return;
    m_index = index;
    const QString path = m_order.at(index);
    resetAudioInfo();  // lagu baru: kbps/kHz/kanal dibaca ulang dari metadata
    m_player.stop();
    m_player.setSource(m_remote ? QUrl(path) : QUrl::fromLocalFile(path));
    m_player.play();
    emit currentChanged(path);
}

void PlayerController::play() {
    if (m_order.isEmpty() && !m_live) return;
    if (isPlaying()) return;
    if (m_live && m_livePaused) {
        // Live edge: muat ulang URL agar tersambung ke siaran waktu nyata
        // (sama seperti resume pada togglePlayPause).
        m_livePaused = false;
        const QUrl src = m_liveSource.isValid() ? m_liveSource : m_player.source();
        m_reconnectTimer.stop();
        m_player.stop();
        m_player.setSource(QUrl());
        m_player.setSource(src);
        m_player.play();
        emit streamBuffering(true);
        return;
    }
    m_player.play();
}

void PlayerController::pause() {
    if (!isPlaying()) return;
    if (m_live) {
        // Live edge: hentikan aliran (stop) agar buffer lama tidak menumpuk.
        m_player.stop();
        m_livePaused = true;
        return;
    }
    m_player.pause();
}

void PlayerController::togglePlayPause() {
    if (isPlaying()) pause();
    else play();
}

void PlayerController::stop() {
    m_reconnectTimer.stop();
    m_stableTimer.stop();
    m_reconnectAttempt = 0;
    if (m_live) m_livePaused = true;
    m_player.stop();
    resetAudioInfo();  // Audacious playback_stop: sampling parameter dibersihkan
}

void PlayerController::stopAtEnd() {
    m_player.stop();
    emit finished();
}

void PlayerController::advance(bool userInitiated) {
    if (m_order.isEmpty()) return;
    int n = m_index + 1;
    if (n >= m_order.size()) {
        const bool wrap = (m_repeat == Repeat::All) || (userInitiated && m_repeat == Repeat::One);
        if (!wrap) {
            stopAtEnd();
            return;
        }
        if (m_shuffle && m_order.size() > 1) {  // putaran baru: acak ulang, hindari lagu yang sama berurutan
            const QString last = currentPath();
            QStringList l = m_base;
            QRandomGenerator rng = QRandomGenerator::securelySeeded();
            std::shuffle(l.begin(), l.end(), rng);
            if (l.first() == last) std::swap(l[0], l[1]);
            m_order = l;
        }
        n = 0;
    }
    loadIndex(n);
}

void PlayerController::next() {
    if (m_live) return;  // live stream tidak punya antrean
    advance(true);
}

void PlayerController::previous() {
    if (m_live || m_order.isEmpty()) return;
    if (m_player.position() > 3000) {
        m_player.setPosition(0);
        return;
    }
    if (m_index > 0) loadIndex(m_index - 1);
    else if (m_repeat == Repeat::All && m_order.size() > 1) loadIndex(int(m_order.size()) - 1);
    else m_player.setPosition(0);
}

void PlayerController::seek(qint64 ms) {
    if (m_live) return;  // live stream: tidak bisa seek
    if (m_order.isEmpty()) return;
    m_player.setPosition(qMax<qint64>(0, ms));
}

void PlayerController::setVolume(int percent) {
    m_volumePercent = qBound(0, percent, 100);
    // Slider bersifat logaritmik terhadap persepsi telinga -> ubah ke gain linear.
    m_audio.setVolume(QAudio::convertVolume(float(m_volumePercent) / 100.0f, QAudio::LogarithmicVolumeScale,
                                            QAudio::LinearVolumeScale));
}

void PlayerController::setMuted(bool muted) {
    m_audio.setMuted(muted);
}

void PlayerController::setShuffle(bool on) {
    if (on == m_shuffle) return;
    m_shuffle = on;
    if (m_order.isEmpty()) return;
    rebuildOrder(currentPath());  // lagu yang sedang diputar tetap jadi acuan
}

void PlayerController::setRepeat(Repeat mode) {
    m_repeat = mode;
}

// Spektrum untuk visualisasi Winamp: Goertzel pada 19 frekuensi log 60 Hz..16 kHz.
void PlayerController::onAudioBuffer(const QAudioBuffer& buffer) {
    if (!buffer.isValid() || m_spectrum.isEmpty()) return;
    const QAudioFormat fmt = buffer.format();
    const int channels = std::max(1, fmt.channelCount());
    const int sr = fmt.sampleRate();
    if (sr > 0) setAudioInfo(m_audioBitrateKbps, sr, channels);
    const int n = std::min(int(buffer.frameCount()), kSpectrumFrames);
    if (n < 64 || sr <= 0) return;

    // Campur ke mono lebih dulu.
    static QVector<float> mono;
    mono.resize(n);
    for (int i = 0; i < n; ++i) {
        float v = 0.0f;
        const int base = i * channels;
        for (int c = 0; c < channels; ++c) {
            const int idx = base + c;
            switch (fmt.sampleFormat()) {
                case QAudioFormat::UInt8:
                    v += (int(buffer.constData<quint8>()[idx]) - 128) / 128.0f;
                    break;
                case QAudioFormat::Int16:
                    v += buffer.constData<qint16>()[idx] / 32768.0f;
                    break;
                case QAudioFormat::Int32:
                    v += float(buffer.constData<qint32>()[idx] / 2147483648.0);
                    break;
                case QAudioFormat::Float:
                    v += buffer.constData<float>()[idx];
                    break;
                default:
                    break;
            }
        }
        mono[i] = v / float(channels);
    }

    const float lo = 60.0f;
    const float hi = 16000.0f;
    for (int b = 0; b < kSpectrumBars; ++b) {
        const float t = kSpectrumBars > 1 ? float(b) / float(kSpectrumBars - 1) : 0.0f;
        const float freq = lo * std::pow(hi / lo, t);
        if (freq > float(sr) * 0.45f) {
            m_spectrum[b] = std::max(0.0f, m_spectrum[b] * 0.8f);
            continue;
        }
        const float mag = goertzelMagnitude(mono.constData(), n, freq, float(sr));
        const float level = std::min(1.0f, std::sqrt(std::min(1.0f, mag * 4.0f)));
        // Langsung dari buffer: falloff/peak ditangani visualisasi Winamp
        // seperti SkinnedVis Audacious (render subtractive), bukan di sini.
        m_spectrum[b] = level;
    }
    if (!m_spectrumDecay.isActive()) m_spectrumDecay.start();
}

void PlayerController::decaySpectrum() {
    const float factor = isPlaying() ? 0.95f : 0.72f;
    bool any = false;
    for (float& v : m_spectrum) {
        v *= factor;
        if (v > 0.01f) any = true;
    }
    if (!any) {
        for (float& v : m_spectrum) v = 0.0f;
        if (!isPlaying()) m_spectrumDecay.stop();
    }
}
