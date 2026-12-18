#pragma once

#include <QAbstractButton>
#include <QColor>
#include <QDialog>
#include <QFrame>
#include <QGraphicsEffect>
#include <QHeaderView>
#include <QMargins>
#include <QIcon>
#include <QImage>
#include <QLabel>
#include <QSlider>
#include <QStyledItemDelegate>
#include <QTableView>
#include <QTimer>

#include "Glyphs.h"
#include "Track.h"

class QHideEvent;
class QPainter;
class QPaintEvent;
class QPixmap;
class QSize;
class QWidget;

// Potong gambar menjadi persegi bersudut membulat (anti-alias, center-crop,
// hairline border) pada resolusi device (dpr). Dipakai grid Album, grid Radio,
// LCD, dan daftar lagu agar sudut selalu halus & seragam.
QPixmap createRoundedPixmap(const QPixmap& src, QSize size, qreal radius, qreal dpr);

// State animasi equalizer yang dibagi bersama (LCD pojok kanan atas + cover radio),
// agar kedua mini-equalizer bergerak sinkron dari satu timer yang sama.
void eqRegisterWidget(QWidget* w);
void eqUnregisterWidget(QWidget* w);
qreal eqPhase();
const qreal* eqLevels();
class QPoint;
class QShowEvent;
class QStackedLayout;
class QVBoxLayout;

// Peran data untuk item sidebar.
namespace SidebarRole {
enum { Section = Qt::UserRole + 1, Column, Descending, PresetMode, GroupValue };
}

// Satu efek untuk sudut membulat antialiased + shadow lembut. Menggantikan mask QRegion
// (1 bit) yang membuat tepi bergerigi; dua efek bertingkat tidak didukung Qt.
class RoundedShadowEffect : public QGraphicsEffect {
public:
    explicit RoundedShadowEffect(QWidget* parent = nullptr) : QGraphicsEffect(parent) {}
    void setRadius(qreal radius) { m_radius = radius; update(); }
    void setInsets(const QMargins& insets) { m_insets = insets; update(); }
    void setShadow(const QColor& color, const QPoint& offset) {
        m_shadowColor = color;
        m_shadowOffset = offset;
        update();
    }

protected:
    void draw(QPainter* painter) override;

private:
    qreal m_radius = 10.0;
    QMargins m_insets;
    QColor m_shadowColor{0, 0, 0, 90};
    QPoint m_shadowOffset{0, 3};
};

// Frame utama jendela (pola BeeRAR): latar solid di dalam frame; sudut membulat
// dan pemotongan area luar dilakukan RoundedShadowEffect pada host transparan.
class AppFrame : public QWidget {
public:
    explicit AppFrame(QWidget* parent = nullptr);
    void setBackground(const QColor& top, const QColor& bottom, const QColor& toolbarBottom,
                       const QColor& statusTop);

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QColor m_top = QColor(0xec, 0xec, 0xec);
    QColor m_mid = QColor(0xec, 0xec, 0xec);
    QColor m_toolbarBottomBand = QColor(0xec, 0xec, 0xec);
    QColor m_statusTop = QColor(0xec, 0xec, 0xec);
    QColor m_border = QColor(0xd0, 0xd0, 0xd0);
};

// Tombol datar bergambar vektor (transport, acak, ulangi, volume).
class IconButton : public QAbstractButton {
    Q_OBJECT
public:
    IconButton(Glyph glyph, const QSize& size, int glyphSize, QWidget* parent = nullptr);
    void setGlyph(Glyph glyph);
    Glyph glyph() const { return m_glyph; }
    void setColors(const QColor& normal, const QColor& hover, const QColor& pressed = QColor(),
                   const QColor& disabled = QColor());
    // Gambar latar lingkaran (light theme) di belakang glyph.
    void setCircle(bool on);

protected:
    void paintEvent(QPaintEvent*) override;
    void enterEvent(QEnterEvent* e) override;
    void leaveEvent(QEvent* e) override;

private:
    Glyph m_glyph;
    int m_glyphSize;
    bool m_hover = false;
    QColor m_normal;
    QColor m_hoverColor;
    QColor m_pressedColor;
    QColor m_disabledColor;
    bool m_circle = false;
};

// Tombol jendela kecil yang menyatu di toolbar (bukan title bar terpisah).
class WindowButton : public QAbstractButton {
    Q_OBJECT
public:
    WindowButton(Glyph glyph, QWidget* parent = nullptr);
    void setGlyph(Glyph glyph);

protected:
    void paintEvent(QPaintEvent*) override;
    void enterEvent(QEnterEvent* e) override;
    void leaveEvent(QEvent* e) override;

private:
    Glyph m_glyph;
    bool m_hover = false;
};

