#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

#include <vector>

#include "Track.h"

// Kumpulan lagu perpustakaan + penyimpanan permanennya. Menjadi satu-satunya
// sumber data bagi TrackTableModel, statistik, dan pemutaran.
class TrackLibrary : public QObject {
    Q_OBJECT
public:
    explicit TrackLibrary(QObject* parent = nullptr);

    void load();
    void save() const;

    int size() const { return int(m_tracks.size()); }
    bool isEmpty() const { return m_tracks.empty(); }
    const Track& at(int index) const { return m_tracks.at(size_t(index)); }
    const std::vector<Track>& tracks() const { return m_tracks; }

    int indexOfPath(const QString& path) const;
    int indexOfId(const QString& id) const;
    Track* findByPath(const QString& path);
    const Track* findByPath(const QString& path) const;
    QString idForPath(const QString& path) const;
    QString pathForId(const QString& id) const;
    QStringList paths() const;

    // Mengembalikan jumlah lagu baru yang benar-benar ditambahkan.
    int addTracks(const TrackList& tracks);
    int removeTracks(const QStringList& paths);
    void setDuration(const QString& path, qint64 ms);
    void setTrackInfo(const QString& path, const Track& info);

    // Dipanggil sekali per putaran yang melewati 50% durasi.
    void notePlayed(const QString& path);

signals:
    void libraryChanged();
    void trackChanged(const QString& path);

private:
    std::vector<Track> m_tracks;
    qint64 m_nextOrder = 0;
};
