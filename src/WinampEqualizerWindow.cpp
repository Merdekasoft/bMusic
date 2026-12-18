#include "WinampEqualizerWindow.h"

#include "Theme.h"
#include "WinampFrame.h"

#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QSettings>
#include <QTextStream>

#include <cmath>
#include <cstring>

namespace {
constexpr int kW = 275;
constexpr int kH = 116;
constexpr int kTitleH = 14;
constexpr int kSliderY = 38;
constexpr int kSliderH = 63;

const QRect kCloseRect(264, 3, 9, 9);
const QRect kShadeRect(254, 3, 9, 9);
const QRect kOnRect(14, 18, 25, 12);
const QRect kAutoRect(39, 18, 33, 12);
const QRect kPresetsRect(217, 18, 44, 12);
const QRect kGraphRect(86, 17, 113, 19);

const QColor kCurve(36, 153, 255);

// Preset Winamp 2.x (dB untuk 31Hz..16kHz), dipakai tombol PRESETS.
struct Preset {
    const char* name;
    int gain[10];
};
const Preset kPresets[] = {
    {"Flat", {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {"Rock", {6, 4, 2, 0, -1, -1, 0, 2, 4, 5}},
    {"Pop", {-1, 2, 4, 5, 3, 1, -1, -1, 1, 2}},
    {"Jazz", {4, 3, 1, 2, 3, 2, 1, 2, 3, 4}},
    {"Classical", {4, 3, 2, 0, -1, -1, 0, 2, 3, 4}},
    {"Bass Boost", {8, 7, 5, 2, 0, 0, 0, 0, 0, 0}},
    {"Treble Boost", {0, 0, 0, 0, 0, 1, 2, 4, 6, 8}},
    {"Dance", {6, 5, 2, 0, 0, -1, 1, 3, 5, 6}},
    {"Techno", {6, 4, 1, -1, -2, -1, 1, 3, 5, 6}},
};
}  // namespace

WinampEqualizerWindow::WinampEqualizerWindow(QWidget* parent)
    // Pola persis Window WINDOW_EQ di Audacious skins-qt (window.cc):
    // Qt::Dialog + Frameless, tanpa parent. Tipe Dialog membuat jendela ini
    // tidak muncul sendiri di task manager; hanya pemutar yang muncul.
    : QWidget(parent) {
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setWindowTitle(tr("Equalizer"));
    setWindowRole(QStringLiteral("equalizer"));
    setObjectName(QStringLiteral("winampEqualizerWindow"));
    setFixedWidth(kW);
    setFixedHeight(kH);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    m_eqmain.load(QStringLiteral(":/winamp-refugee/eqmain.png"));
    m_eqex.load(QStringLiteral(":/winamp-refugee/eq_ex.png"));
    for (int& p : m_pos) p = 25;  // 0 dB
    loadSettings();
}

void WinampEqualizerWindow::loadSettings() {
    QSettings s;
    m_shaded = s.value(QStringLiteral("winampEq/shaded"), false).toBool() && !m_eqex.isNull();
    setFixedHeight(m_shaded ? kTitleH : kH);
    m_on = s.value(QStringLiteral("winampEq/on"), true).toBool();
    m_auto = s.value(QStringLiteral("winampEq/auto"), false).toBool();
    m_pos[0] = qBound(0, s.value(QStringLiteral("winampEq/preamp"), 25).toInt(), 50);
    for (int i = 0; i < 10; ++i) {
        m_pos[i + 1] = qBound(0, s.value(QStringLiteral("winampEq/band%1").arg(i), 25).toInt(), 50);
    }
    update();
}

void WinampEqualizerWindow::saveSettings() const {
    QSettings s;
    s.setValue(QStringLiteral("winampEq/shaded"), m_shaded);
    s.setValue(QStringLiteral("winampEq/on"), m_on);
    s.setValue(QStringLiteral("winampEq/auto"), m_auto);
    s.setValue(QStringLiteral("winampEq/preamp"), m_pos[0]);
    for (int i = 0; i < 10; ++i) s.setValue(QStringLiteral("winampEq/band%1").arg(i), m_pos[i + 1]);
}

QRect WinampEqualizerWindow::sliderRect(int index) const {
    if (index < 0) return QRect(21, kSliderY, 14, kSliderH);
    return QRect(78 + 18 * index, kSliderY, 14, kSliderH);
}

void WinampEqualizerWindow::setShaded(bool shaded) {
    // Pola Audacious skins-qt (view_apply_equalizer_shaded): tinggi 14 px,
    // titlebar dari eq_ex.png (0,0 fokus / 0,15 tidak), tombol shade dari
    // eq_ex (254,3) normal dan (254,47) ditekan, close di (264,3).
    if (shaded && m_eqex.isNull()) shaded = false;
    if (m_shaded == shaded) return;
    m_shaded = shaded;
    setFixedHeight(m_shaded ? kTitleH : kH);
    saveSettings();
    update();
}

void WinampEqualizerWindow::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    if (m_shaded) {
        // Titlebar shade: eq_ex.png baris fokus (0,0) / tidak fokus (0,15),
        // lalu tombol shade dan close dari eq_ex seperti equalizer.cc.
        if (!m_eqex.isNull()) {
            const int y = isActiveWindow() ? 0 : 15;
            p.drawPixmap(QRect(0, 0, kW, kTitleH), m_eqex, QRect(0, y, kW, kTitleH));
            p.drawPixmap(kShadeRect, m_eqex,
                         QRect(254, m_pressed == Hit::Shade ? 47 : 3, 9, 9));
            p.drawPixmap(kCloseRect, m_eqex,
                         QRect(264, m_pressed == Hit::Close ? 21 : 3, 9, 9));
        }
        return;
    }
    if (m_eqmain.isNull()) return;

    // Latar + titlebar (fokus).
    p.drawPixmap(QRect(0, 0, kW, kH), m_eqmain, QRect(0, 0, kW, kH));
    p.drawPixmap(QRect(0, 0, kW, kTitleH), m_eqmain, QRect(0, 134, kW, kTitleH));
    p.drawPixmap(kShadeRect, m_eqmain, QRect(254, 137, 9, 9));

    // Tombol ON: nonaktif / aktif, dengan versi ditekan.
    auto button = [&](QRect dst, QPoint normal, QPoint down, QPoint active, QPoint activeDown, bool on,
                      bool down2) {
        const QPoint src = on ? (down2 ? activeDown : active) : (down2 ? down : normal);
        p.drawPixmap(dst, m_eqmain, QRect(src.x(), src.y(), dst.width(), dst.height()));
    };
    button(kOnRect, {10, 119}, {128, 119}, {69, 119}, {187, 119}, m_on, m_pressed == Hit::On);
    button(kAutoRect, {35, 119}, {153, 119}, {94, 119}, {212, 119}, m_auto, m_pressed == Hit::Auto);
    button(kPresetsRect, {224, 164}, {224, 176}, {224, 164}, {224, 176}, false, m_pressed == Hit::Presets);
    button(kCloseRect, {0, 116}, {0, 125}, {0, 116}, {0, 125}, false, m_pressed == Hit::Close);

    // Grafik: latar + garis preamp + kurva band. Kurva adalah spline kubik
    // natural atas 10 titik band seperti EqGraph Audacious (eq-graph.cc),
    // bukan garis lurus antarband.
    if (m_eqmain.height() >= 315) {
        p.drawPixmap(kGraphRect, m_eqmain, QRect(0, 294, 113, 19));
        const int preDb = (25 - m_pos[0]) * 12 / 25;
        const int preY = 9 + (preDb * 9 + 6) / 12;
        p.drawPixmap(QRect(kGraphRect.x(), kGraphRect.y() + qBound(0, preY, 18), 113, 1), m_eqmain,
                     QRect(0, 314, 113, 1));
        static const double kX[10] = {0, 11, 23, 35, 47, 59, 71, 83, 97, 109};
        double bands[10], y2[10], u[10];
        for (int i = 0; i < 10; ++i) bands[i] = (25 - m_pos[i + 1]) * 12.0 / 25.0;
        // init_spline Audacious (natural cubic spline, porting eq-graph.cc)
        y2[0] = u[0] = 0.0;
        for (int i = 1; i < 9; ++i) {
            const double sig = (kX[i] - kX[i - 1]) / (kX[i + 1] - kX[i - 1]);
            const double pp = sig * y2[i - 1] + 2.0;
            y2[i] = (sig - 1.0) / pp;
            u[i] = (((bands[i + 1] - bands[i]) / (kX[i + 1] - kX[i])) -
                    ((bands[i] - bands[i - 1]) / (kX[i] - kX[i - 1])));
            u[i] = (6.0 * u[i] / (kX[i + 1] - kX[i - 1]) - sig * u[i - 1]) / pp;
        }
        y2[9] = (0.0 - 0.0 * u[8]) / (0.0 * y2[8] + 1.0);
        for (int k = 8; k >= 0; --k) y2[k] = y2[k] * y2[k + 1] + u[k];
        auto evalSpline = [&](double x) {
            int lo = 0, hi = 9;
            while (hi - lo > 1) {
                const int mid = (lo + hi) / 2;
                if (kX[mid] > x) hi = mid; else lo = mid;
            }
            const double h = kX[hi] - kX[lo];
            const double a = (kX[hi] - x) / h;
            const double b = (x - kX[lo]) / h;
            return a * bands[lo] + b * bands[hi] +
                   ((a * a * a - a) * y2[lo] + (b * b * b - b) * y2[hi]) * h * h / 6.0;
        };
        p.setPen(kCurve);
        int prevY = 0;
        for (int i = 0; i < 109; ++i) {
            const int y = qBound(0, int(9.5 - evalSpline(i) * 9.0 / 12.0), 18);
            if (i > 0) {
                const int ymin = qMin(prevY, y);
                const int ymax = qMax(prevY, y);
                for (int yy = ymin; yy <= ymax; ++yy)
                    p.drawPoint(kGraphRect.x() + i + 2, kGraphRect.y() + yy);
            }
            prevY = y;
        }
    }

    // Slider preamp + 10 band.
    for (int i = -1; i < 10; ++i) {
        const QRect r = sliderRect(i);
        const int pos = m_pos[i + 1];
        const int frame = 27 - pos * 27 / 50;
        const QPoint src = frame < 14 ? QPoint(13 + 15 * frame, 164) : QPoint(13 + 15 * (frame - 14), 229);
        p.drawPixmap(r, m_eqmain, QRect(src.x(), src.y(), 14, 63));
        const bool down = (m_dragIndex == i);
        p.drawPixmap(QRect(r.x() + 1, r.y() + pos, 11, 11), m_eqmain,
                     QRect(0, down ? 176 : 164, 11, 11));
    }
}

WinampEqualizerWindow::Hit WinampEqualizerWindow::hitTest(const QPoint& pt, int* index) const {
    if (index) *index = -2;
    if (kCloseRect.contains(pt)) return Hit::Close;
    if (kShadeRect.contains(pt)) return Hit::Shade;
    if (pt.y() < kTitleH) return Hit::Titlebar;
    if (m_shaded) return Hit::None;
    if (kOnRect.contains(pt)) return Hit::On;
    if (kAutoRect.contains(pt)) return Hit::Auto;
    if (kPresetsRect.contains(pt)) return Hit::Presets;
    for (int i = -1; i < 10; ++i) {
        if (sliderRect(i).contains(pt)) {
            if (index) *index = i;
            return i < 0 ? Hit::Preamp : Hit::Band0;
        }
    }
    return Hit::None;
}

void WinampEqualizerWindow::setSliderFromY(int index, int y) {
    if (index < -1 || index > 9) return;
    const int pos = qBound(0, y - kSliderY - 5, 50);
    if (pos == 24 || pos == 26) {
        m_pos[index + 1] = 25;
    } else {
        m_pos[index + 1] = pos;
    }
    update();
}

void WinampEqualizerWindow::mousePressEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(e);
        return;
    }
    const QPoint pt = e->pos();
    int index = -2;
    const Hit hit = hitTest(pt, &index);
    m_pressed = hit;
    switch (hit) {
        case Hit::Titlebar:
        case Hit::None: {
            // Pola Audacious skins-qt: tekan kiri pada latar mulai geser,
            // dilakukan WinampFrame (dock_move_start).
            if (m_coordinator)
                m_coordinator->beginWindowDrag(this, e->globalPosition().toPoint());
            break;
        }
        case Hit::Close:
            hide();
            break;
        case Hit::Shade:
            setShaded(!m_shaded);
            break;
        case Hit::On:
            m_on = !m_on;
            saveSettings();
            break;
        case Hit::Auto:
            m_auto = !m_auto;
            saveSettings();
            break;
        case Hit::Presets:
            openPresets();
            break;
        case Hit::Preamp:
        case Hit::Band0:
            m_dragIndex = index;
            setSliderFromY(index, pt.y());
            break;
        default:
            break;
    }
    update();
}

