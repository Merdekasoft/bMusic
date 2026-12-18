#pragma once

#include <QAbstractListModel>
#include <QStyledItemDelegate>
#include <QVector>
#include <QWidget>

#include "Track.h"

#include <QAbstractTableModel>
#include <QIcon>

class QLabel;
class QListView;
class QPushButton;
class QSplitter;
class QTableView;
class TrackLibrary;

class GenreTrackTableModel : public QAbstractTableModel {
    Q_OBJECT
public:
    enum Column { ColPlaying = 0, ColName, ColArtist, ColAlbum, ColTime, ColYear, ColGenre, ColCount };
    explicit GenreTrackTableModel(TrackLibrary* lib, QObject* parent = nullptr);
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    QVariant headerData(int section, Qt::Orientation o, int role) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    void setTracks(const QVector<int>& indices);
    const QVector<int>& trackIndices() const { return m_indices; }
    void setNowPlaying(const QString& path, bool playing);
private:
    void refreshPath(const QString& path);
    TrackLibrary* m_library = nullptr;
    QVector<int> m_indices;
    QString m_nowPath;
    bool m_playing = false;
    QIcon m_iconPlaying;
    QIcon m_iconPaused;
};

struct GenreEntry {
    QString key;      // huruf kecil, kosong untuk "All Genres"
    QString name;
    QVector<int> trackIndices;
    qint64 durationMs = 0;
    int albumCount() const;
    int songCount() const { return trackIndices.size(); }
};

class GenreListModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Role { NameRole = Qt::UserRole + 1, SongCountRole, DurationRole, IsAllRole, AlbumCountRole };

    explicit GenreListModel(TrackLibrary* library, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

    void setSearchText(const QString& text);
    void rebuild();
    const GenreEntry& genreAt(int row) const { return m_genres.at(row); }
    int genreCount() const;  // tanpa All Genres
    int totalSongs() const;
    qint64 totalDurationMs() const;

signals:
    void changed();

private:
    bool matches(const Track& t) const;
    TrackLibrary* m_library = nullptr;
    QString m_searchText;
    QVector<GenreEntry> m_genres;
};

class GenreListDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    explicit GenreListDelegate(QObject* parent = nullptr);
    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
};

class GenresView : public QWidget {
    Q_OBJECT
public:
    explicit GenresView(TrackLibrary* library, QWidget* parent = nullptr);

    void setSearchText(const QString& text);
    void setNowPlaying(const QString& path);
    void setPlaying(bool playing);
    int visibleGenreCount() const;
    int visibleSongCount() const;
    qint64 visibleDurationMs() const;
    void playSelected(bool shuffle);
    void ensureDefaultSelection();

signals:
    void playRequested(const QVector<int>& trackIndices, bool shuffle);
    void trackActivated(const QVector<int>& trackIndices, int row);

private:
    void buildUi();
    void rebuildDetail();
    void updateColumnVisibility();
    QVector<int> allTrackIndices() const;

    TrackLibrary* m_library = nullptr;
    GenreListModel* m_model = nullptr;
    GenreTrackTableModel* m_trackModel = nullptr;
    QString m_nowPath;
    bool m_playing = false;
    QSplitter* m_splitter = nullptr;
    QListView* m_list = nullptr;
    QLabel* m_detailTitle = nullptr;
    QLabel* m_detailSub = nullptr;
    QPushButton* m_play = nullptr;
    QPushButton* m_shuffle = nullptr;
    QTableView* m_table = nullptr;
    QLabel* m_empty = nullptr;
};
