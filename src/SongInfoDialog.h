#pragma once

#include <QString>

class QWidget;
class TrackLibrary;

// Dialog edit info lagu (judul, artis, album, genre, tahun, track, sampul).
// Dipakai bersama oleh mode bMusic dan mode Winamp, supaya keduanya memakai
// dialog yang sama. Mengembalikan true bila pengguna menekan OK.
namespace SongInfoDialog {
bool edit(QWidget* parent, TrackLibrary* library, const QString& path);
}
