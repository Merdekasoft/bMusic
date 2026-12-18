#include "TrackTableModel.h"

#include "PlaylistManager.h"
#include "Theme.h"
#include "TrackLibrary.h"

#include <QCollator>
#include <QFileInfo>
#include <QUrl>

#include <algorithm>
#include <functional>

namespace {

// Perbandingan alami: angka dibandingkan sebagai angka ("Lagu 2" < "Lagu 10"),
// teks memakai QCollator sadar locale.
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

}  // namespace

TrackTableModel::TrackTableModel(TrackLibrary* library, PlaylistManager* playlists, QObject* parent)
    : QAbstractTableModel(parent),
      m_library(library),
      m_playlists(playlists),
      m_iconPlaying(Theme::nowPlayingIcon(true)),
      m_iconPaused(Theme::nowPlayingIcon(false)) {}

int TrackTableModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : int(m_rows.size());
}

int TrackTableModel::columnCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : ColCount;
}

bool TrackTableModel::isTrackRow(int row) const {
    return row >= 0 && row < int(m_rows.size()) && m_rows[size_t(row)].kind == Row::Track;
}

bool TrackTableModel::isGroupHeader(const QModelIndex& index) const {
    return index.isValid() && !isTrackRow(index.row());
}

int TrackTableModel::trackIndexAt(int row) const {
    return isTrackRow(row) ? m_rows[size_t(row)].trackIndex : -1;
}

QString TrackTableModel::pathAtRow(int row) const {
    const int ti = trackIndexAt(row);
    if (ti < 0 || !m_library) return {};
    return m_library->at(ti).path;
}

QString TrackTableModel::idAtRow(int row) const {
    const int ti = trackIndexAt(row);
    if (ti < 0 || !m_library) return {};
    const Track& t = m_library->at(ti);
    return t.id.isEmpty() ? t.path : t.id;
}

int TrackTableModel::trackRowCount() const {
    int n = 0;
    for (const Row& r : m_rows) {
        if (r.kind == Row::Track) ++n;
    }
    return n;
}

int TrackTableModel::rowOfTrackIndex(int trackIndex) const {
    for (size_t r = 0; r < m_rows.size(); ++r) {
        if (m_rows[r].kind == Row::Track && m_rows[r].trackIndex == trackIndex) return int(r);
    }
    return -1;
}

std::vector<int> TrackTableModel::visibleTrackIndices() const {
    std::vector<int> result;
    result.reserve(m_rows.size());
    for (const Row& r : m_rows) {
        if (r.kind == Row::Track) result.push_back(r.trackIndex);
    }
    return result;
}

QVariant TrackTableModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= int(m_rows.size())) return {};
    const Row& row = m_rows[size_t(index.row())];
    const int c = index.column();

    if (row.kind == Row::GroupHeader) {
        switch (role) {
        case KindRole: return int(Row::GroupHeader);
        case HeaderTextRole: return row.headerText;
        case HeaderCountRole: return row.headerCount;
        case Qt::DisplayRole: return c == 0 ? row.headerText : QString();
        case Qt::TextAlignmentRole: return int(Qt::AlignLeft | Qt::AlignVCenter);
        default: return {};
        }
    }

    if (!m_library || row.trackIndex < 0 || row.trackIndex >= m_library->size()) return {};
    const Track& t = m_library->at(row.trackIndex);

    switch (role) {
    case Qt::DisplayRole:
        switch (c) {
        case ColTitle: return t.title;
        case ColTime: return t.durationMs > 0 ? Theme::formatDuration(t.durationMs) : QString();
        case ColArtist: return t.artist;
        case ColAlbum: return t.album;
        case ColGenre: return t.genre;
        case ColYear: return t.year > 0 ? QString::number(t.year) : QString();
        default: break;
        }
        break;
    case Qt::DecorationRole:
        if (c == ColPlaying && !m_nowPath.isEmpty() && t.path == m_nowPath) {
            return m_playing ? m_iconPlaying : m_iconPaused;
        }
        break;
    case Qt::TextAlignmentRole:
        return int((c == ColTime ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter);
    case Qt::ToolTipRole:
        break;
    case KindRole: return int(Row::Track);
    case PathRole: return t.path;
    case TrackIdRole: return t.id.isEmpty() ? t.path : t.id;
    case NowPlayingStateRole: return m_playing;
    default: break;
    }
    return {};
}

QVariant TrackTableModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal) return {};
    if (role == Qt::TextAlignmentRole) {
        return int((section == ColTime ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter);
    }
    if (role != Qt::DisplayRole) return {};
    switch (section) {
    case ColTitle: return tr("Name");
    case ColTime: return tr("Time");
    case ColArtist: return tr("Artist");
    case ColAlbum: return tr("Album");
    case ColGenre: return tr("Genre");
    case ColYear: return tr("Year");
    default: return QString();
    }
}

Qt::ItemFlags TrackTableModel::flags(const QModelIndex& index) const {
    if (!index.isValid() || !isTrackRow(index.row())) {
        // Header grup tidak bisa dipilih, diseret, atau diedit.
        return Qt::ItemIsEnabled;
    }
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled;
}

