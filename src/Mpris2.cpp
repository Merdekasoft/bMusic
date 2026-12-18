#include "Mpris2.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>

Mpris2RootAdaptor::Mpris2RootAdaptor(Mpris2* owner) : QDBusAbstractAdaptor(owner), m_owner(owner) {
    setAutoRelaySignals(true);
}

QStringList Mpris2RootAdaptor::supportedUriSchemes() const {
    return {QStringLiteral("file"), QStringLiteral("http"), QStringLiteral("https")};
}

QStringList Mpris2RootAdaptor::supportedMimeTypes() const {
    return {QStringLiteral("audio/mpeg"),      QStringLiteral("audio/mp3"),
            QStringLiteral("audio/ogg"),       QStringLiteral("audio/x-vorbis+ogg"),
            QStringLiteral("audio/opus"),      QStringLiteral("audio/flac"),
            QStringLiteral("audio/x-flac"),    QStringLiteral("audio/wav"),
            QStringLiteral("audio/x-wav"),     QStringLiteral("audio/mp4"),
            QStringLiteral("audio/aac"),       QStringLiteral("audio/x-m4a"),
            QStringLiteral("audio/x-ms-wma"),  QStringLiteral("audio/webm")};
}

void Mpris2RootAdaptor::Raise() { emit m_owner->raiseRequested(); }
void Mpris2RootAdaptor::Quit() { emit m_owner->quitRequested(); }

// ============================================================ PlayerAdaptor

Mpris2PlayerAdaptor::Mpris2PlayerAdaptor(QObject* parent, Mpris2* owner)
    : QDBusAbstractAdaptor(parent), m_owner(owner) {}

QString Mpris2PlayerAdaptor::playbackStatus() const { return m_owner->playbackStatus(); }
QString Mpris2PlayerAdaptor::loopStatus() const { return m_owner->loopStatus(); }
bool Mpris2PlayerAdaptor::shuffle() const { return m_owner->shuffle(); }
QVariantMap Mpris2PlayerAdaptor::metadata() const { return m_owner->metadata(); }
double Mpris2PlayerAdaptor::volume() const { return m_owner->volume(); }
void Mpris2PlayerAdaptor::setVolume(double v) { emit m_owner->volumeRequested(v); }
qlonglong Mpris2PlayerAdaptor::position() const { return m_owner->positionUs(); }
bool Mpris2PlayerAdaptor::canGoNext() const { return m_owner->canGoNext(); }
bool Mpris2PlayerAdaptor::canGoPrevious() const { return m_owner->canGoPrevious(); }
bool Mpris2PlayerAdaptor::canPlay() const { return m_owner->canPlay(); }
bool Mpris2PlayerAdaptor::canPause() const { return m_owner->canPlay(); }
bool Mpris2PlayerAdaptor::canSeek() const { return m_owner->canSeek(); }

void Mpris2PlayerAdaptor::Next() { emit m_owner->nextRequested(); }
void Mpris2PlayerAdaptor::Previous() { emit m_owner->previousRequested(); }
void Mpris2PlayerAdaptor::Pause() { emit m_owner->pauseRequested(); }
void Mpris2PlayerAdaptor::PlayPause() { emit m_owner->playPauseRequested(); }
void Mpris2PlayerAdaptor::Stop() { emit m_owner->stopRequested(); }
void Mpris2PlayerAdaptor::Play() { emit m_owner->playRequested(); }

void Mpris2PlayerAdaptor::Seek(qlonglong offset) { emit m_owner->seekRequested(offset); }

void Mpris2PlayerAdaptor::SetPosition(const QDBusObjectPath& trackId, qlonglong position) {
    Q_UNUSED(trackId);
    emit m_owner->setPositionRequested(position);
}

void Mpris2PlayerAdaptor::OpenUri(const QString& uri) { emit m_owner->openUriRequested(uri); }

// ============================================================ Mpris2

Mpris2::Mpris2(QObject* parent) : QObject(parent) {}