// Tiga tombol jendela (minimize/maximize/close) yang seragam di semua jendela dan
// dialog: bentuk, ukuran, dan warna sama dengan tombol di toolbar jendela utama.
// `target` adalah jendela yang dikendalikan; ikon maximize otomatis menjadi restore.
class WindowControls : public QWidget {
    Q_OBJECT
public:
    explicit WindowControls(QWidget* target, QWidget* parent = nullptr);
    void sync();  // segarkan ikon & tooltip sesuai status target

protected:
    bool eventFilter(QObject* obj, QEvent* e) override;

private:
    QWidget* m_target = nullptr;
    WindowButton* m_min = nullptr;
    WindowButton* m_max = nullptr;
    WindowButton* m_close = nullptr;
};

// Dialog tanpa bingkai native dengan header seragam jendela utama (judul + WindowControls).
// Isi dialog ditambahkan ke contentLayout(); judul diambil dari windowTitle().
class AppDialog : public QDialog {
    Q_OBJECT
public:
    explicit AppDialog(QWidget* parent = nullptr);
    QVBoxLayout* contentLayout() const { return m_content; }
    QSize sizeHint() const override;
    // Show the dialog and block until it closes, without marking it modal.
    // KDE Plasma dims the parent window (blur/glass effect) for modal
    // dialogs; a non-modal window avoids that dimming while exec() keeps
    // the caller waiting exactly as before.
    int execNonModal();

protected:
    bool event(QEvent* e) override;
    bool eventFilter(QObject* obj, QEvent* e) override;
    void changeEvent(QEvent* e) override;

private:
    QWidget* m_shadowHost = nullptr;
    QFrame* m_frame = nullptr;
    QFrame* m_header = nullptr;
    QLabel* m_titleLabel = nullptr;
    QVBoxLayout* m_shellLayout = nullptr;
    QVBoxLayout* m_content = nullptr;
    RoundedShadowEffect* m_shadow = nullptr;
    QPoint m_dragOffset;
    bool m_dragging = false;
};

// Slider yang langsung melompat ke posisi klik, dan bisa diseret dari mana saja.
class ClickSlider : public QSlider {
    Q_OBJECT
public:
    explicit ClickSlider(Qt::Orientation orientation, QWidget* parent = nullptr);

protected:
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;

private:
    int valueAt(int x) const;
    bool m_drag = false;
};

// Label satu baris yang memotong teks dengan "…" dan tidak memaksa lebar layout.
class ElidedLabel : public QLabel {
    Q_OBJECT
public:
    explicit ElidedLabel(QWidget* parent = nullptr);
    void setFullText(const QString& text);

signals:
    void clicked();  // klik kiri pada label (dipakai judul LCD saat mode radio)

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;

private:
    QString m_text;
    bool m_pressed = false;  // klik terkonfirmasi bila tekan+lepas pada label yang sama
};

// Slot indikator kecil di sisi kanan LCD mode radio: spinner tipis saat menyambung,
// mini equalizer 4 batang saat memutar. Digambar sendiri agar tetap ringan (QTimer 40 ms).
class LcdRadioIndicator : public QWidget {
public:
    enum class Mode { Idle, Spinner, Equalizer, Flat };

    explicit LcdRadioIndicator(QWidget* parent = nullptr);
    void setMode(Mode mode);

protected:
    void paintEvent(QPaintEvent*) override;

private:
    Mode m_mode = Mode::Idle;
    QTimer m_timer;
    qreal m_phase = 0.0;        // 0..1, dipakai rotasi spinner / gelombang equalizer
    qreal m_levels[4] = {0.2, 0.2, 0.2, 0.2};
};

// Pill kecil "● LIVE" di baris kedua LCD radio: titik merah berdenyut pelan saat memutar,
// abu-abu datar saat jeda. Ukuran tetap agar baris teks tidak bergeser.
class LcdLivePill : public QWidget {
public:
    explicit LcdLivePill(QWidget* parent = nullptr);
    void setPaused(bool paused);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent*) override;
    void showEvent(QShowEvent* e) override;
    void hideEvent(QHideEvent* e) override;

private:
    bool m_paused = false;
    QTimer m_timer;
    qreal m_phase = 0.0;  // 0..1, denyut titik LIVE
};

// Grafik garis tipis "kestabilan stream" di baris ketiga LCD radio: gelombang biru lembut
// dengan isian transparan. Bergulir selama siaran berjalan, datar saat jeda/berhenti.
class LcdStreamWave : public QWidget {
public:
    explicit LcdStreamWave(QWidget* parent = nullptr);
    void setActive(bool active);

protected:
    void paintEvent(QPaintEvent*) override;

private:
    void pushSample();

    bool m_active = false;
    QTimer m_timer;
    QList<qreal> m_samples;
    qreal m_phase = 0.0;
};

class PlayerController;