QStringList TrackTableModel::mimeTypes() const {
    return QStringList{kTrackIdsMime, QStringLiteral("text/uri-list"), QStringLiteral("text/plain")};
}

QMimeData* TrackTableModel::mimeData(const QModelIndexList& indexes) const {
    QStringList ids;
    QStringList paths;
    QStringList lines;
    for (const QModelIndex& idx : indexes) {
        // SelectRows mengirim semua kolom; terima baris lagu dari kolom mana pun.
        if (!isTrackRow(idx.row())) continue;
        const int ti = m_rows[size_t(idx.row())].trackIndex;
        if (ti < 0 || !m_library || ti >= m_library->size()) continue;
        const Track& t = m_library->at(ti);
        const QString id = t.id.isEmpty() ? t.path : t.id;
        if (ids.contains(id)) continue;
        ids.append(id);
        paths.append(t.path);
        lines.append(t.title);
    }
    if (ids.isEmpty()) return nullptr;
    auto* mime = new QMimeData;
    mime->setData(QString::fromLatin1(kTrackIdsMime), ids.join(QLatin1Char('\n')).toUtf8());
    mime->setText(lines.join(QLatin1Char('\n')));
    QList<QUrl> urls;
    for (const QString& p : paths) urls.append(QUrl::fromLocalFile(p));
    mime->setUrls(urls);
    return mime;
}

void TrackTableModel::sort(int column, Qt::SortOrder order) {
    if (column < 0 || column >= ColCount) return;
    if (column == m_sortColumn && order == m_sortOrder && m_userSorted) return;
    m_sortColumn = column;
    m_sortOrder = order;
    m_userSorted = true;
    rebuild();
}

void TrackTableModel::setSource(const Source& source) {
    m_source = source;
    m_userSorted = false;
    rebuild();
    emit sourceChanged(m_source);
}

void TrackTableModel::setSearchText(const QString& text) {
    if (text == m_searchText) return;
    m_searchText = text;
    rebuild();
}

void TrackTableModel::refresh() {
    rebuild();
}

int TrackTableModel::compareColumn(int column, const Track& a, const Track& b) const {
    QCollator coll;
    coll.setCaseSensitivity(Qt::CaseInsensitive);
    auto cmpInt = [](qint64 x, qint64 y) { return x < y ? -1 : (x > y ? 1 : 0); };
    auto cmpText = [&coll](const QString& x, const QString& y) { return naturalCompare(x, y, coll); };
    switch (column) {
    case ColTitle: return cmpText(a.title, b.title);
    case ColTime: return cmpInt(a.durationMs, b.durationMs);
    case ColArtist: return cmpText(a.artist, b.artist);
    case ColAlbum: return cmpText(a.album, b.album);
    case ColGenre: return cmpText(a.genre, b.genre);
    case ColYear: return cmpInt(a.year, b.year);
    default: return cmpInt(a.order, b.order);
    }
}

QString TrackTableModel::groupKey(const Track& t) const {
    QString key;
    switch (m_source.type) {
    case SourceType::Artists: key = t.artist; break;
    case SourceType::Albums: key = t.album; break;
    case SourceType::Genres: key = t.genre; break;
    default: break;
    }
    return key.trimmed().isEmpty() ? QStringLiteral("Unknown") : key.trimmed();
}

bool TrackTableModel::matchesSearch(const Track& t) const {
    if (m_searchText.isEmpty()) return true;
    return t.title.contains(m_searchText, Qt::CaseInsensitive) ||
           t.artist.contains(m_searchText, Qt::CaseInsensitive) ||
           t.album.contains(m_searchText, Qt::CaseInsensitive) ||
           t.genre.contains(m_searchText, Qt::CaseInsensitive) ||
           t.path.contains(m_searchText, Qt::CaseInsensitive);
}

