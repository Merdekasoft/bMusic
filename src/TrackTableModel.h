#pragma once

#include <QAbstractTableModel>
#include <QCollator>
#include <QIcon>
#include <QString>
#include <QMimeData>

#include <vector>

#include "Source.h"
#include "Track.h"

class PlaylistManager;
class TrackLibrary;

// Model tabel untuk semua tampilan sidebar. Satu Row adalah lagu atau header grup.
class TrackTableModel : public QAbstractTableModel {
    Q_OBJECT
public:
    enum Column { ColPlaying = 0, ColTitle, ColTime, ColArtist, ColAlbum, ColGenre, ColYear, ColCount };
    enum Role {
        PathRole = Qt::UserRole + 100,
        NowPlayingStateRole,
        KindRole,
        TrackIdRole,
        HeaderTextRole,
        HeaderCountRole
    };

    struct Row {
        enum Kind { Track, GroupHeader };
        Kind kind = Track;
        int trackIndex = -1;       // indeks di TrackLibrary, -1 untuk header
        QString headerText;
        int headerCount = 0;
    };

    static constexpr const char* kTrackIdsMime = "application/x-bmusic-track-ids";

    TrackTableModel(TrackLibrary* library, PlaylistManager* playlists, QObject* parent = nullptr);

    const Source& source() const { return m_source; }
    QString searchText() const { return m_searchText; }
    int sortColumn() const { return m_sortColumn; }
    Qt::SortOrder sortOrder() const { return m_sortOrder; }

    int rowCount(const QModelIndex& parent = {}) const override;
    int columnCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    QStringList mimeTypes() const override;
    QMimeData* mimeData(const QModelIndexList& indexes) const override;

    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

    // Membangun ulang baris sesuai sumber, pencarian, dan sortir aktif.
    void setSource(const Source& source);
    void setSearchText(const QString& text);
    void refresh();

    const Row& rowAt(int row) const { return m_rows.at(size_t(row)); }
    bool isTrackRow(int row) const;
    bool isGroupHeader(const QModelIndex& index) const;
    int trackIndexAt(int row) const;
    QString pathAtRow(int row) const;
    QString idAtRow(int row) const;
    int trackRowCount() const;
    int rowOfTrackIndex(int trackIndex) const;
    std::vector<int> visibleTrackIndices() const;

    void setNowPlaying(const QString& path);
    void setPlaying(bool playing);

signals:
    void sourceChanged(const Source& source);

private:
    void rebuild();
    bool matchesSearch(const Track& t) const;
    QString groupKey(const Track& t) const;
    int compareColumn(int column, const Track& a, const Track& b) const;
    void refreshNowPlayingRow(const QString& path);

    TrackLibrary* m_library = nullptr;
    PlaylistManager* m_playlists = nullptr;
    Source m_source;
    QString m_searchText;
    int m_sortColumn = ColTitle;
    Qt::SortOrder m_sortOrder = Qt::AscendingOrder;
    bool m_userSorted = false;
    std::vector<Row> m_rows;
    QString m_nowPath;
    bool m_playing = false;
    QIcon m_iconPlaying;
    QIcon m_iconPaused;
};
