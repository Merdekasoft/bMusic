#pragma once

#include <QAbstractListModel>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QWidget>

#include "AlbumListModel.h"

class QLabel;
class QListView;
class QPushButton;
class QScrollArea;
class QSplitter;
class QVBoxLayout;
class QTableView;
class TrackLibrary;

struct ArtistAlbum {
    AlbumEntry album;
    QString artistKey;  // kunci artis yang menampilkan album ini
};

struct ArtistEntry {
    QString key;           // nama artis, huruf kecil
    QString name;          // nama tampilan
    QString coverPath;     // sampul representatif
    QVector<int> albumRows;  // baris album di AlbumListModel
    QVector<ArtistAlbum> albums;
    int songCount = 0;
    qint64 durationMs = 0;
};

class ArtistListModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Role {
        NameRole = Qt::UserRole + 1,
        AlbumCountRole,
        SongCountRole,
        DurationRole,
        CoverPathRole,
        IsAllRole
    };

    explicit ArtistListModel(TrackLibrary* library, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

    void setSearchText(const QString& text);
    void rebuild();
    void refreshCovers();

    const ArtistEntry& artistAt(int row) const { return m_artists.at(row); }
    int artistCount() const;
    int totalSongs() const;
    qint64 totalDurationMs() const;
    int rowOfKey(const QString& key) const;

signals:
    void changed();

private:
    bool matches(const Track& t) const;

    TrackLibrary* m_library = nullptr;
    QString m_searchText;
    QVector<ArtistEntry> m_artists;
};

class ArtistListDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    explicit ArtistListDelegate(QObject* parent = nullptr);
    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
};

// Tampilan master-detail untuk tab Artists.
class ArtistsView : public QWidget {
    Q_OBJECT
public:
    explicit ArtistsView(TrackLibrary* library, AlbumListModel* albumModel, QWidget* parent = nullptr);

    void setSearchText(const QString& text);
    void refreshCovers();
    void setNowPlaying(const QString& path);
    void setPlaying(bool playing);
    int visibleArtistCount() const;
    int visibleSongCount() const;
    qint64 visibleDurationMs() const;
    void playSelected(bool shuffle);
    // Pastikan "All Artists" terpilih bila ada data; kosongkan bila library kosong.
    void ensureDefaultSelection();

signals:
    void playRequested(const QVector<int>& trackIndices, bool shuffle);
    void trackActivated(const QVector<int>& trackIndices, int row);

protected:
    void showEvent(QShowEvent* e) override;

private:
    void buildUi();
    void rebuildDetail();
    void addAlbumBlock(QVBoxLayout* layout, const AlbumEntry& album, bool showArtist);
    void clearBlocks();
    QVector<int> allTrackIndices() const;
    void showEmptyState(bool empty);

    TrackLibrary* m_library = nullptr;
    AlbumListModel* m_albumModel = nullptr;
    ArtistListModel* m_model = nullptr;
    QSplitter* m_splitter = nullptr;
    QListView* m_list = nullptr;
    QLabel* m_detailTitle = nullptr;
    QLabel* m_detailSub = nullptr;
    QPushButton* m_play = nullptr;
    QPushButton* m_shuffle = nullptr;
    QScrollArea* m_scroll = nullptr;
    QWidget* m_blocksHost = nullptr;
    QVBoxLayout* m_blocksLayout = nullptr;
    QLabel* m_empty = nullptr;

    QString m_nowPath;
    bool m_playing = false;
    // Panel detail memuat sampul dan membuat tabel lagu per album, jadi baru
    // dibangun saat tab Artists benar-benar tampil (cold start lebih cepat).
    bool m_detailStale = true;
    QVector<QTableView*> m_tables;
};