bool Mpris2::registerService() {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) { qWarning() << "bus not connected"; return false; }

    new Mpris2RootAdaptor(this);

    // Player interface on the same root object path (MPRIS standard).
    m_playerAdaptor = new Mpris2PlayerAdaptor(this, this);

    // Root interface org.mpris.MediaPlayer2 on /org/mpris/MediaPlayer2.
    if (!bus.registerObject(QStringLiteral("/org/mpris/MediaPlayer2"), this,
                            QDBusConnection::ExportAdaptors)) {
        qWarning() << "registerObject failed:" << bus.lastError().message();
        return false;
    }

    if (!bus.registerService(QStringLiteral("org.mpris.MediaPlayer2.bmusic"))) {
        qWarning() << "registerService failed:" << bus.lastError().message();
        return false;
    }
    m_registered = true;
    return true;
}

void Mpris2::setPlaybackStatus(const QString& status) {
    if (m_status == status) return;
    m_status = status;
    if (m_playerAdaptor) emit m_playerAdaptor->playbackStatusChanged();
    // Emit D-Bus PropertiesChanged so clients (Plasma, etc.) get notified.
    QDBusConnection bus = QDBusConnection::sessionBus();
    QDBusMessage sig = QDBusMessage::createSignal(QStringLiteral("/org/mpris/MediaPlayer2"),
                                                  QStringLiteral("org.freedesktop.DBus.Properties"),
                                                  QStringLiteral("PropertiesChanged"));
    QVariantMap changed;
    changed.insert(QStringLiteral("PlaybackStatus"), status);
    sig.setArguments({QStringLiteral("org.mpris.MediaPlayer2.Player"), changed, QStringList()});
    bus.send(sig);
}

void Mpris2::setMetadata(const QVariantMap& metadata) {
    if (m_metadata == metadata) return;
    m_metadata = metadata;
    if (m_playerAdaptor) emit m_playerAdaptor->metadataChanged();
    // Emit D-Bus PropertiesChanged so clients (Plasma, etc.) get notified.
    QDBusConnection bus = QDBusConnection::sessionBus();
    QDBusMessage sig = QDBusMessage::createSignal(QStringLiteral("/org/mpris/MediaPlayer2"),
                                                  QStringLiteral("org.freedesktop.DBus.Properties"),
                                                  QStringLiteral("PropertiesChanged"));
    QVariantMap changed;
    changed.insert(QStringLiteral("Metadata"), metadata);
    sig.setArguments({QStringLiteral("org.mpris.MediaPlayer2.Player"), changed, QStringList()});
    bus.send(sig);
}

void Mpris2::setVolumeState(double v) {
    if (qFuzzyCompare(m_volume, v)) return;
    m_volume = v;
    // Volume tanpa NOTIFY: klien membaca ulang saat dibutuhkan.
}

void Mpris2::setPositionUs(qlonglong us) {
    if (m_positionUs == us) return;
    m_positionUs = us;
    if (m_playerAdaptor) emit m_playerAdaptor->positionChanged();
}

void Mpris2::setCanGoNext(bool can) {
    if (m_canGoNext == can) return;
    m_canGoNext = can;
    if (m_playerAdaptor) emit m_playerAdaptor->canGoNextChanged();
}

void Mpris2::setCanGoPrevious(bool can) {
    if (m_canGoPrevious == can) return;
    m_canGoPrevious = can;
    if (m_playerAdaptor) emit m_playerAdaptor->canGoPreviousChanged();
}

void Mpris2::setCanSeek(bool can) {
    if (m_canSeek == can) return;
    m_canSeek = can;
    if (m_playerAdaptor) emit m_playerAdaptor->canSeekChanged();
}

void Mpris2::setCanPlay(bool can) {
    if (m_canPlay == can) return;
    m_canPlay = can;
    if (m_playerAdaptor) emit m_playerAdaptor->playbackStatusChanged();
}

void Mpris2::setShuffleState(bool on) {
    if (m_shuffle == on) return;
    m_shuffle = on;
    // Shuffle tanpa NOTIFY (jarang berubah; dibaca ulang oleh klien).
}

void Mpris2::setLoopStatusState(const QString& status) {
    if (m_loopStatus == status) return;
    m_loopStatus = status;
}
