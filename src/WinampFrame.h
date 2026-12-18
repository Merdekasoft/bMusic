#pragma once

#include <QElapsedTimer>
#include <QPoint>
#include <QStringList>
#include <QTimer>
#include <QVector>
#include <QWidget>

#include <functional>

class PlayerController;
class TrackLibrary;
struct RadioStation;
class WinampWindow;
class WinampPlaylistWindow;
class WinampEqualizerWindow;

// Mode Winamp: SATU jendela host tingkat atas yang memiliki pemutar,
// playlist, dan equalizer sebagai widget anak. Karena hanya satu jendela,
// task manager/dock hanya menampilkan satu entri, dan compositor tidak
// perlu dilibatkan untuk memindahkan panel.
//
// Tata letak di dalam host (koordinat lokal, pemutar selalu di 0,0):
//  - playlist menempel di kanan pemutar (pw, 0);
//  - equalizer menempel di bawah pemutar (0, ph).
// Panel bisa dilepas: digeser dengan mouse ke posisi bebas di dalam host.
// Host membesar mengikuti gabungan semua panel, dengan mask = gabungan
// persegi panel, sehingga daerah kosong di antara panel tembus pandang dan
// klik di sana diteruskan ke desktop. Panel yang dilepas menempel lagi bila
// dilepas dekat slotnya (toleransi 10 px) atau dijatuhkan di atas pemutar.
// Pemutar adalah header: menggesernya menggeser seluruh susunan.
class WinampFrame : public QWidget {
    Q_OBJECT
public:
    WinampFrame(PlayerController* player, TrackLibrary* library, QWidget* parent = nullptr);
    ~WinampFrame() override;

    bool isWinampVisible() const;
    void showWinamp(const QPoint& anchorBottomRight);
    void hideWinamp();
    QWidget* playerWindow() const;
    // Mulai geser (dipanggil panel saat titlebar/tepi kosongnya ditekan).
    bool beginWindowDrag(QWidget* dragged, const QPoint& globalPos);
    // Daftar lagu pengganti saat antrean putar kosong (sama dengan mode bMusic).
    void setQueueProvider(std::function<QStringList()> provider);
    // Daftar semua stasiun radio bMusic (bawaan, favorit, dan kustom) sebagai
    // baris daftar playlist, bukan submenu menu LOAD LIST.
    void setRadioProvider(std::function<QVector<RadioStation>()> provider);
    // Putar stasiun dari baris radio di daftar (lewat MainWindow::startRadio).
    void setRadioPlayHandler(std::function<void(const RadioStation&)> handler);
    // Buka dialog Browse Radio (lewat MainWindow ke RadioView).
    void setRadioBrowseHandler(std::function<void()> handler);
    // Info radio untuk LCD pemutar Winamp (baris judul dan baris kedua).
    void setRadioInfo(const QString& title, const QString& second);
    void togglePlaylist();
    void toggleEqualizer();
    // Transparansi jendela host 10..100 (%); 100 = sepenuhnya buram.
    int windowOpacityPercent() const { return m_opacityPercent; }
    void setWindowOpacityPercent(int percent);
    // Dipanggil WinampWindow saat tinggi berubah (shade/unshade).
    void playerHeightChanged();

signals:
    void switchToMain();   // tombol close/menu: kembali ke jendela bMusic

protected:
    bool eventFilter(QObject* obj, QEvent* e) override;
    void paintEvent(QPaintEvent* e) override;

private:
    enum class DragTarget { None, Host, Panel };
    QPoint slotFor(QWidget* panel) const;      // posisi rapat panel (lokal)
    QPoint panelPos(QWidget* panel) const;     // posisi panel sekarang (lokal)
    QPoint* storedPos(QWidget* panel);         // posisi bebas panel terlepas
    void placePanel(QWidget* panel, const QPoint& pos);
    void relayout();                           // posisi panel + ukuran/mask host
    void attachPanel(QWidget* panel);
    void detachPanel(QWidget* panel);
    bool tryReattach(QWidget* panel);          // lepas dekat slot -> menempel lagi
    void applyPanelVisibility(QWidget* panel, bool shown);
    void savePositions() const;
    bool panelDetached(QWidget* panel) const;

    void dockMoveHost(const QPoint& globalPos);   // X11: geser host manual
    void moveDraggedPanel(const QPoint& globalPos);
    void pollDrag();                              // jaga akhir drag bila release hilang
    void endDrag();

    WinampWindow* m_playerWin = nullptr;
    WinampPlaylistWindow* m_playlistWin = nullptr;
    WinampEqualizerWindow* m_eqWin = nullptr;

    bool m_playlistShown = true;
    bool m_eqShown = true;
    bool m_playlistDetached = false;
    bool m_eqDetached = false;
    QPoint m_playlistPos;   // posisi bebas playlist di dalam host
    QPoint m_eqPos;         // posisi bebas equalizer di dalam host
    int m_opacityPercent = 100;
    bool m_blockSync = false;  // abaikan event Hide panel saat frame sendiri mengubahnya

    DragTarget m_dragTarget = DragTarget::None;
    QWidget* m_dragPanel = nullptr;  // panel yang sedang digeser
    bool m_manualMoving = false;     // false di Wayland saat host digeser compositor
    bool m_dragArmed = false;        // panel baru lepas setelah mouse bergerak
    QPoint m_lastMouse;
    QPoint m_dragPress;     // posisi global saat tombol ditekan
    QPoint m_dragBasePos;   // posisi lokal panel saat tombol ditekan
    QElapsedTimer m_dragClock;
    QTimer m_pollTimer;              // tutup drag bila tombol sudah lepas
};
