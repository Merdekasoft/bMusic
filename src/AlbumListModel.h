#pragma once

#include <QAbstractListModel>
#include <QCollator>
#include <QVector>

#include "Track.h"

class TrackLibrary;

// Satu album unik di grid: judul/artis tampilan + indeks lagu di TrackLibrary.
struct AlbumEntry {
    QString key;          // album + artis (huruf kecil) untuk pengelompokan
    QString title;
    QString artist;
    QString genre;
    int year = 0;
    QString coverPath;    // lagu pertama; dipakai CoverArt::load()
    QVector<int> trackIndices;
    qint64 durationMs = 0;

    int songCount() const { return trackIndices.size(); }
};

// Model grid album. Mengelompokkan seluruh library berdasarkan pasangan
// (Album, Artist/AlbumArtist) dan menyaring berdasarkan judul album atau artis.
class AlbumListModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Role {
        TitleRole = Qt::UserRole + 1,
        ArtistRole,
        GenreRole,
        YearRole,
        CoverPathRole,
        SongCountRole,
        DurationRole,
        KeyRole
    };

    explicit AlbumListModel(TrackLibrary* library, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

    void setSearchText(const QString& text);
    QString searchText() const { return m_searchText; }
    void rebuild();
    // Sampul selesai diunduh: beri tahu view supaya kartu menggambar ulang.
    void refreshCovers();

    const AlbumEntry& albumAt(int row) const { return m_albums.at(size_t(row)); }
    int albumCount() const { return int(m_albums.size()); }
    int totalSongs() const;
    qint64 totalDurationMs() const;
    int rowOfKey(const QString& key) const;

signals:
    void changed();

private:
    bool matchesSearch(const Track& t) const;

    TrackLibrary* m_library = nullptr;
    QString m_searchText;
    QVector<AlbumEntry> m_albums;
};