void WinampEqualizerWindow::mouseDoubleClickEvent(QMouseEvent* e) {
    // Pola Audacious (MainWindow::button_press): klik ganda titlebar = shade.
    if (e->button() == Qt::LeftButton && e->pos().y() < kTitleH) {
        setShaded(!m_shaded);
        return;
    }
    QWidget::mouseDoubleClickEvent(e);
}

void WinampEqualizerWindow::mouseMoveEvent(QMouseEvent* e) {
    if (m_dragIndex >= -1) setSliderFromY(m_dragIndex, e->pos().y());
}

void WinampEqualizerWindow::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) {
        QWidget::mouseReleaseEvent(e);
        return;
    }
    if (m_dragIndex >= -1) {
        setSliderFromY(m_dragIndex, e->pos().y());
        saveSettings();
    }
    m_dragIndex = -2;
    m_pressed = Hit::None;
    update();
}

namespace {
// Konversi nilai biner Winamp .eqf (0..63) <-> dB, porting equalizer-preset.cc
// Audacious: 31 berarti tepat 0 dB.
double decodeWinampVal(int val) {
    if (val == 31) return 0.0;
    return (31.5 - val) * (12.0 / 31.5);
}
int encodeWinampVal(double db) {
    if (db == 0.0) return 31;
    return qBound(0, int(std::lround(31.5 - db * (31.5 / 12.0))), 63);
}
int dbToPos(double db) { return qBound(0, int(std::lround(25.0 - db * 25.0 / 12.0)), 50); }
double posToDb(int pos) { return (25 - pos) * 12.0 / 25.0; }

struct WinampPreset {
    QString name;
    int pos[11] = {};  // preamp + 10 band
};

bool readWinampLibrary(const QString& path, QVector<WinampPreset>* out) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray header = f.read(31);
    if (header.size() != 31 || !header.startsWith("Winamp EQ library file v1.1")) return false;
    while (true) {
        const QByteArray name = f.read(180);
        if (name.size() != 180 || name.at(0) == '\0') break;
        if (f.seek(f.pos() + 77) == false) break;
        const QByteArray bands = f.read(11);
        if (bands.size() != 11) break;
        WinampPreset preset;
        preset.name = QString::fromLatin1(name.constData(), name.indexOf('\0'));
        if (preset.name.isEmpty()) preset.name = QString::fromLatin1(name.constData()).trimmed();
        unsigned char b[11];
        for (int i = 0; i < 11; ++i) b[i] = static_cast<unsigned char>(bands.at(i));
        for (int i = 0; i < 10; ++i) preset.pos[i + 1] = dbToPos(decodeWinampVal(b[i]));
        preset.pos[0] = dbToPos(decodeWinampVal(b[10]));
        out->append(preset);
    }
    return true;
}

