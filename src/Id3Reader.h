#pragma once

#include <QImage>
#include <QString>

// Metadata yang diambil dari file MP3.
struct Id3Info {
    QString title;
    QString artist;
    QString album;
    QString genre;
    int year = 0;
    int trackNo = 0;
    qint64 durationMs = 0;
    qint64 sizeBytes = 0;
};

// Pembaca ID3v2.2/2.3/2.4 + ID3v1 + durasi MPEG (Xing/Info/VBRI atau CBR).
// Tanpa dependensi eksternal, aman dipanggil dari thread mana pun.
namespace Id3Reader {

Id3Info read(const QString& path);

// Cover art (APIC) bila ada; QImage kosong bila tidak ada.
QImage cover(const QString& path);

}  // namespace Id3Reader
