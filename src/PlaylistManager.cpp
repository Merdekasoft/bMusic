#include "PlaylistManager.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

PlaylistManager::PlaylistManager(QObject* parent) : QObject(parent) {
    load();
}

QString PlaylistManager::storagePath() const {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/playlists.json");
}

const UserPlaylist* PlaylistManager::findById(const QString& id) const {
    const int i = indexOfId(id);
    return i < 0 ? nullptr : &m_playlists.at(i);
}

int PlaylistManager::indexOfId(const QString& id) const {
    if (id.isEmpty()) return -1;
    for (int i = 0; i < m_playlists.size(); ++i) {
        if (m_playlists.at(i).id == id) return i;
    }
    return -1;
}

QString PlaylistManager::idAt(int index) const {
    return (index >= 0 && index < m_playlists.size()) ? m_playlists.at(index).id : QString();
}

QString PlaylistManager::nameAt(int index) const {
    return (index >= 0 && index < m_playlists.size()) ? m_playlists.at(index).name : QString();
}

void PlaylistManager::load() {
    m_playlists.clear();
    QFile f(storagePath());
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    f.close();
    if (!doc.isArray()) return;

    bool needsMigration = false;
    const QJsonArray arr = doc.array();
    for (const QJsonValue& v : arr) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        UserPlaylist pl;
        pl.id = o.value(QStringLiteral("id")).toString();
        if (pl.id.isEmpty()) {
            pl.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            needsMigration = true;
        }
        pl.name = o.value(QStringLiteral("name")).toString();
        const QJsonArray tp = o.value(QStringLiteral("trackIds")).toArray();
        if (tp.isEmpty()) {
            // Format lama: daftar path lagu disimpan dengan kunci "tracks".
            const QJsonArray old = o.value(QStringLiteral("tracks")).toArray();
            for (const QJsonValue& t : old) pl.trackIds.append(t.toString());
        } else {
            for (const QJsonValue& t : tp) pl.trackIds.append(t.toString());
        }
        if (!pl.name.isEmpty()) m_playlists.append(pl);
    }
    if (needsMigration) save();
}

void PlaylistManager::save() const {
    QJsonArray arr;
    for (const UserPlaylist& pl : m_playlists) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), pl.id);
        o.insert(QStringLiteral("name"), pl.name);
        QJsonArray tp;
        for (const QString& id : pl.trackIds) tp.append(id);
        o.insert(QStringLiteral("trackIds"), tp);
        o.insert(QStringLiteral("tracks"), tp);  // kompatibel dengan versi lama
        arr.append(o);
    }
    const QString path = storagePath();
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
        f.commit();
    }
}

int PlaylistManager::addPlaylist(const QString& name) {
    UserPlaylist pl;
    pl.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    pl.name = name.isEmpty() ? tr("untitled playlist") : name;
    m_playlists.append(pl);
    save();
    emit playlistsChanged();
    return m_playlists.size() - 1;
}

void PlaylistManager::removePlaylist(int index) {
    if (index < 0 || index >= m_playlists.size()) return;
    m_playlists.removeAt(index);
    save();
    emit playlistsChanged();
}

void PlaylistManager::renamePlaylist(int index, const QString& newName) {
    if (index < 0 || index >= m_playlists.size()) return;
    const QString trimmed = newName.trimmed();
    if (trimmed.isEmpty() || trimmed == m_playlists.at(index).name) return;
    m_playlists[index].name = trimmed;
    save();
    emit playlistsChanged();
}

int PlaylistManager::duplicatePlaylist(int index) {
    if (index < 0 || index >= m_playlists.size()) return -1;
    UserPlaylist copy = m_playlists.at(index);
    copy.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    copy.name += tr(" copy");
    m_playlists.append(copy);
    save();
    emit playlistsChanged();
    return m_playlists.size() - 1;
}

void PlaylistManager::addTrack(int playlistIndex, const QString& trackId) {
    if (playlistIndex < 0 || playlistIndex >= m_playlists.size() || trackId.isEmpty()) return;
    if (m_playlists[playlistIndex].trackIds.contains(trackId)) return;
    m_playlists[playlistIndex].trackIds.append(trackId);
    save();
    emit playlistsChanged();
}

void PlaylistManager::removeTrack(int playlistIndex, const QString& trackId) {
    if (playlistIndex < 0 || playlistIndex >= m_playlists.size()) return;
    m_playlists[playlistIndex].trackIds.removeAll(trackId);
    save();
    emit playlistsChanged();
}
