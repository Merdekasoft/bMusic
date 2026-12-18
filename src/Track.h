#pragma once

#include <QList>
#include <QString>

// Satu entri lagu di perpustakaan.
struct Track {
    QString id;     // id stabil di perpustakaan (path absolut yang sudah dibersihkan)
    QString path;   // path absolut, sudah dibersihkan (QDir::cleanPath)
    QString title;
    QString artist;
    QString album;
    QString genre;
    int year = 0;
    int trackNo = 0;
    qint64 durationMs = 0;
    qint64 sizeBytes = 0;
    qint64 addedSecs = 0;  // waktu ditambahkan (epoch, detik)
    qint64 mtimeSecs = 0;  // waktu modifikasi file saat metadata dibaca
    qint64 order = 0;      // urutan penambahan ke perpustakaan (diisi TrackLibrary)
    int playCount = 0;     // jumlah putaran yang melewati 50% durasi
    qint64 lastPlayed = 0; // epoch detik, 0 bila belum pernah diputar

    // Membaca tag ID3 dan durasi dari file MP3.
    static Track fromFile(const QString& path);
};

using TrackList = QList<Track>;
