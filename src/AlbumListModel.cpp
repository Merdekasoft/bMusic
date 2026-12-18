#include "AlbumListModel.h"

#include "TrackLibrary.h"

#include <QCollator>
#include <QHash>

#include <algorithm>

namespace {

// Urutan alami agar "Album 2" muncul sebelum "Album 10".
int naturalCompare(const QString& a, const QString& b, const QCollator& coll) {
    int i = 0;
    int j = 0;
    while (i < a.size() && j < b.size()) {
        if (a.at(i).isDigit() && b.at(j).isDigit()) {
            const int si = i;
            const int sj = j;
            while (i < a.size() && a.at(i).isDigit()) ++i;
            while (j < b.size() && b.at(j).isDigit()) ++j;
            QStringView na = QStringView(a).mid(si, i - si);
            QStringView nb = QStringView(b).mid(sj, j - sj);
            while (na.size() > 1 && na.front() == QLatin1Char('0')) na = na.mid(1);
            while (nb.size() > 1 && nb.front() == QLatin1Char('0')) nb = nb.mid(1);
            if (na.size() != nb.size()) return na.size() < nb.size() ? -1 : 1;
            const int c = na.compare(nb);
            if (c != 0) return c < 0 ? -1 : 1;
        } else {
            const int si = i;
            const int sj = j;
            while (i < a.size() && !a.at(i).isDigit()) ++i;
            while (j < b.size() && !b.at(j).isDigit()) ++j;
            const int c = coll.compare(a.mid(si, i - si), b.mid(sj, j - sj));
            if (c != 0) return c < 0 ? -1 : 1;
        }
    }
    if (i < a.size()) return 1;
    if (j < b.size()) return -1;
    return 0;
}

QString groupKeyFor(const Track& t) {
    const QString album = t.album.trimmed().toLower();
    // Track belum punya kolom AlbumArtist terpisah; artis utama dipakai sebagai
    // pengelompokan (fallback "Unknown" bila kosong).
    const QString artist = t.artist.trimmed().toLower();
    return album + QChar(0x1F) + artist;
}

}  // namespace

AlbumListModel::AlbumListModel(TrackLibrary* library, QObject* parent)
    : QAbstractListModel(parent), m_library(library) {
    if (m_library) {
        connect(m_library, &TrackLibrary::libraryChanged, this, &AlbumListModel::rebuild);
        connect(m_library, &TrackLibrary::trackChanged, this, &AlbumListModel::rebuild);
    }
    rebuild();
}

int AlbumListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : m_albums.size();
}

QVariant AlbumListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_albums.size()) return {};
    const AlbumEntry& album = m_albums.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case TitleRole: return album.title;
    case ArtistRole: return album.artist;
    case GenreRole: return album.genre;
    case YearRole: return album.year > 0 ? album.year : QVariant();
    case CoverPathRole: return album.coverPath;
    case SongCountRole: return album.songCount();
    case DurationRole: return album.durationMs;
    case KeyRole: return album.key;
    default: return {};
    }
}

bool AlbumListModel::matchesSearch(const Track& t) const {
    if (m_searchText.isEmpty()) return true;
    return t.album.contains(m_searchText, Qt::CaseInsensitive) ||
           t.artist.contains(m_searchText, Qt::CaseInsensitive);
}

void AlbumListModel::setSearchText(const QString& text) {
    if (text == m_searchText) return;
    m_searchText = text;
    rebuild();
}

void AlbumListModel::rebuild() {
    beginResetModel();
    m_albums.clear();

    if (m_library) {
        QCollator coll;
        coll.setCaseSensitivity(Qt::CaseInsensitive);
        QHash<QString, int> byKey;

        for (int i = 0; i < m_library->size(); ++i) {
            const Track& t = m_library->at(i);
            if (!matchesSearch(t)) continue;

            const QString key = groupKeyFor(t);
            int pos = byKey.value(key, -1);
            if (pos < 0) {
                AlbumEntry album;
                album.key = key;
                album.title = t.album.trimmed().isEmpty() ? tr("Unknown Album") : t.album.trimmed();
                album.artist = t.artist.trimmed().isEmpty() ? tr("Unknown Artist") : t.artist.trimmed();
                album.coverPath = t.path;
                byKey.insert(key, m_albums.size());
                m_albums.append(album);
                pos = m_albums.size() - 1;
            }

            AlbumEntry& album = m_albums[pos];
            album.trackIndices.append(i);
            album.durationMs += qMax<qint64>(0, t.durationMs);
            if (album.genre.isEmpty() && !t.genre.trimmed().isEmpty()) album.genre = t.genre.trimmed();
            if (t.year > album.year) album.year = t.year;
        }

        // Lagu dalam album: nomor track dulu, lalu judul ( Natural order ).
        for (AlbumEntry& album : m_albums) {
            std::stable_sort(album.trackIndices.begin(), album.trackIndices.end(),
                             [this, &coll](int ia, int ib) {
                                 const Track& a = m_library->at(ia);
                                 const Track& b = m_library->at(ib);
                                 const int na = a.trackNo > 0 ? a.trackNo : 1000000;
                                 const int nb = b.trackNo > 0 ? b.trackNo : 1000000;
                                 if (na != nb) return na < nb;
                                 return naturalCompare(a.title, b.title, coll) < 0;
                             });
        }

        std::stable_sort(m_albums.begin(), m_albums.end(), [&coll](const AlbumEntry& a, const AlbumEntry& b) {
            const int c = naturalCompare(a.title, b.title, coll);
            if (c != 0) return c < 0;
            return naturalCompare(a.artist, b.artist, coll) < 0;
        });
    }

    endResetModel();
    emit changed();
}

void AlbumListModel::refreshCovers() {
    if (m_albums.isEmpty()) return;
    emit dataChanged(index(0), index(m_albums.size() - 1), {Qt::DecorationRole, CoverPathRole});
}

int AlbumListModel::totalSongs() const {
    int total = 0;
    for (const AlbumEntry& album : m_albums) total += album.songCount();
    return total;
}

qint64 AlbumListModel::totalDurationMs() const {
    qint64 total = 0;
    for (const AlbumEntry& album : m_albums) total += album.durationMs;
    return total;
}

int AlbumListModel::rowOfKey(const QString& key) const {
    for (int i = 0; i < m_albums.size(); ++i) {
        if (m_albums.at(i).key == key) return i;
    }
    return -1;
}
