#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <QObject>

// Satu playlist pengguna: id permanen, nama, dan daftar id lagu sesuai urutan.
struct UserPlaylist {
    QString id;
    QString name;
    QStringList trackIds;
};

// Mengelola daftar playlist buatan pengguna: tambah, hapus, rename, duplikat,
// dan persistensi ke JSON di AppDataLocation.
class PlaylistManager : public QObject {
    Q_OBJECT
public:
    explicit PlaylistManager(QObject* parent = nullptr);

    const QList<UserPlaylist>& playlists() const { return m_playlists; }
    int count() const { return m_playlists.size(); }
    const UserPlaylist& at(int index) const { return m_playlists.at(index); }
    const UserPlaylist* findById(const QString& id) const;
    int indexOfId(const QString& id) const;
    QString idAt(int index) const;
    QString nameAt(int index) const;

    // Operasi.
    int addPlaylist(const QString& name);          // kembalikan indeks baru
    void removePlaylist(int index);
    void renamePlaylist(int index, const QString& newName);
    int duplicatePlaylist(int index);              // kembalikan indeks baru
    void addTrack(int playlistIndex, const QString& trackId);
    void removeTrack(int playlistIndex, const QString& trackId);

    // Muat/simpan.
    void load();
    void save() const;

signals:
    void playlistsChanged();

private:
    QString storagePath() const;
    QList<UserPlaylist> m_playlists;
};