void TrackTableModel::rebuild() {
    beginResetModel();
    m_rows.clear();

    if (!m_library) {
        endResetModel();
        return;
    }

    QCollator coll;
    coll.setCaseSensitivity(Qt::CaseInsensitive);
    auto cmpText = [&coll](const QString& x, const QString& y) { return naturalCompare(x, y, coll); };
    auto trackCompare = [this, cmpText](int ia, int ib) {
        const Track& a = m_library->at(ia);
        const Track& b = m_library->at(ib);
        int c = compareColumn(m_sortColumn, a, b);
        if (c != 0) return (m_sortOrder == Qt::AscendingOrder ? c : -c) < 0;
        c = cmpText(a.artist, b.artist);
        if (c != 0) return c < 0;
        c = cmpText(a.album, b.album);
        if (c != 0) return c < 0;
        if (a.trackNo != b.trackNo) return a.trackNo < b.trackNo;
        c = cmpText(a.title, b.title);
        if (c != 0) return c < 0;
        return a.order < b.order;
    };
    auto libraryCompare = [this, cmpText](int ia, int ib) {
        const Track& a = m_library->at(ia);
        const Track& b = m_library->at(ib);
        int c = cmpText(a.artist, b.artist);
        if (c != 0) return c < 0;
        c = cmpText(a.album, b.album);
        if (c != 0) return c < 0;
        if (a.trackNo != b.trackNo) return a.trackNo < b.trackNo;
        c = cmpText(a.title, b.title);
        if (c != 0) return c < 0;
        return a.order < b.order;
    };

    std::vector<int> indices;
    indices.reserve(size_t(m_library->size()));
    for (int i = 0; i < m_library->size(); ++i) {
        if (matchesSearch(m_library->at(i))) indices.push_back(i);
    }

    switch (m_source.type) {
    case SourceType::Music:
        std::sort(indices.begin(), indices.end(), trackCompare);
        for (int i : indices) m_rows.push_back(Row{Row::Track, i, QString(), 0});
        break;

    case SourceType::Artists:
    case SourceType::Albums:
    case SourceType::Genres: {
        // Daftar lagu rata tanpa baris header grup: header lama terpotong menjadi
        // "ong" pada kolom pertama. Albums kini punya halaman grid sendiri.
        std::sort(indices.begin(), indices.end(), [this, &cmpText, libraryCompare, trackCompare](int a, int b) {
            const int c = cmpText(groupKey(m_library->at(a)), groupKey(m_library->at(b)));
            if (c != 0) return c < 0;
            return m_userSorted ? trackCompare(a, b) : libraryCompare(a, b);
        });
        for (int i : indices) m_rows.push_back(Row{Row::Track, i, QString(), 0});
        break;
    }

    case SourceType::RecentlyAdded:
        std::sort(indices.begin(), indices.end(), [this, &cmpText](int a, int b) {
            const Track& ta = m_library->at(a);
            const Track& tb = m_library->at(b);
            if (ta.addedSecs != tb.addedSecs) return ta.addedSecs > tb.addedSecs;
            return cmpText(ta.title, tb.title) < 0;
        });
        for (int i : indices) m_rows.push_back(Row{Row::Track, i, QString(), 0});
        break;

    case SourceType::RecentlyPlayed: {
        std::vector<int> played;
        for (int i : indices) {
            if (m_library->at(i).lastPlayed > 0) played.push_back(i);
        }
        std::sort(played.begin(), played.end(), [this, &cmpText](int a, int b) {
            const Track& ta = m_library->at(a);
            const Track& tb = m_library->at(b);
            if (ta.lastPlayed != tb.lastPlayed) return ta.lastPlayed > tb.lastPlayed;
            return cmpText(ta.title, tb.title) < 0;
        });
        for (int i : played) m_rows.push_back(Row{Row::Track, i, QString(), 0});
        break;
    }

    case SourceType::TopPlayed: {
        std::vector<int> played;
        for (int i : indices) {
            if (m_library->at(i).playCount > 0) played.push_back(i);
        }
        std::sort(played.begin(), played.end(), [this, &cmpText](int a, int b) {
            const Track& ta = m_library->at(a);
            const Track& tb = m_library->at(b);
            if (ta.playCount != tb.playCount) return ta.playCount > tb.playCount;
            if (ta.lastPlayed != tb.lastPlayed) return ta.lastPlayed > tb.lastPlayed;
            return cmpText(ta.title, tb.title) < 0;
        });
        if (played.size() > 25) played.resize(25);
        for (int i : played) m_rows.push_back(Row{Row::Track, i, QString(), 0});
        break;
    }

    case SourceType::UserPlaylist: {
        if (!m_playlists) break;
        const int pi = m_playlists->indexOfId(m_source.playlistId);
        if (pi < 0) break;
        for (const QString& id : m_playlists->at(pi).trackIds) {
            const int ti = m_library->indexOfId(id);
            if (ti >= 0 && matchesSearch(m_library->at(ti))) {
                m_rows.push_back(Row{Row::Track, ti, QString(), 0});
            }
        }
        break;
    }
    case SourceType::Radio:
        // Radio ditangani oleh RadioView, bukan TrackTableModel.
        break;
    }
    endResetModel();
}

void TrackTableModel::setNowPlaying(const QString& path) {
    if (path == m_nowPath) return;
    const QString old = m_nowPath;
    m_nowPath = path;
    refreshNowPlayingRow(old);
    refreshNowPlayingRow(path);
}

void TrackTableModel::setPlaying(bool playing) {
    if (playing == m_playing) return;
    m_playing = playing;
    refreshNowPlayingRow(m_nowPath);
}

void TrackTableModel::refreshNowPlayingRow(const QString& path) {
    if (path.isEmpty()) return;
    for (size_t r = 0; r < m_rows.size(); ++r) {
        const Row& row = m_rows[r];
        if (row.kind != Row::Track || row.trackIndex < 0) continue;
        if (m_library->at(row.trackIndex).path != path) continue;
        const QModelIndex idx = index(int(r), ColPlaying);
        emit dataChanged(idx, idx, {Qt::DecorationRole, NowPlayingStateRole});
    }
}
