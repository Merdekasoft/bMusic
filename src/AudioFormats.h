#pragma once

#include <QString>
#include <QStringList>

// Daftar format audio yang didukung pemindai, dialog berkas, dan mesin putar.
// Mesin putar memakai backend FFmpeg Qt Multimedia, sehingga seluruh kontainer
// di bawah ini dapat diputar tanpa pustaka tambahan.
namespace AudioFormats {

// Ekstensi tanpa titik, huruf kecil (mp3, ogg, flac, ...).
QStringList extensions();

// Pola untuk dialog QFileDialog, mis. "*.mp3 *.ogg *.flac".
QString patterns();

// Filter siap pakai untuk QFileDialog.
QString fileDialogFilter();

// true bila path memiliki ekstensi audio yang didukung (tanpa melihat isi berkas).
bool isSupported(const QString& path);

}  // namespace AudioFormats
