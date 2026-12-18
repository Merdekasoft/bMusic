#pragma once

#include <QIcon>
#include <QImage>
#include <QPalette>
#include <QPixmap>
#include <QString>

#include "Glyphs.h"
#include "Track.h"

class QApplication;

// Tampilan bMusic punya 2 skin:
//  1) Skin iTunes: palet terang ala iTunes 12 (abu-abu muda, aksen biru, daftar putih).
//  2) Skin Winamp: warna diambil dari skin Winamp klasik (pledit.txt, viscolor.txt,
//     main.bmp/pled.bmp, background.png), baik bawaan maupun berkas .wsz/folder.
namespace Theme {

// Warna aksen bawaan (seleksi baris, tombol aktif).
inline const QColor kAccentDefault(0x3d, 0x8b, 0xfd);
// Kompatibilitas: warna aksen bawaan saat tidak ada skin.
inline const QColor kAccent(0x3d, 0x8b, 0xfd);

// Memasang style Fusion, font, palet, dan stylesheet ke aplikasi.
// Skin yang tersimpan di QSettings diterapkan lebih dulu (bawaan: iTunes).
void apply(QApplication& app);

QString styleSheet();
QPalette palette();

// Warna permukaan tema terang (digunakan pewarnaan custom).
QColor surfaceColor();   // background jendela utama
QColor baseColor();      // area isi (tabel, input)
QColor textColor();      // teks utama
QColor mutedColor();     // teks redum / sekunder
QColor borderColor();    // garis pemisah
QColor hoverColor();     // latar saat hover
QColor disabledColor();  // elemen nonaktif
QColor accentColor();    // aksen aktif (skin atau bawaan)
QColor toolbarTopColor();
QColor toolbarBottomColor();
QColor statusTopColor();
QColor statusBottomColor();

// ---- 2 skin: iTunes (bawaan) dan Winamp ----
bool skinActive();       // true bila skin Winamp aktif (bawaan .wsz atau berkas)
bool isItunesSkin();     // true bila skin iTunes aktif
QString skinKind();      // "itunes", "winamp-builtin", atau "winamp-file"
QString skinPath();
QString skinName();      // "iTunes", "Winamp Classic", atau nama berkas .wsz
void applyItunesSkin();  // Skin 1: iTunes (bawaan), hapus skin Winamp tersimpan
void applyBuiltinWinampSkin();  // Skin 2: Winamp Classic bawaan
// Menerapkan skin Winamp dari folder skin atau berkas .wsz/.zip. false + error bila bukan skin Winamp.
bool applySkin(const QString& path, QString* error = nullptr);
// Sama seperti applyItunesSkin() (kompatibilitas nama lama).
void clearSkin();
// Tekstur latar dari background.png/bmp skin (pixmap kosong bila skin tidak punya).
QPixmap skinBackgroundPixmap();
// Bentuk Winamp klasik gaya Audacious (skins-qt): sprite main/titlebar/cbuttons/
// shufrep/pledit dari paket skins-data Audacious, digambar MainWindow::paintEvent
// bila skin Winamp aktif. Kosong bila skin iTunes.
struct WinampArt {
    QPixmap main;
    QPixmap titlebar;
    QPixmap cbuttons;
    QPixmap shufrep;
    QPixmap pledit;
};
WinampArt winampArt();

// Ikon "sedang diputar" untuk kolom pertama daftar lagu (aksen biru; putih saat baris terpilih).
QIcon nowPlayingIcon(bool playing);
// Versi redup untuk baris terpilih saat jendela tidak aktif.
QIcon nowPlayingIconDim(bool playing);
// Ikon sidebar (abu-abu; biru saat terpilih).
QIcon sidebarIcon(Glyph glyph);
// Gambar sampul pengganti bila lagu tidak punya cover art.
QImage placeholderCover(int px);
// Ikon aplikasi.
QIcon appIcon();
// Ikon dari tema Breeze (QIcon kosong bila tema tidak punya ikon itu).
QIcon breezeIcon(const char* name);

// Tooltip HTML berisi sampul 96x96 + judul/artis/album/durasi.
QString coverTooltipHtml(const Track& track, const QImage& cover);
// "3:07" atau "1:02:15".
QString formatDuration(qint64 ms);
// "412 lagu, 1,2 hari, 3,34 GB".
QString formatTotals(int count, qint64 ms, qint64 bytes);
// Ringkasan tab Albums: "5 albums, 5 songs, 26 min".
QString formatAlbumTotals(int albums, int songs, qint64 ms);
// Ringkasan tab Artists: "5 artists, 5 songs, 26 min".
QString formatArtistTotals(int artists, int songs, qint64 ms);
// Ringkasan tab Genres: "5 genres, 5 songs, 26 min".
QString formatGenreTotals(int genres, int songs, qint64 ms);

}  // namespace Theme
