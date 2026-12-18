#pragma once

#include "Track.h"

#include <QImage>
#include <QString>

// Penyimpanan perpustakaan ke JSON di folder data aplikasi (cache metadata supaya start cepat).
namespace LibraryStore {

QString filePath();

// Memuat perpustakaan. File yang sudah hilang dibuang; file yang berubah dibaca ulang.
TrackList load();

bool save(const TrackList& tracks);

// Informasi lagu hasil edit pengguna disimpan terpisah, tidak menimpa tag MP3.
bool saveInfo(const QString& trackPath, const Track& info);
bool clearInfo(const QString& trackPath);
void applyInfo(const QString& trackPath, Track& track);
void applyInfo(TrackList& tracks);

// Sampul pilihan pengguna disimpan sebagai file PNG terpisah, tidak menimpa tag MP3.
QString coverPath(const QString& trackPath);
bool hasCover(const QString& trackPath);
QImage loadCover(const QString& trackPath);
bool saveCover(const QString& trackPath, const QImage& image);
bool clearCover(const QString& trackPath);

}  // namespace LibraryStore
