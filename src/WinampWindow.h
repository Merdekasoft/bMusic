#pragma once

#include <QElapsedTimer>
#include <QPixmap>
#include <QPoint>
#include <QRgb>
#include <QString>
#include <QTimer>
#include <QVector>
#include <QWidget>

class PlayerController;
class TrackLibrary;
class WinampFrame;
class QMenu;
class QPainter;

// Menggambar teks dengan font bitmap skin (text.png), 5x6 px per huruf.
namespace winamp {
void drawBitmapText(QPainter& p, const QPixmap& font, const QPoint& pos, const QString& text);
// Format waktu 6 karakter persis Audacious skins-qt (format_time di main.cc):
// " %2d:%02d" untuk waktu berlalu, "-%3d:%02d" untuk sisa waktu.
QString formatTimeText(qint64 timeMs, qint64 lengthMs, bool remaining);
// Memberi alpha pada font bitmap: warna latar sprite jadi transparan, sehingga
// teks bisa diwarnai ulang (mis. baris lagu aktif di Playlist Editor).
QPixmap fontPixmap(const QPixmap& src);
}

// Jendela pemutar Winamp Classic terpisah (275x116), digambar dari sprite
// Audacious skins-qt like Winamp 2.x: main/titlebar/cbuttons/shufrep/
// playpaus/nums_ex/posbar/volume/balance/monoster/text.
// Jendela utama bMusic tidak berubah: skin Winamp hanya di jendela ini.
class WinampWindow : public QWidget {
    Q_OBJECT
public:
    WinampWindow(PlayerController* player, TrackLibrary* library, QWidget* parent = nullptr);

    void setAlwaysOnTop(bool on);
    void setPlaylistShown(bool on) { m_playlistShown = on; update(); }
    void setEqShown(bool on) { m_eqShown = on; update(); }
    // Host geser/docking (WinampFrame, pola DockHost libaudqt): panel ini
    // anak jendela host, geser titlebar menggeser seluruh host.
    void setCoordinator(WinampFrame* frame) { m_coordinator = frame; }
    // Info radio dari MainWindow: baris judul dan baris kedua LCD Winamp.
    void setRadioInfo(const QString& title, const QString& second);
    void setShaded(bool shaded);
    bool isShaded() const { return m_shaded; }

signals:
    void togglePlaylist();   // tombol PL: buka/tutup jendela playlist Winamp (antrean yang sama)
    void toggleEqualizer();  // tombol EQ: buka/tutup jendela equalizer Winamp
    void switchToMain();     // menu/close: kembali ke jendela bMusic (skin iTunes)

protected:
    void paintEvent(QPaintEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dropEvent(QDropEvent* e) override;

private:
    enum class Hit {
        None, Titlebar, Menu, Minimize, Shade, Close,
        Prev, Play, Pause, Stop, Next, Eject,
        Shuffle, Repeat, Eq, Playlist, Posbar, Volume, Balance, Time,
        Sposbar,   // posbar kecil di mode shade (226,4) 17x7
        SmallTime, // teks waktu kecil di mode shade (130,4)
    };

    Hit hitTest(const QPoint& pt) const;
    void drawTime(QPainter& p);
    void drawSmallVis(QPainter& p);   // visualisasi kecil shade (79,5) 38x5
    void drawShadedTime(QPainter& p); // teks waktu kecil shade (130,4)+(147,4)
    int sposPosForX(int x) const;     // posisi 1..13 posbar kecil dari x jendela
    void drawVis(QPainter& p);  // spektrum berjalan di kotak visualisasi
    void drawScrollText(QPainter& p, const QPoint& pos, const QString& text, int offset);
    void drawBitmapText(QPainter& p, const QPoint& pos, const QString& text);
    static QPixmap loadSprite(const char* name);
    void refresh();
    void stepScrollAndVis();     // tick timer 50 ms: gulir judul (textbox.cc) + peak vis (vis.cc)
    void openMenu();             // menu utama (menu button / klik kanan umum)
    void openMenuAt(const QPoint& globalPos);
    void openPlaybackMenu(const QPoint& globalPos);  // klik kanan transport (UI_MENU_PLAYBACK)
    void onSeekTick();  // tahan REW/FWD: geser cepat setelah ambang Audacious
    void activateHit(Hit hit);     // aksi tombol saat dilepas (on_release Audacious)
    void openFilesDialog();        // eject: pilih berkas -> playQueue (bukan live)
    void openUrlDialog();
    void toggleRemainingTime();
    // Teks terkunci di baris judul selama drag/status (mainwin_lock_info_text).
    void setStatusText(const QString& text, int ticks = -1);
    void clearStatusText();
    int posForPosbarX(int x) const;    // 0..219 termasuk offset setengah knob
    int posForVolumeX(int x) const;    // 0..51
    int posForBalanceX(int x) const;   // 0..24
    bool isStoppedState() const;       // bukan playing/paused/from live

    PlayerController* m_player = nullptr;
    TrackLibrary* m_library = nullptr;
    WinampFrame* m_coordinator = nullptr;

    QPixmap m_main, m_titlebar, m_cbuttons, m_shufrep, m_playpaus;
    QPixmap m_nums, m_posbar, m_volume, m_balance, m_monoster, m_text;
    QVector<QRgb> m_visColors;  // warna bar dari viscolor.txt skin

    QTimer m_timer;
    qint64 m_durationMs = 0;
    int m_scrollOffset = 0;
    int m_scrollPause = 0;
    QString m_title;
    QString m_artist;
    QString m_radioTitle;   // info radio yang sedang diputar (dari MainWindow)
    QString m_radioSecond;
    bool m_alwaysOnTop = false;
    bool m_shaded = false;
    bool m_shadePressed = false;

    Hit m_pressed = Hit::None;
    Hit m_pressHit = Hit::None;  // hit saat tekan; aksi baru jalan bila lepas di hit yang sama
    bool m_seeking = false;
    int m_posPending = -1;       // posisi posbar saat digeser (seek saat lepas)
    bool m_volumeDrag = false;
    bool m_balanceDrag = false;
    int m_balancePos = 12;       // 0..24, tengah 12; disimpan, audio Qt tak punya pan
    bool m_showRemaining = false;  // klik teks waktu: tampilkan sisa waktu
    bool m_playlistShown = false;
    bool m_eqShown = false;
    int m_audioBitrateKbps = 0;
    int m_audioSampleRate = 0;
    int m_audioChannels = 0;
    float m_visData[19] = {};
    float m_visPeak[19] = {};
    float m_visPeakSpeed[19] = {};
    QString m_statusText;
    int m_statusTicks = 0;       // sisa tick 50 ms teks status terkunci
    int m_wheelRemX = 0;
    int m_wheelRemY = 0;
    bool m_sposPressed = false;    // posbar kecil sedang digeser
    int m_sposPending = -1;        // posisi posbar kecil saat digeser (1..13)
    // Tahan tombol REW/FWD (seek_press/seek_release Audacious): tekan mulai
    // timer, lepas cepat = prev/next, tahan = seek cepat.
    QTimer m_seekTimer;
    QElapsedTimer m_seekClock;
    bool m_seekActive = false;
    bool m_seekRew = false;
    bool m_seekMoved = false;      // sudah seek selama ditahan (bukan klik)
    int m_seekStartPos = 0;        // posisi slider 0..219 saat tekan
};