bool writeWinampPreset(const QString& path, const QString& name, const int pos[11]) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    const char header[] = "Winamp EQ library file v1.1\x1a!--";
    f.write(header, 31);
    QByteArray nameBytes(257, '\0');
    const QByteArray utf8 = name.toLatin1();
    const int nameLen = qMin(256, int(utf8.size()));
    if (nameLen > 0) std::memcpy(nameBytes.data(), utf8.constData(), nameLen);
    f.write(nameBytes);
    unsigned char bands[11];
    for (int i = 0; i < 10; ++i) bands[i] = static_cast<unsigned char>(encodeWinampVal(posToDb(pos[i + 1])));
    bands[10] = static_cast<unsigned char>(encodeWinampVal(posToDb(pos[0])));
    f.write(reinterpret_cast<const char*>(bands), 11);
    return true;
}
}  // namespace

void WinampEqualizerWindow::applyPresetPos(const int pos[11]) {
    for (int i = 0; i < 11; ++i) m_pos[i] = qBound(0, pos[i], 50);
    saveSettings();
    update();
}

void WinampEqualizerWindow::loadPresetFile() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Load Equalizer Preset"), QString(),
        tr("EQ preset files (*.eqf);;All Files (*)"));
    if (path.isEmpty()) return;
    // Format biner Winamp (library v1.1) atau teks Audacious "[Equalizer preset]".
    QVector<WinampPreset> library;
    if (readWinampLibrary(path, &library) && !library.isEmpty()) {
        if (library.size() == 1) {
            applyPresetPos(library.first().pos);
        } else {
            QStringList names;
            for (const WinampPreset& p : library) names.append(p.name);
            bool ok = false;
            const QString chosen = QInputDialog::getItem(
                this, tr("Presets"), tr("Preset:"), names, 0, false, &ok);
            if (ok) {
                for (const WinampPreset& p : library)
                    if (p.name == chosen) { applyPresetPos(p.pos); break; }
            }
        }
        return;
    }
    QSettings ini(path, QSettings::IniFormat);
    ini.beginGroup(QStringLiteral("Equalizer preset"));
    if (!ini.contains(QStringLiteral("Preamp"))) {
        ini.endGroup();
        return;
    }
    int pos[11];
    pos[0] = dbToPos(ini.value(QStringLiteral("Preamp"), 0.0).toDouble());
    for (int i = 0; i < 10; ++i)
        pos[i + 1] = dbToPos(ini.value(QStringLiteral("Band%1").arg(i), 0.0).toDouble());
    ini.endGroup();
    applyPresetPos(pos);
}

