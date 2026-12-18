#pragma once

#include <QAbstractTableModel>
#include <QIcon>
#include <QVector>
#include <QWidget>

#include "AlbumListModel.h"

class QLabel;
class QPushButton;
class QTableView;
class TrackLibrary;

// Model ringkas untuk lagu di satu album: status play, #, Name, Time.
class AlbumTrackModel : public QAbstractTableModel {
    Q_OBJECT
public:
    enum Column { ColPlaying = 0, ColNumber, ColName, ColTime, ColCount };
    enum Role { PathRole = Qt::UserRole + 100, TrackIndexRole, NowPlayingStateRole };

    explicit AlbumTrackModel(TrackLibrary* library, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;

    void setAlbum(const AlbumEntry& album);
    const QVector<int>& trackIndices() const { return m_indices; }
    int trackIndexAt(int row) const;

    void setNowPlaying(const QString& path);
    void setPlaying(bool playing);

private:
    void refreshRow(const QString& path);

    TrackLibrary* m_library = nullptr;
    QVector<int> m_indices;
    QString m_nowPath;
    bool m_playing = false;
    QIcon m_iconPlaying;
    QIcon m_iconPaused;
};

// Halaman detail album: tombol kembali, sampul besar, info, dan daftar lagu.
class AlbumDetailView : public QWidget {
    Q_OBJECT
public:
    explicit AlbumDetailView(TrackLibrary* library, QWidget* parent = nullptr);

    void setAlbum(const AlbumEntry& album);
    const AlbumEntry& album() const { return m_album; }
    QVector<int> trackIndices() const { return m_model->trackIndices(); }
    void setNowPlaying(const QString& path);
    void setPlaying(bool playing);
    void refreshCover();

signals:
    void backRequested();
    void playAlbumRequested(bool shuffle);
    void trackActivated(int row);

private:
    void buildUi();

    TrackLibrary* m_library = nullptr;
    AlbumEntry m_album;
    AlbumTrackModel* m_model = nullptr;
    QLabel* m_cover = nullptr;
    QLabel* m_title = nullptr;
    QLabel* m_artist = nullptr;
    QLabel* m_sub = nullptr;
    QTableView* m_table = nullptr;
    QPushButton* m_back = nullptr;
    QPushButton* m_play = nullptr;
    QPushButton* m_shuffle = nullptr;
};
