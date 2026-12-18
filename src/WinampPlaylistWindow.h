#pragma once

#include <QColor>
#include <QFont>
#include <QPixmap>
#include <QSet>
#include <QPoint>
#include <QStringList>
#include <QTimer>
#include <QVector>
#include <QWidget>

#include <functional>
#include <utility>

class PlayerController;
class TrackLibrary;
class WinampFrame;
struct RadioStation;

// Jendela Playlist Editor bergaya Winamp Classic (sprite pledit.png).
// Isinya sama dengan antrean putar bMusic: data diambil dari PlayerController,
// jadi playlist di sini dan daftar lagu di jendela utama selalu sama.
class WinampPlaylistWindow : public QWidget {
    Q_OBJECT
public:
    WinampPlaylistWindow(PlayerController* player, TrackLibrary* library, QWidget* parent = nullptr);

    void refresh();
    // Host geser/docking (WinampFrame): geser titlebar melepas panel ini
    // dari host menjadi jendela sendiri (atau menggesernya bila sudah
    // terpisah); jatuhkan di tepi kanan pemutar untuk menempel lagi.
    void setCoordinator(WinampFrame* frame) { m_coordinator = frame; }
    // Sumber daftar saat antrean putar masih kosong: daftar lagu yang sedang
    // tampil di jendela bMusic, supaya kedua mode menampilkan isi yang sama.
    void setQueueProvider(std::function<QStringList()> provider);
    // Semua stasiun radio bMusic: bawaan (builtin), favorit, dan stasiun
    // yang ditambahkan pengguna. Ditampilkan sebagai daftar tersendiri
    // (hanya baris radio) yang bergantian dengan daftar MP3, bukan digabung
    // dalam satu daftar dan bukan submenu menu.
    void setRadioProvider(std::function<QVector<RadioStation>()> provider);
    // Putar stasiun dari baris radio di daftar (lewat MainWindow::startRadio).
    void setRadioPlayHandler(std::function<void(const RadioStation&)> handler);
    // Buka dialog Browse Radio (lewat MainWindow ke RadioView).
    void setRadioBrowseHandler(std::function<void()> handler);
    void setShaded(bool shaded);
    bool isShaded() const { return m_shaded; }

protected:
    void paintEvent(QPaintEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dragMoveEvent(QDragMoveEvent* e) override;
    void dropEvent(QDropEvent* e) override;
    void leaveEvent(QEvent* e) override;

private:
    void rebuildRows();
    void setView(int view);     // 0 = MP3 saja, 1 = radio saja; daftar diganti, tidak digabung
    void clampScroll();
    QString rowLabel(const QString& path, int index) const;
    QString rowDurationText(int row) const;  // durasi baris "m:ss", kosong bila tidak ada
    QString shadedInfoText() const;          // sinfo shade: judul + " (durasi)"
    void advanceSinfo();                     // gulir teks sinfo saat shade
    int rowAt(const QPoint& pt) const;
    // Tombol baris bawah dan transport (seperti skins-qt/playlistwin.cc).
    void addFiles();
    void removeSelected();
    void toggleSelectAll();
    void openMiscMenu();
    void openLoadListMenu();
    void scrollToNowPlaying();  // tampilkan daftar yang sedang diputar (MP3/radio) dan geser ke barisnya
    void showRadioView();       // tampilkan daftar radio saja (tanpa MP3)
    void showFilesView();       // tampilkan daftar MP3 saja (tanpa radio)
    void exportPlaylist();
    void importPlaylist();
    void sortQueue(int mode);       // 0 judul, 1 artis, 2 nama file
    void playFileDialog();
    // Ukuran jendela variabel (resize Audacious): lebar/tinggi mengikuti
    // m_w/m_h, snap 25x29, minimum 275x116. Rect tombol = fungsi ukuran.
    int listW() const { return m_w - 31; }
    int listH() const { return m_h - 58; }
    int sbX() const { return m_w - 15; }
    QRect closeRect() const { return QRect(m_w - 11, 3, 9, 9); }
    QRect shadeRect() const { return QRect(m_w - 21, 3, 9, 9); }
    QRect addRect() const { return QRect(12, m_h - 29, 25, 18); }
    QRect subRect() const { return QRect(40, m_h - 29, 25, 18); }
    QRect selRect() const { return QRect(68, m_h - 29, 25, 18); }
    QRect miscRect() const { return QRect(100, m_h - 29, 25, 18); }
    QRect listRect() const { return QRect(m_w - 46, m_h - 29, 23, 18); }
    QRect prevRect() const { return QRect(m_w - 144, m_h - 16, 8, 7); }
    QRect playRect() const { return QRect(m_w - 138, m_h - 16, 10, 7); }
    QRect pauseRect() const { return QRect(m_w - 128, m_h - 16, 10, 7); }
    QRect stopRect() const { return QRect(m_w - 118, m_h - 16, 9, 7); }
    QRect nextRect() const { return QRect(m_w - 109, m_h - 16, 8, 7); }
    QRect ejectRect() const { return QRect(m_w - 100, m_h - 16, 9, 7); }
    QRect scrollUpRect() const { return QRect(m_w - 14, m_h - 35, 8, 5); }
    QRect scrollDownRect() const { return QRect(m_w - 14, m_h - 30, 8, 5); }
    QRect resizeHandleRect() const {
        return m_shaded ? QRect(m_w - 31, 0, 9, 14) : QRect(m_w - 20, m_h - 20, 20, 20);
    }
    void applyPlaylistSize(int w, int h);  // snap 25/29 + resize jendela (playlistwin_resize)
    void clampFocusRow();
    void ensureFocusVisible();
    void moveSelectedRows(int delta);  // Alt+panah: pindah baris terpilih (MP3 saja)
    void openRowContextMenu(const QPoint& globalPos, int row);  // klik kanan baris (UI_MENU_PLAYLIST_CONTEXT)
    void openSearchDialog();                                   // Search and Select (Ctrl+F)
    void selectRangeTo(int row);                               // Shift: rentang dari anchor
    bool moveSelectedToRow(int target);                        // drag mouse: pindah blok ke baris target
    void showRowInfo(int row);                                 // dialog info lagu baris
    QString rowMatchesText(int row) const;                     // teks pencarian baris (judul/artis/album/berkas)

    PlayerController* m_player = nullptr;
    TrackLibrary* m_library = nullptr;
    WinampFrame* m_coordinator = nullptr;
    std::function<QStringList()> m_provider;
    std::function<QVector<RadioStation>()> m_radioProvider;
    std::function<void(const RadioStation&)> m_radioPlayHandler;
    std::function<void()> m_radioBrowseHandler;

    QPixmap m_pledit;
    QPixmap m_text;  // font bitmap skin untuk sinfo shade dan teks bawah
    QFont m_font;  // Sans Bold 8 pt, sama dengan Audacious skins-qt
    int m_rowHeight = 11;

    QTimer m_timer;
    QTimer m_sinfoTimer;  // gulir sinfo bitmap saat playlist shade
    int m_sinfoOffset = 0;
    QStringList m_paths;  // antrean MP3 yang sedang diputar (sama dengan bMusic)
    QVector<RadioStation> m_radioRows;  // semua stasiun radio (daftar tersendiri)
    QStringList m_labels; // teks baris tampilan aktif: hanya berkas atau hanya radio
    int m_view = 0;       // 0 = daftar MP3, 1 = daftar radio (bergantian, tidak digabung)
    int m_nowFileIndex = -1;   // indeks berkas yang sedang diputar di m_paths
    int m_nowRadioIndex = -1;  // indeks stasiun yang sedang diputar di m_radioRows
    QString m_nowRadioUrl;  // streamUrl stasiun yang sedang diputar, -1 bila bukan radio
    int m_current = -1;
    QSet<int> m_selectedRows;
    int m_first = 0;

    // Warna dari pledit.txt skin Refugee.
    QColor m_normalColor{0x24, 0x99, 0xFF};
    QColor m_bgColor{0x0A, 0x12, 0x0A};
    QColor m_selColor{0x0A, 0x12, 0x4A};
    QColor m_curColor{0xFF, 0xEE, 0xFF};

    bool m_sbDrag = false;
    bool m_shaded = false;
    bool m_shadePressed = false;
    bool m_closePressed = false;
    bool m_showRemaining = false;  // klik teks waktu bawah: tampilkan sisa waktu
    int m_w = 275;                 // lebar jendela logis (resize Audacious)
    int m_h = 232;                 // tinggi jendela logis (abaikan saat shade)
    int m_focusRow = -1;           // baris fokus keyboard (PlaylistWidget)
    int m_anchorRow = -1;          // titik awal pilihan rentang Shift
    bool m_resizing = false;
    int m_resizeBaseW = 275;
    int m_resizeBaseH = 232;
    QPoint m_resizeStart;          // posisi global saat pegangan ditekan
    // Drag mouse baris (playlist-widget.cc Audacious): SelectDrag mengubah
    // pilihan saat bergerak; MoveDrag memindah baris terpilih saat lepas.
    enum class DragMode { None, SelectDrag, MoveDrag };
    DragMode m_dragMode = DragMode::None;
    int m_dragStartRow = -1;
    int m_dragLastRow = -1;        // baris terakhir dimasuki (toggle Ctrl saat drag)
    int m_hoverRow = -1;
    QPoint m_hoverPos;
    QTimer m_hoverTimer;           // jeda filepopup Audacious sebelum tooltip info
};
