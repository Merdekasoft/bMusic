#include "TrackLibrary.h"

#include "LibraryStore.h"

#include <QDateTime>
#include <QSet>

#include <algorithm>

TrackLibrary::TrackLibrary(QObject* parent) : QObject(parent) {}

void TrackLibrary::load() {
    const TrackList loaded = LibraryStore::load();
    m_tracks.assign(loaded.begin(), loaded.end());
    m_nextOrder = 0;
    for (Track& t : m_tracks) {
        if (t.id.isEmpty()) t.id = t.path;
        t.order = ++m_nextOrder;
    }
    emit libraryChanged();
}

void TrackLibrary::save() const {
    TrackList list;
    list.reserve(int(m_tracks.size()));
    for (const Track& t : m_tracks) list.append(t);
    LibraryStore::save(list);
}

int TrackLibrary::indexOfPath(const QString& path) const {
    if (path.isEmpty()) return -1;
    for (size_t i = 0; i < m_tracks.size(); ++i) {
        if (m_tracks[i].path == path) return int(i);
    }
    return -1;
}

int TrackLibrary::indexOfId(const QString& id) const {
    if (id.isEmpty()) return -1;
    for (size_t i = 0; i < m_tracks.size(); ++i) {
        if (m_tracks[i].id == id) return int(i);
    }
    return -1;
}

Track* TrackLibrary::findByPath(const QString& path) {
    const int i = indexOfPath(path);
    return i < 0 ? nullptr : &m_tracks[size_t(i)];
}

const Track* TrackLibrary::findByPath(const QString& path) const {
    const int i = indexOfPath(path);
    return i < 0 ? nullptr : &m_tracks[size_t(i)];
}

QString TrackLibrary::idForPath(const QString& path) const {
    const Track* t = findByPath(path);
    return t ? t->id : QString();
}

QString TrackLibrary::pathForId(const QString& id) const {
    const int i = indexOfId(id);
    return i < 0 ? QString() : m_tracks[size_t(i)].path;
}

QStringList TrackLibrary::paths() const {
    QStringList result;
    result.reserve(int(m_tracks.size()));
    for (const Track& t : m_tracks) result.append(t.path);
    return result;
}

int TrackLibrary::addTracks(const TrackList& tracks) {
    QSet<QString> known;
    for (const Track& t : m_tracks) known.insert(t.path);

    TrackList fresh;
    for (const Track& in : tracks) {
        if (in.path.isEmpty() || known.contains(in.path)) continue;
        known.insert(in.path);
        Track t = in;
        if (t.id.isEmpty()) t.id = t.path;
        fresh.append(t);
    }
    if (fresh.isEmpty()) return 0;

    m_tracks.reserve(m_tracks.size() + size_t(fresh.size()));
    for (const Track& t : fresh) {
        Track copy = t;
        copy.order = ++m_nextOrder;
        m_tracks.push_back(std::move(copy));
    }
    emit libraryChanged();
    return fresh.size();
}

int TrackLibrary::removeTracks(const QStringList& paths) {
    if (paths.isEmpty()) return 0;
    QSet<QString> doomed(paths.begin(), paths.end());
    const size_t before = m_tracks.size();
    m_tracks.erase(std::remove_if(m_tracks.begin(), m_tracks.end(),
                                  [&doomed](const Track& t) { return doomed.contains(t.path); }),
                   m_tracks.end());
    const int removed = int(before - m_tracks.size());
    if (removed > 0) emit libraryChanged();
    return removed;
}

void TrackLibrary::setDuration(const QString& path, qint64 ms) {
    Track* t = findByPath(path);
    if (!t || ms <= 0 || t->durationMs == ms) return;
    t->durationMs = ms;
    emit trackChanged(path);
}

void TrackLibrary::setTrackInfo(const QString& path, const Track& info) {
    Track* t = findByPath(path);
    if (!t) return;
    t->title = info.title;
    t->artist = info.artist;
    t->album = info.album;
    t->genre = info.genre;
    t->year = info.year;
    t->trackNo = info.trackNo;
    emit trackChanged(path);
}

void TrackLibrary::notePlayed(const QString& path) {
    Track* t = findByPath(path);
    if (!t) return;
    ++t->playCount;
    t->lastPlayed = QDateTime::currentSecsSinceEpoch();
    save();
    emit trackChanged(path);
}