// Spektrum equalizer di sisi kanan LCD (bawah rata). Gerak memakai data
// spektrum audio asli seperti jendela Winamp: bar naik mengikuti level,
// jatuh cepat, dan titik peak turun dipercepat.
class LcdSpectrum : public QWidget {
public:
    explicit LcdSpectrum(QWidget* parent = nullptr);
    void setActive(bool active);
    void setPlayer(PlayerController* player);  // sumber level spektrum

protected:
    void paintEvent(QPaintEvent*) override;

private:
    static constexpr int kBars = 8;
    bool m_active = false;
    PlayerController* m_player = nullptr;
    QTimer m_timer;
    float m_level[kBars] = {0};  // tinggi bar 0..1
    float m_peak[kBars] = {0};   // titik peak 0..1
    float m_peakSpeed[kBars] = {0};
};

// "Layar LCD" di tengah toolbar: sampul, judul, artis — album, bilah progres, waktu.
// Mode radio memakai halaman sendiri: logo kiri, teks tengah, slot indikator kanan.
class LcdDisplay : public QFrame {
    Q_OBJECT
public:
    enum class RadioPhase { Loading, Playing, Paused, Offline };

    // Isi LCD mode radio. `meta` (kota • genre • bitrate) tampil saat siaran aktif,
    // `status` (Connecting…/Buffering…/offline) tampil saat memuat atau gagal,
    // `detail` hanya untuk tooltip (codec/bitrate lengkap dari stream).
    struct RadioLcd {
        QString title;
        QString meta;
        QString status;
        QString detail;
        RadioPhase phase = RadioPhase::Playing;
        QString elapsed;  // "HH:MM:SS" durasi dengar (dihitung MainWindow)
        QImage logo;
    };

    explicit LcdDisplay(QWidget* parent = nullptr);

    void showTrack(const Track& track, const QImage& cover);
    void showRadio(const RadioLcd& radio);
    void setRadioElapsed(const QString& text);  // perbarui timer tanpa menyentuh sisa LCD
    void setPlayer(PlayerController* player);   // sumber spektrum untuk kedua spektrum LCD
    void showIdle();
    void setDuration(qint64 ms);
    void setPosition(qint64 ms);
    void setLive(bool live);

signals:
    void seekRequested(qint64 ms);
    void titleClicked();  // klik judul/subjudul saat mode radio (buka riwayat lagu)

protected:
    void paintEvent(QPaintEvent* e) override;

private:
    void refreshTimes();
    void setArt(const QImage& cover);
    void setRadioArt(const QImage& logo);
    void stopRadioActivity();

    QStackedLayout* m_stack = nullptr;
    QLabel* m_idle = nullptr;
    QLabel* m_art = nullptr;
    ElidedLabel* m_title = nullptr;
    ElidedLabel* m_subtitle = nullptr;
    QLabel* m_elapsed = nullptr;
    QLabel* m_remaining = nullptr;
    ClickSlider* m_seek = nullptr;
    LcdSpectrum* m_spectrumL = nullptr;
    LcdSpectrum* m_spectrumR = nullptr;
    // Halaman radio: ketiga zona tetap di posisinya pada semua fase pemutaran.
    QLabel* m_radioArt = nullptr;
    ElidedLabel* m_radioTitle = nullptr;
    ElidedLabel* m_radioMeta = nullptr;
    LcdLivePill* m_radioPill = nullptr;
    QLabel* m_radioBuffer = nullptr;   // "Buffer: 100%"
    LcdStreamWave* m_radioWave = nullptr;
    QLabel* m_radioElapsed = nullptr;  // "00:15:32"
    int m_bufferPct = 100;             // progres bufer perkiraan saat memuat
    QTimer m_loadingTimer;  // garis tipis indeterminate di tepi bawah selama memuat
    QImage m_radioLogo;     // cache: hindari render ulang pixmap logo tiap update
    qreal m_loadingPhase = 0.0;
    qint64 m_duration = 0;
    bool m_live = false;
    bool m_radioLoading = false;
    bool m_radioArtReady = false;
};

// Header tabel gaya iTunes: putih-abu halus, tanda urutan segitiga kecil.
class SongHeader : public QHeaderView {
    Q_OBJECT
public:
    explicit SongHeader(Qt::Orientation orientation, QWidget* parent = nullptr);

protected:
    void paintSection(QPainter* painter, const QRect& rect, int logicalIndex) const override;
};

// Delegate daftar lagu: mengatur ikon "sedang diputar" pada baris terpilih saat jendela tidak aktif.
class SongDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    explicit SongDelegate(QObject* parent = nullptr);
    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;

protected:
    void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override;

private:
    QIcon m_dimPlaying;
    QIcon m_dimPaused;
};

// Daftar lagu; menampilkan teks petunjuk saat kosong.
class SongTable : public QTableView {
    Q_OBJECT
public:
    explicit SongTable(QWidget* parent = nullptr);
    void setEmptyText(const QString& text);

signals:
    void filesDropped(const QStringList& paths);

protected:
    void paintEvent(QPaintEvent* e) override;
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dragMoveEvent(QDragMoveEvent* e) override;
    void dropEvent(QDropEvent* e) override;

private:
    QString m_emptyText;
};


