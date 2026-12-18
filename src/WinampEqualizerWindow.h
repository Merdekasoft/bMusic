#pragma once

#include <QPixmap>
#include <QPoint>
#include <QWidget>

class WinampFrame;
class QMouseEvent;
class QPaintEvent;
class QMenu;

// Jendela Equalizer bergaya Winamp Classic (sprite eqmain.png), seperti jendela
// equalizer Audacious: preamp + 10 band, tombol ON/AUTO/PRESETS.
// Catatan: Qt Multimedia tidak punya filter audio, jadi nilai di sini hanya
// tampilan/pengaturan yang disimpan; suara tidak diubah.
class WinampEqualizerWindow : public QWidget {
    Q_OBJECT
public:
    explicit WinampEqualizerWindow(QWidget* parent = nullptr);

    void loadSettings();
    // Host geser/docking (WinampFrame): geser titlebar/latar melepas panel
    // ini dari host menjadi jendela sendiri (atau menggesernya bila sudah
    // terpisah); jatuhkan tepat di bawah pemutar untuk menempel lagi.
    void setCoordinator(WinampFrame* frame) { m_coordinator = frame; }
    void saveSettings() const;
    void setShaded(bool shaded);
    bool isShaded() const { return m_shaded; }

protected:
    void paintEvent(QPaintEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;

private:
    enum class Hit { None, Titlebar, Close, Shade, On, Auto, Presets, Preamp, Band0 };

    Hit hitTest(const QPoint& pt, int* index = nullptr) const;
    QRect sliderRect(int index) const;  // index -1 = preamp, 0..9 = band
    void setSliderFromY(int index, int y);
    void openPresets();
    void applyPresetPos(const int pos[11]);             // preamp + 10 band (0..50)
    void loadPresetFile();                              // .eqf teks Audacious / biner Winamp
    void savePresetFile();                              // .eqf teks Audacious
    void importWinampLibrary();                         // pustaka biner Winamp v1.1 -> pilih preset
    void exportWinampPreset();                          // satu preset -> .eqf biner Winamp

    WinampFrame* m_coordinator = nullptr;
    QPixmap m_eqmain;
    QPixmap m_eqex;
    bool m_shaded = false;
    int m_pos[11] = {};  // 0 preamp, 1..10 band; 0..50 (25 = 0 dB)
    bool m_on = true;
    bool m_auto = false;
    Hit m_pressed = Hit::None;
    int m_dragIndex = -2;  // -2 = tidak menyeret slider
};
