#include "LibraryStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QCryptographicHash>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace LibraryStore {

namespace {
constexpr int kFormatVersion = 2;

QString infoFilePath() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return QDir(dir).filePath(QStringLiteral("metadata.json"));
}

QJsonObject readInfo() {
    QFile f(infoFilePath());
    if (!f.open(QIODevice::ReadOnly)) return {};
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return {};
    return doc.object();
}

bool writeInfo(const QJsonObject& root) {
    const QString path = infoFilePath();
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    return f.commit();
}

void applyInfoFields(Track& t, const QJsonObject& o) {
    if (o.contains(QStringLiteral("title"))) t.title = o.value(QStringLiteral("title")).toString();
    if (o.contains(QStringLiteral("artist"))) t.artist = o.value(QStringLiteral("artist")).toString();
    if (o.contains(QStringLiteral("album"))) t.album = o.value(QStringLiteral("album")).toString();
    if (o.contains(QStringLiteral("genre"))) t.genre = o.value(QStringLiteral("genre")).toString();
    if (o.contains(QStringLiteral("year"))) t.year = o.value(QStringLiteral("year")).toInt();
    if (o.contains(QStringLiteral("trackNo"))) t.trackNo = o.value(QStringLiteral("trackNo")).toInt();
}

// id, statistik putar dan waktu tambah harus bertahan walaupun tag MP3 dibaca ulang.
void applyPersistentFields(Track& t, const QJsonObject& o) {
    t.id = o.value(QStringLiteral("id")).toString();
    if (t.id.isEmpty()) t.id = t.path;
    t.playCount = o.value(QStringLiteral("playCount")).toInt();
    t.lastPlayed = o.value(QStringLiteral("lastPlayed")).toInteger();
    const qint64 added = o.value(QStringLiteral("added")).toInteger();
    if (added > 0) t.addedSecs = added;
}
}  // namespace

QString filePath() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return QDir(dir).filePath(QStringLiteral("library.json"));
}

TrackList load() {
    TrackList result;
    QFile f(filePath());
    if (!f.open(QIODevice::ReadOnly)) return result;

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return result;
    const QJsonObject root = doc.object();
    const int version = root.value(QStringLiteral("version")).toInt();
    if (version < 1 || version > kFormatVersion) return result;

    const QJsonObject edits = readInfo();
    const QJsonArray arr = root.value(QStringLiteral("tracks")).toArray();
    QHash<QString, QJsonObject> previous;
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        const QString p = o.value(QStringLiteral("path")).toString();
        if (!p.isEmpty()) previous.insert(p, o);
    }

    result.reserve(arr.size());
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        const QString path = o.value(QStringLiteral("path")).toString();
        if (path.isEmpty()) continue;

        const QFileInfo fi(path);
        if (!fi.exists() || !fi.isFile()) continue;  // file sudah dihapus/dipindah

        const qint64 mtime = o.value(QStringLiteral("mtime")).toInteger();
        const qint64 size = o.value(QStringLiteral("size")).toInteger();

        Track t;
        if (fi.lastModified().toSecsSinceEpoch() != mtime || fi.size() != size) {
            t = Track::fromFile(path);  // file berubah -> baca ulang tag
        } else {
            t.path = path;
            t.title = o.value(QStringLiteral("title")).toString();
            t.artist = o.value(QStringLiteral("artist")).toString();
            t.album = o.value(QStringLiteral("album")).toString();
            t.genre = o.value(QStringLiteral("genre")).toString();
            t.year = o.value(QStringLiteral("year")).toInt();
            t.trackNo = o.value(QStringLiteral("trackNo")).toInt();
            t.durationMs = o.value(QStringLiteral("duration")).toInteger();
            t.sizeBytes = size;
            t.addedSecs = o.value(QStringLiteral("added")).toInteger();
            t.mtimeSecs = mtime;
        }
        applyPersistentFields(t, previous.value(path));
        if (t.id.isEmpty()) t.id = path;
        applyInfoFields(t, edits.value(path).toObject());
        result.append(t);
    }
    return result;
}

bool save(const TrackList& tracks) {
    const QString path = filePath();
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;

    QJsonArray arr;
    for (const Track& t : tracks) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), t.id.isEmpty() ? t.path : t.id);
        o.insert(QStringLiteral("path"), t.path);
        o.insert(QStringLiteral("title"), t.title);
        o.insert(QStringLiteral("artist"), t.artist);
        o.insert(QStringLiteral("album"), t.album);
        o.insert(QStringLiteral("genre"), t.genre);
        o.insert(QStringLiteral("year"), t.year);
        o.insert(QStringLiteral("trackNo"), t.trackNo);
        o.insert(QStringLiteral("duration"), t.durationMs);
        o.insert(QStringLiteral("size"), t.sizeBytes);
        o.insert(QStringLiteral("added"), t.addedSecs);
        o.insert(QStringLiteral("mtime"), t.mtimeSecs);
        o.insert(QStringLiteral("playCount"), t.playCount);
        o.insert(QStringLiteral("lastPlayed"), t.lastPlayed);
        arr.append(o);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), kFormatVersion);
    root.insert(QStringLiteral("tracks"), arr);

    QSaveFile f(path);  // tulis atomik: tidak merusak file lama bila gagal di tengah jalan
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    return f.commit();
}

bool saveInfo(const QString& trackPath, const Track& info) {
    if (trackPath.isEmpty()) return false;
    QJsonObject root = readInfo();
    QJsonObject o;
    o.insert(QStringLiteral("title"), info.title);
    o.insert(QStringLiteral("artist"), info.artist);
    o.insert(QStringLiteral("album"), info.album);
    o.insert(QStringLiteral("genre"), info.genre);
    o.insert(QStringLiteral("year"), info.year);
    o.insert(QStringLiteral("trackNo"), info.trackNo);
    root.insert(trackPath, o);
    return writeInfo(root);
}

bool clearInfo(const QString& trackPath) {
    if (trackPath.isEmpty()) return false;
    QJsonObject root = readInfo();
    if (!root.contains(trackPath)) return true;
    root.remove(trackPath);
    return writeInfo(root);
}

void applyInfo(const QString& trackPath, Track& track) {
    if (trackPath.isEmpty()) return;
    applyInfoFields(track, readInfo().value(trackPath).toObject());
}

void applyInfo(TrackList& tracks) {
    const QJsonObject root = readInfo();
    for (Track& t : tracks) applyInfoFields(t, root.value(t.path).toObject());
}

QString coverPath(const QString& trackPath) {
    const QString dir = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("covers"));
    const QByteArray key = QCryptographicHash::hash(trackPath.toUtf8(), QCryptographicHash::Sha1).toHex();
    return QDir(dir).filePath(QString::fromLatin1(key) + QStringLiteral(".png"));
}

bool hasCover(const QString& trackPath) {
    return trackPath.isEmpty() ? false : QFile::exists(coverPath(trackPath));
}

QImage loadCover(const QString& trackPath) {
    if (trackPath.isEmpty()) return {};
    QImage img(coverPath(trackPath));
    return img.isNull() ? QImage() : img;
}

bool saveCover(const QString& trackPath, const QImage& image) {
    if (trackPath.isEmpty() || image.isNull()) return false;
    const QString path = coverPath(trackPath);
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    if (!image.save(&f, "PNG")) {
        f.cancelWriting();
        return false;
    }
    return f.commit();
}

bool clearCover(const QString& trackPath) {
    if (trackPath.isEmpty()) return false;
    const QString path = coverPath(trackPath);
    return !QFile::exists(path) || QFile::remove(path);
}

}  // namespace LibraryStore