void WinampEqualizerWindow::savePresetFile() {
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Save Equalizer Preset"), QStringLiteral("preset.eqf"),
        tr("EQ preset files (*.eqf)"));
    if (path.isEmpty()) return;
    QSettings ini(path, QSettings::IniFormat);
    ini.beginGroup(QStringLiteral("Equalizer preset"));
    ini.setValue(QStringLiteral("Preamp"), posToDb(m_pos[0]));
    for (int i = 0; i < 10; ++i)
        ini.setValue(QStringLiteral("Band%1").arg(i), posToDb(m_pos[i + 1]));
    ini.endGroup();
    ini.sync();
}

void WinampEqualizerWindow::importWinampLibrary() { loadPresetFile(); }

void WinampEqualizerWindow::exportWinampPreset() {
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Export Preset"), QStringLiteral("preset.eqf"),
        tr("EQ files (*.eqf)"));
    if (path.isEmpty()) return;
    const QString name = QFileInfo(path).completeBaseName();
    writeWinampPreset(path, name.isEmpty() ? QStringLiteral("Preset") : name, m_pos);
}

void WinampEqualizerWindow::openPresets() {
    QMenu menu(this);
    for (const Preset& preset : kPresets) {
        QAction* a = menu.addAction(Theme::breezeIcon("view-media-equalizer"), QString::fromLatin1(preset.name));
        connect(a, &QAction::triggered, this, [this, preset] {
            for (int i = 0; i < 10; ++i) {
                // dB -> posisi slider (25 = 0 dB, 50 = -12 dB).
                m_pos[i + 1] = qBound(0, 25 - preset.gain[i] * 25 / 12, 50);
            }
            saveSettings();
            update();
        });
    }
    menu.addSeparator();
    QAction* reset = menu.addAction(Theme::breezeIcon("view-refresh"), tr("Reset (0 dB)"));
    connect(reset, &QAction::triggered, this, [this] {
        for (int& p : m_pos) p = 25;
        saveSettings();
        update();
    });
    menu.addSeparator();
    QAction* loadAct = menu.addAction(Theme::breezeIcon("document-open"), tr("Load Preset File..."));
    QAction* saveAct = menu.addAction(Theme::breezeIcon("document-save"), tr("Save Preset File..."));
    QAction* importAct = menu.addAction(Theme::breezeIcon("document-import"), tr("Import EQ Library..."));
    QAction* exportAct = menu.addAction(Theme::breezeIcon("document-export"), tr("Export Preset..."));
    connect(loadAct, &QAction::triggered, this, [this] { loadPresetFile(); });
    connect(saveAct, &QAction::triggered, this, [this] { savePresetFile(); });
    connect(importAct, &QAction::triggered, this, [this] { importWinampLibrary(); });
    connect(exportAct, &QAction::triggered, this, [this] { exportWinampPreset(); });
    menu.exec(mapToGlobal(QPoint(kPresetsRect.x(), kPresetsRect.bottom() + 1)));
}
