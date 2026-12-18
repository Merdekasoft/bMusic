#include "WinampWindow.h"

#include "AudioFormats.h"
#include "PlayerController.h"
#include "Track.h"
#include "Theme.h"
#include "TrackLibrary.h"
#include "WinampFrame.h"

#include <QDragEnterEvent>
#include <QElapsedTimer>
#include <QDropEvent>
#include <QKeyEvent>
#include <QMimeData>
#include <QWheelEvent>
#include <QAction>
#include <QActionGroup>
#include <QGuiApplication>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QTextStream>
#include <QMenu>
#include <QHash>
#include <QMouseEvent>
#include <QPainter>
#include <QSettings>
#include <QUrl>

namespace {
// Geometri sprite Winamp Classic, sama dengan Audacious skins-qt/main.cc.
constexpr int kW = 275;
constexpr int kH = 116;
constexpr int kTitleH = 14;

struct ButtonRect {
    QRect rect;
    int sx;      // x sprite normal
    int sy;      // y sprite normal
    int syDown;  // y sprite saat ditekan
};

// Tombol titlebar digambar dari titlebar.png.
const ButtonRect kMenuBtn{{6, 3, 9, 9}, 0, 0, 9};
const ButtonRect kMinBtn{{244, 3, 9, 9}, 9, 0, 9};
const ButtonRect kCloseBtn{{264, 3, 9, 9}, 18, 0, 9};
// Tombol shade di titlebar.png: normal (0,18), ditekan (0,27).
const ButtonRect kShadeBtn{{254, 3, 9, 9}, 0, 18, 27};
}  // namespace

WinampWindow::WinampWindow(PlayerController* player, TrackLibrary* library, QWidget* parent)
    : QWidget(parent), m_player(player), m_library(library) {
    // Pola persis Window WINDOW_MAIN di Audacious skins-qt (window.cc):
    // Qt::Window + Frameless + WindowMinimizeButtonHint, tanpa parent.
    // Inilah satu-satunya jendela Winamp yang masuk task manager.
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowMinimizeButtonHint);
    setWindowTitle(tr("bMusic"));
    setWindowRole(QStringLiteral("mainwindow"));
    setObjectName(QStringLiteral("winampWindow"));
    setFixedWidth(kW);
    setFixedHeight(kH);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    // Keyboard/wheel/drop seperti MainWindow skins-qt Audacious. Fokus kuat
    // agar Left/Right/Space bekerja saat jendela ini aktif.
    setFocusPolicy(Qt::StrongFocus);
    setAcceptDrops(true);

    m_main = loadSprite("main");
    m_titlebar = loadSprite("titlebar");
    m_cbuttons = loadSprite("cbuttons");
    m_shufrep = loadSprite("shufrep");
    m_playpaus = loadSprite("playpaus");
    m_nums = loadSprite("nums_ex");
    m_posbar = loadSprite("posbar");
    m_volume = loadSprite("volume");
    m_balance = loadSprite("balance");
    m_monoster = loadSprite("monoster");
    m_text = winamp::fontPixmap(loadSprite("text"));

    // Warna bar spektrum dari viscolor.txt (Refugee: biru).
    QFile visFile(QStringLiteral(":/winamp-refugee/viscolor.txt"));
    if (visFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&visFile);
        while (!in.atEnd() && m_visColors.size() < 24) {
            const QString line = in.readLine().section(QLatin1Char('/'), 0, 0).trimmed();
            const QStringList parts = line.split(QLatin1Char(','));
            if (parts.size() >= 3)
                m_visColors.append(qRgb(parts.at(0).toInt(), parts.at(1).toInt(), parts.at(2).toInt()));
        }
    }

    // 50 ms: tick gulir judul (textbox.cc) + peak spektrum (vis.cc) + status.
    m_timer.setInterval(50);
    connect(&m_timer, &QTimer::timeout, this, &WinampWindow::stepScrollAndVis);
    m_timer.start();
    // Tahan REW/FWD Audacious (seek_timeout 10 Hz).
    m_seekTimer.setInterval(100);
    connect(&m_seekTimer, &QTimer::timeout, this, &WinampWindow::onSeekTick);

    if (m_player) {
        connect(m_player, &PlayerController::currentChanged, this, [this] { refresh(); });
        connect(m_player, &PlayerController::playingChanged, this, [this] { refresh(); });
        connect(m_player, &PlayerController::positionChanged, this, [this] { refresh(); });
        connect(m_player, &PlayerController::durationChanged, this, [this](qint64 ms) {
            m_durationMs = ms;
            refresh();
        });
        connect(m_player, &PlayerController::audioInfoChanged, this,
                [this](int kbps, int sampleRate, int channels) {
                    m_audioBitrateKbps = kbps;
                    m_audioSampleRate = sampleRate;
                    m_audioChannels = channels;
                    update();
                });
        m_audioBitrateKbps = m_player->audioBitrateKbps();
        m_audioSampleRate = m_player->audioSampleRate();
        m_audioChannels = m_player->audioChannels();
    }
    {
        QSettings s;
        m_shaded = s.value(QStringLiteral("winamp/shadedPlayer"), false).toBool();
        m_showRemaining = s.value(QStringLiteral("winamp/showRemaining"), false).toBool();
        m_balancePos = qBound(0, s.value(QStringLiteral("winamp/balancePos"), 12).toInt(), 24);
    }
    setFixedHeight(m_shaded ? kTitleH : kH);
    refresh();
}

void WinampWindow::setShaded(bool shaded) {
    // Pola Audacious skins-qt (view_apply_player_shaded): patut jadi 275x14,
    // titlebar shade dari titlebar.png (27,29 fokus / 27,42 tidak), berisi
    // tombol mini: menu (6,3), vis kecil (79,5), waktu (130,4)+(147,4),
    // transport kecil (169..216,4), posbar kecil (226,4), dan tombol
    // minimize (244,3), shade (254,3), close (264,3).
    if (m_shaded == shaded) return;
    m_shaded = shaded;
    setFixedHeight(m_shaded ? kTitleH : kH);
    QSettings s;
    s.setValue(QStringLiteral("winamp/shadedPlayer"), m_shaded);
    // EQ yang menempel tepat di bawah pemutar ikut bergeser ke tinggi baru.
    if (m_coordinator) m_coordinator->playerHeightChanged();
    update();
}

QString winamp::formatTimeText(qint64 timeMs, qint64 lengthMs, bool remaining) {
    // Selalu 6 karakter, persis format_time di Audacious skins-qt/main.cc
    // (tanpa leading zero): menit dua digit, sesudah 100 menit jam.
    if (remaining && lengthMs > 0) {
        qint64 t = qBound<qint64>(qint64(0), (lengthMs - timeMs) / 1000, qint64(359999));
        if (t < 60)
            return QStringLiteral(" -0:%1").arg(t, 2, 10, QLatin1Char('0'));
        if (t < 6000)
            return QStringLiteral("%1:%2").arg(-(t / 60), 3).arg(t % 60, 2, 10, QLatin1Char('0'));
        return QStringLiteral("%1:%2").arg(-(t / 3600), 3).arg((t / 60) % 60, 2, 10, QLatin1Char('0'));
    }
    qint64 t = qBound<qint64>(qint64(0), timeMs / 1000, qint64(3599999));
    if (t < 6000)
        return QStringLiteral(" %1:%2")
            .arg(t / 60, 2).arg(t % 60, 2, 10, QLatin1Char('0'));
    if (t < 60000)
        return QStringLiteral("%1:%2")
            .arg(t / 60, 3).arg(t % 60, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2")
        .arg(t / 3600, 3).arg((t / 60) % 60, 2, 10, QLatin1Char('0'));
}

// SmallVis shade Audacious (79,5) 38x5: latar indeks viscolor 0, bar analyzer
// tanpa lebar 3 (x%3==2 dilewati), warna {14,11,8,5,2} dari bawah.
void WinampWindow::drawSmallVis(QPainter& p) {
    if (!m_player) return;
    static const int kColors[5] = {14, 11, 8, 5, 2};
    const QRgb bg = m_visColors.isEmpty() ? qRgb(9, 34, 53) : m_visColors.at(0);
    const QColor bgColor(bg);
    // Latar selalu digambar (SmallVis::draw Audacious); isi kosong saat stop.
    p.fillRect(QRect(79, 5, 38, 5), bgColor);
    if (isStoppedState()) return;
    const QVector<float>& levels = m_player->spectrum();
    if (levels.isEmpty()) return;
    for (int x = 0; x < 38; ++x) {
        if (x % 3 == 2) continue;
        const int idx = x / 3;
        const float level = idx < levels.size() ? levels.at(idx) : 0.0f;
        const int h = qBound(0, int(level * 5.0f + 0.5f), 5);
        for (int y = 0; y < h; ++y) {
            // y dari bawah: Audacious svis_analyzer_colors[h-1-y] dari atas =
            // kColors[y] dari bawah (baris bawah selalu indeks 14).
            const int ci = kColors[y];
            const QRgb c = m_visColors.isEmpty() ? qRgb(0, 110, 220)
                                                 : m_visColors.at(qBound(0, ci, m_visColors.size() - 1));
            p.fillRect(QRect(79 + x, 5 + 5 - 1 - y, 1, 1), QColor(c));
        }
    }
}

void WinampWindow::drawShadedTime(QPainter& p) {
    // Sembunyikan saat stop (Audacious menyembunyikan stime saat playback_stop).
    if (!m_player || isStoppedState()) return;
    qint64 timeMs = m_player->positionMs();
    qint64 lengthMs = m_durationMs;
    if (m_sposPressed && m_sposPending >= 0 && lengthMs > 0)
        timeMs = (m_sposPending - 1) * lengthMs / 12;
    if (m_player->isLiveStream()) {
        drawBitmapText(p, QPoint(130, 4), QStringLiteral("LIVE"));
        return;
    }
    const QString text = winamp::formatTimeText(timeMs, lengthMs, m_showRemaining);
    // stime_min lebar 15 px di (130,4), stime_sec lebar 10 px di (147,4).
    drawBitmapText(p, QPoint(130, 4), text.left(3));
    drawBitmapText(p, QPoint(147, 4), text.mid(4));
}

int WinampWindow::sposPosForX(int x) const {
    // HSlider Audacious: pos = clamp(x relatif - knob/2, min, max).
    return qBound(1, x - 226 - 1, 13);
}

QPixmap WinampWindow::loadSprite(const char* name) {
    const QString base = QStringLiteral(":/winamp-refugee/%1").arg(QLatin1String(name));
    QPixmap pm(base + QStringLiteral(".png"));
    if (pm.isNull()) pm.load(base + QStringLiteral(".bmp"));
    if (pm.isNull()) {
        // Sprite yang tidak ada di skin Refugee dimuat dari skin Classic.
        const QString classic = QStringLiteral(":/winamp-classic/%1").arg(QLatin1String(name));
        pm.load(classic + QStringLiteral(".png"));
        if (pm.isNull()) pm.load(classic + QStringLiteral(".bmp"));
    }
    return pm;
}

void WinampWindow::setAlwaysOnTop(bool on) {
    m_alwaysOnTop = on;
    // Jendela pemutar ini sendiri yang diatur (bukan window() induk).
    QWidget* top = this;
    const QPoint keep = top->pos();
    top->setWindowFlag(Qt::WindowStaysOnTopHint, on);
    top->move(keep);
    top->show();
}

void WinampWindow::setRadioInfo(const QString& title, const QString& second)
{
    // Font bitmap skin hanya punya ASCII terbatas. Samakan tanda yang umum
    // dipakai metadata radio agar tidak tampil sebagai glyph pengganti.
    auto clean = [](QString s) {
        s.replace(QStringLiteral(" \u2022 "), QStringLiteral(" - "));
        s.replace(QChar(0x2022), QLatin1Char('-'));
        s.replace(QChar(0x2013), QLatin1Char('-'));
        s.replace(QChar(0x2014), QLatin1Char('-'));
        s.replace(QChar(0x201c), QLatin1Char('"'));
        s.replace(QChar(0x201d), QLatin1Char('"'));
        s.replace(QChar(0x2018), QLatin1Char('\''));
        s.replace(QChar(0x2019), QLatin1Char('\''));
        return s.simplified();
    };
    m_radioTitle = clean(title);
    m_radioSecond = clean(second);
    refresh();
}

void WinampWindow::refresh() {
    QString path = m_player ? m_player->currentPath() : QString();
    QString title;
    QString artist;
    if (m_player && m_player->isLiveStream()) {
        title = m_radioTitle.isEmpty() ? tr("Live stream") : m_radioTitle;
        artist = m_radioSecond;
    } else if (!path.isEmpty()) {
        const Track* t = nullptr;
        if (m_player) t = m_player->trackForPath(path);  // antrean remote (YouTube)
        if (!t && m_library) t = m_library->findByPath(path);
        if (t) {
            title = t->title;
            artist = t->artist;
            if (artist.isEmpty()) artist = t->album;
        }
        if (title.isEmpty()) title = QFileInfo(path).completeBaseName();
    }
    if (title != m_title || artist != m_artist) {
        m_title = title;
        m_artist = artist;
        m_scrollOffset = 0;
        m_scrollPause = 33;  // TEXTBOX_DELAY Audacious: ~1,6 s di awal (tick 50 ms)
    }
    update();
}

// Gulir judul satu arah seperti TextBox Audacious (textbox.cc): jeda di awal
// dan setelah putaran, 1 px per tick 50 ms, berputar juga saat pause. Peak
// spektrum turun dipercepat seperti SkinnedVis::render (vis.cc).
void WinampWindow::stepScrollAndVis() {
    static constexpr float kPeakFalloff = 1.2f;  // percepatan peak falloff per tick
    if (m_statusTicks > 0 && --m_statusTicks == 0)
        m_statusText.clear();
    if (!isStoppedState()) {
        if (m_scrollPause > 0) {
            --m_scrollPause;
        } else if (!m_title.isEmpty()) {
            m_scrollOffset += 1;
            const int span = int(m_title.size()) * 5 + 25;  // + " *** "
            if (m_scrollOffset >= span) {
                m_scrollOffset = 0;
                m_scrollPause = 33;
            }
        }
    }
    const QVector<float>& levels = m_player ? m_player->spectrum() : QVector<float>();
    const bool stopped = isStoppedState();
    for (int i = 0; i < 19; ++i) {
        const float level = (!stopped && i < levels.size()) ? levels.at(i) : 0.0f;
        const float data = level * 16.0f;
        if (data > m_visData[i]) {
            m_visData[i] = data;
            if (m_visData[i] > m_visPeak[i]) {
                m_visPeak[i] = m_visData[i];
                m_visPeakSpeed[i] = 0.05f;  // mulai lambat, dipercepat tiap tick
            } else if (m_visPeak[i] > 0.0f) {
                m_visPeak[i] -= m_visPeakSpeed[i];
                m_visPeakSpeed[i] *= kPeakFalloff;
                if (m_visPeak[i] < m_visData[i]) m_visPeak[i] = m_visData[i];
                if (m_visPeak[i] < 0.0f) m_visPeak[i] = 0.0f;
            }
        } else {
            if (m_visData[i] > 0.0f) {
                m_visData[i] -= 1.3f;  // vis_afalloff_speeds[FALLOFF_FAST]
                if (m_visData[i] < 0.0f) m_visData[i] = 0.0f;
            }
            if (m_visPeak[i] > 0.0f) {
                m_visPeak[i] -= m_visPeakSpeed[i];
                m_visPeakSpeed[i] *= kPeakFalloff;
                if (m_visPeak[i] < m_visData[i]) m_visPeak[i] = m_visData[i];
                if (m_visPeak[i] < 0.0f) m_visPeak[i] = 0.0f;
            }
        }
    }
    update();
}

bool WinampWindow::isStoppedState() const {
    if (!m_player) return true;
    if (m_player->isPlaying() || m_player->isPaused()) return false;
    // Live yang sedang buffering awalnya StoppedState tetapi belum paused:
    // perlakukan sebagai berhenti sampai benar-benar pause lewat tombol.
    return true;
}

void WinampWindow::setStatusText(const QString& text, int ticks) {
    m_statusText = text;
    // ticks < 0 = terkunci sampai clearStatusText (drag); >0 = kedaluwarsa
    // setelah sekian tick 50 ms; 0 = default 1 detik.
    m_statusTicks = ticks < 0 ? -1 : (ticks > 0 ? ticks : 20);
    update();
}

void WinampWindow::clearStatusText() {
    m_statusText.clear();
    m_statusTicks = 0;
}

void WinampWindow::toggleRemainingTime() {
    m_showRemaining = !m_showRemaining;
    QSettings s;
    s.setValue(QStringLiteral("winamp/showRemaining"), m_showRemaining);
    update();
}

int WinampWindow::posForPosbarX(int x) const {
    // HSlider Audacious: pos = clamp(x - knob_w/2) dari tepi widget (16).
    return qBound(0, x - 16 - 14, 219);
}

int WinampWindow::posForVolumeX(int x) const { return qBound(0, x - 107 - 7, 51); }

int WinampWindow::posForBalanceX(int x) const { return qBound(0, x - 177 - 7, 24); }

QPixmap winamp::fontPixmap(const QPixmap& src) {
    if (src.isNull()) return src;
    QImage img = src.toImage().convertToFormat(QImage::Format_ARGB32);
    // Warna latar = warna yang paling sering muncul (sprite font tanpa alpha).
    QHash<QRgb, int> hist;
    for (int y = 0; y < img.height(); ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x) ++hist[line[x]];
    }
    QRgb bg = 0;
    int best = -1;
    for (auto it = hist.constBegin(); it != hist.constEnd(); ++it) {
        if (it.value() > best) {
            best = it.value();
            bg = it.key();
        }
    }
    for (int y = 0; y < img.height(); ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            if (line[x] == bg) line[x] = 0;  // transparan
            else line[x] = qRgba(qRed(line[x]), qGreen(line[x]), qBlue(line[x]), 255);
        }
    }
    return QPixmap::fromImage(img);
}

void winamp::drawBitmapText(QPainter& p, const QPixmap& font, const QPoint& pos, const QString& text) {
    if (font.isNull()) return;
    const int cw = 5;
    const int ch = 6;
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        int cx = 0;
        int cy = 0;
        if (c >= QLatin1Char('A') && c <= QLatin1Char('Z')) {
            cx = cw * (c.unicode() - 'A');
        } else if (c >= QLatin1Char('a') && c <= QLatin1Char('z')) {
            // Skin ini tidak punya huruf kecil: tampilkan huruf besar.
            cx = cw * (c.unicode() - 'a');
        } else if (c >= QLatin1Char('0') && c <= QLatin1Char('9')) {
            cx = cw * (c.unicode() - '0');
            cy = ch;
        } else {
            int tx = 3;  // karakter tak dikenal -> '?' seperti TextBox Audacious
            int ty = 2;
            switch (c.unicode()) {
                case '"': tx = 26; ty = 0; break;
                case '@': tx = 27; ty = 0; break;
                case ' ': tx = 29; ty = 0; break;
                case ':': case ';': case '|': tx = 12; ty = 1; break;
                case '(': case '{': tx = 13; ty = 1; break;
                case ')': case '}': tx = 14; ty = 1; break;
                case '-': case '~': tx = 15; ty = 1; break;
                case '`': case '\'': tx = 16; ty = 1; break;
                case '!': tx = 17; ty = 1; break;
                case '_': tx = 18; ty = 1; break;
                case '+': tx = 19; ty = 1; break;
                case '\\': tx = 20; ty = 1; break;
                case '/': tx = 21; ty = 1; break;
                case '[': tx = 22; ty = 1; break;
                case ']': tx = 23; ty = 1; break;
                case '^': tx = 24; ty = 1; break;
                case '&': tx = 25; ty = 1; break;
                case '%': tx = 26; ty = 1; break;
                case '.': case ',': tx = 27; ty = 1; break;
                case '=': tx = 28; ty = 1; break;
                case '$': tx = 29; ty = 1; break;
                case '#': tx = 30; ty = 1; break;
                case '?': tx = 3; ty = 2; break;
                case '*': tx = 4; ty = 2; break;
                default: break;
            }
            cx = tx * cw;
            cy = ty * ch;
        }
        p.drawPixmap(QRect(pos.x() + i * cw, pos.y(), cw, ch), font, QRect(cx, cy, cw, ch));
    }
}

void WinampWindow::drawBitmapText(QPainter& p, const QPoint& pos, const QString& text) {
    winamp::drawBitmapText(p, m_text, pos, text);
}

void WinampWindow::drawScrollText(QPainter& p, const QPoint& pos, const QString& text, int offset) {
    if (text.isEmpty() || m_text.isNull()) return;
    const int avail = 153;
    const int total = text.size() * 5;
    p.save();
    p.setClipRect(QRect(pos, QSize(avail, 6)));
    if (total <= avail) {
        drawBitmapText(p, pos, text);
    } else {
        // Satu arah dengan pemisah " *** " seperti TextBox Audacious.
        const QString loop = text + QStringLiteral(" *** ");
        const int span = loop.size() * 5;
        const int start = offset % span;
        for (int i = 0; i < loop.size(); ++i) {
            const int x = pos.x() - start + i * 5;
            if (x + 5 < pos.x() || x > pos.x() + avail) continue;
            drawBitmapText(p, QPoint(x, pos.y()), QString(loop.at(i)));
        }
        for (int i = 0; i < loop.size(); ++i) {
            const int x = pos.x() - start + span + i * 5;
            if (x + 5 < pos.x() || x > pos.x() + avail) continue;
            drawBitmapText(p, QPoint(x, pos.y()), QString(loop.at(i)));
        }
    }
    p.restore();
}

// Spektrum berjalan di kotak visualisasi (24,43) 76x16: 19 bar, lebar 3 px,
// jarak 1 px, seperti skins-qt/vis.cc Audacious.
void WinampWindow::drawVis(QPainter& p) {
    if (!m_player || isStoppedState()) return;
    constexpr int x0 = 24;
    constexpr int y0 = 43;
    constexpr int w = 76;
    constexpr int h = 16;
    p.save();
    p.setClipRect(QRect(x0, y0, w, h));
    auto colorAt = [&](int rowFromBottom) {
        return m_visColors.isEmpty()
                   ? qRgb(0, 128, 255)
                   : m_visColors.at(qBound(0, 17 - rowFromBottom, m_visColors.size() - 1));
    };
    for (int i = 0; i < 19; ++i) {
        const int bh = qBound(0, int(m_visData[i] + 0.5f), h);
        for (int row = 0; row < bh; ++row)
            p.fillRect(QRect(x0 + i * 4, y0 + h - 1 - row, 3, 1), QColor(colorAt(row)));
        // Titik peak warna indeks 23 (vis.cc, peaks on).
        const int ph = qBound(0, int(m_visPeak[i] + 0.5f), h);
        if (ph > 0 && ph > bh) {
            const QRgb c = m_visColors.size() > 23 ? m_visColors.at(23) : qRgb(255, 255, 255);
            p.fillRect(QRect(x0 + i * 4, y0 + h - ph, 3, 1), QColor(c));
        }
    }
    p.restore();
}

void WinampWindow::drawTime(QPainter& p) {
    if (m_nums.isNull()) return;
    // Posisi 5 slot sama dengan skins-qt (skin.h): 36, 48, 60, 78, 90 (y=26).
    // Digit diumpan dari format_time()[0,1,2,4,5]; '-' = sprite 11, kosong = 10
    // (SkinnedNumber Audacious). Saat stop semua slot disembunyikan.
    constexpr int y = 26;
    constexpr int kSlotX[5] = {36, 48, 60, 78, 90};
    auto blankAll = [&] {
        for (int x : kSlotX) p.drawPixmap(QRect(x, y, 9, 13), m_nums, QRect(90, 0, 9, 13));
    };

    if (!m_player || isStoppedState()) {
        blankAll();
        return;
    }
    if (m_player->isLiveStream()) {
        drawBitmapText(p, QPoint(36, 27), QStringLiteral("LIVE"));
        return;
    }

    qint64 timeMs = m_player->positionMs();
    if (m_seeking && m_posPending >= 0 && m_durationMs > 0)
        timeMs = qint64(m_posPending) * m_durationMs / 219;
    const QString text = winamp::formatTimeText(timeMs, m_durationMs, m_showRemaining);
    const int idx[5] = {0, 1, 2, 4, 5};
    for (int i = 0; i < 5; ++i) {
        const QChar c = text.size() > idx[i] ? text.at(idx[i]) : QLatin1Char(' ');
        const int v = (c >= QLatin1Char('0') && c <= QLatin1Char('9')) ? c.unicode() - '0'
                      : (c == QLatin1Char('-')) ? 11 : 10;
        p.drawPixmap(QRect(kSlotX[i], y, 9, 13), m_nums, QRect(v * 9, 0, 9, 13));
    }
}

void WinampWindow::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);

    if (m_shaded) {
        // Mode shade Audacious (gambar (27,29) fokus / (27,42) tidak fokus).
        if (!m_titlebar.isNull()) {
            const int yOff = isActiveWindow() ? 29 : 42;
            p.drawPixmap(QRect(0, 0, kW, kTitleH), m_titlebar, QRect(27, yOff, kW, kTitleH));
            // Tombol shade: normal (0,18), ditekan (0,27).
            p.drawPixmap(kShadeBtn.rect, m_titlebar,
                         QRect(kShadeBtn.sx, m_shadePressed ? kShadeBtn.syDown : kShadeBtn.sy, 9, 9));
            // Tombol mini lain di titlebar shade sama dengan mode normal.
            const bool menuDown = m_pressed == Hit::Menu;
            p.drawPixmap(kMenuBtn.rect, m_titlebar,
                         QRect(kMenuBtn.sx, menuDown ? kMenuBtn.syDown : kMenuBtn.sy, 9, 9));
            const bool minDown = m_pressed == Hit::Minimize;
            p.drawPixmap(kMinBtn.rect, m_titlebar,
                         QRect(kMinBtn.sx, minDown ? kMinBtn.syDown : kMinBtn.sy, 9, 9));
            const bool closeDown = m_pressed == Hit::Close;
            p.drawPixmap(kCloseBtn.rect, m_titlebar,
                         QRect(kCloseBtn.sx, closeDown ? kCloseBtn.syDown : kCloseBtn.sy, 9, 9));
        }
        // SmallVis (79,5) 38x5 dan teks waktu kecil (130,4)/(147,4), sama
        // dengan widget put_widget(true,...) di skins-qt/main.cc Audacious.
        drawSmallVis(p);
        drawShadedTime(p);
        // Transport kecil (main.cc put_widget true): rew 169, play 177,
        // pause 187, stop 197, fwd 206, eject 216; semuanya y=4, tinggi 7.
        // Sprite: cbuttons.png ditulis ulang (sel dengan offset sy+18 saat
        // ditekan, sama pola cbtn normal).
        if (!m_cbuttons.isNull()) {
            auto sbtn = [&](Hit hit, QRect dst, int sx, int sy, int w, int h) {
                const bool down = m_pressed == hit;
                p.drawPixmap(dst, m_cbuttons, QRect(sx, down ? sy + 18 : sy, w, h));
            };
            sbtn(Hit::Prev, QRect(169, 4, 8, 7), 0, 0, 8, 7);
            sbtn(Hit::Play, QRect(177, 4, 10, 7), 23, 0, 10, 7);
            sbtn(Hit::Pause, QRect(187, 4, 10, 7), 46, 0, 10, 7);
            sbtn(Hit::Stop, QRect(197, 4, 9, 7), 69, 0, 9, 7);
            sbtn(Hit::Next, QRect(206, 4, 8, 7), 92, 0, 8, 7);
            sbtn(Hit::Eject, QRect(216, 4, 9, 7), 114, 0, 9, 7);
        }
        // Posbar kecil di (226,4): HSlider(1,13,titlebar,17,7, frame 0,36,
        // knob 3x7, kn(17,36) kp(17,36)) dari Audacious. Frame sprite
        // (0,36) 17x7, lalu knob 3x7 di x=pos; sprite knob pos<6 di x=17,
        // pos<9 di x=20, selain itu di x=23 (semua y=36).
        if (!m_titlebar.isNull() && !isStoppedState() && m_durationMs > 0 &&
            !(m_player && m_player->isLiveStream())) {
            p.drawPixmap(QRect(226, 4, 17, 7), m_titlebar, QRect(0, 36, 17, 7));
            int pos = 1;
            if (m_sposPressed && m_sposPending > 1)
                pos = m_sposPending;
            else if (m_player && m_durationMs > 0 && m_player->positionMs() < m_durationMs)
                pos = 1 + int(m_player->positionMs() * 12 / m_durationMs);
            else if (m_player && m_durationMs > 0)
                pos = 13;
            const int kx = (pos < 6) ? 17 : (pos < 9) ? 20 : 23;
            p.drawPixmap(QRect(226 + pos, 4, 3, 7), m_titlebar, QRect(kx, 36, 3, 7));
        }
        return;
    }

    if (!m_main.isNull()) p.drawPixmap(0, 0, m_main);

    // Titlebar fokus di 14 px teratas (crop 275x14 di x=27).
    if (!m_titlebar.isNull()) {
        p.drawPixmap(QRect(0, 0, kW, kTitleH), m_titlebar, QRect(27, 0, kW, kTitleH));
        const bool menuDown = m_pressed == Hit::Menu;
        p.drawPixmap(kMenuBtn.rect, m_titlebar,
                     QRect(kMenuBtn.sx, menuDown ? kMenuBtn.syDown : kMenuBtn.sy, 9, 9));
        const bool minDown = m_pressed == Hit::Minimize;
        p.drawPixmap(kMinBtn.rect, m_titlebar,
                     QRect(kMinBtn.sx, minDown ? kMinBtn.syDown : kMinBtn.sy, 9, 9));
        const bool closeDown = m_pressed == Hit::Close;
        p.drawPixmap(kCloseBtn.rect, m_titlebar,
                     QRect(kCloseBtn.sx, closeDown ? kCloseBtn.syDown : kCloseBtn.sy, 9, 9));
        // Tombol shade: normal (0,18), ditekan (0,27).
        p.drawPixmap(kShadeBtn.rect, m_titlebar,
                     QRect(kShadeBtn.sx, m_shadePressed ? kShadeBtn.syDown : kShadeBtn.sy, 9, 9));
    }

    drawVis(p);
    drawTime(p);

    // Indikator status putar di (24,28): playstatus.cc Audacious membedakan
    // PLAY/PAUSE/STOP persis; pause hanya dari state Paused (bukan "punya queue").
    if (!m_playpaus.isNull()) {
        const bool playing = m_player && m_player->isPlaying();
        const bool paused = m_player && !playing && m_player->isPaused();
        if (playing) {
            p.drawPixmap(QRect(24, 28, 3, 9), m_playpaus, QRect(36, 0, 3, 9));
            p.drawPixmap(QRect(27, 28, 8, 9), m_playpaus, QRect(1, 0, 8, 9));
        } else if (paused) {
            p.drawPixmap(QRect(24, 28, 2, 9), m_playpaus, QRect(27, 0, 2, 9));
            p.drawPixmap(QRect(26, 28, 9, 9), m_playpaus, QRect(9, 0, 9, 9));
        } else {
            p.drawPixmap(QRect(24, 28, 2, 9), m_playpaus, QRect(27, 0, 2, 9));
            p.drawPixmap(QRect(26, 28, 9, 9), m_playpaus, QRect(18, 0, 9, 9));
        }
    }

    // Baris judul (112,27) dan baris kedua (112,43), font bitmap skin.
    // Saat stop Audacious mengosongkan keduanya (playback_stop). Teks status
    // terkunci (Volume/Seek/Balance) menimpa judul selama tampil.
    if (!isStoppedState()) {
        if (!m_statusText.isEmpty())
            drawScrollText(p, QPoint(112, 27), m_statusText, 0);
        else
            drawScrollText(p, QPoint(112, 27), m_title, m_scrollOffset);
        // Baris kedua: tampilkan nama artis (permintaan pengguna). Bila artis
        // kosong, jatuh ke angka kbps/kHz seperti tampilan Audacious.
        if (!m_artist.isEmpty()) {
            drawScrollText(p, QPoint(112, 43), m_artist, 0);
        } else if (m_audioBitrateKbps > 0) {
            const QString rate = m_audioBitrateKbps >= 1000
                                     ? QStringLiteral("%1H").arg(m_audioBitrateKbps / 100, 2)
                                     : QStringLiteral("%1").arg(m_audioBitrateKbps, 3);
            drawBitmapText(p, QPoint(111, 43), rate);
            if (m_audioSampleRate > 0)
                drawBitmapText(p, QPoint(156, 43),
                               QStringLiteral("%1").arg(m_audioSampleRate / 1000, 2));
        }
    }

    // Mono/stereo dari jumlah kanal aktual (monostereo.cc): 0 = keduanya
    // mati (termasuk stop), 1 = MONO, >=2 = STEREO.
    if (!m_monoster.isNull()) {
        const int channels = isStoppedState() ? 0 : m_audioChannels;
        const int monoSrcY = channels == 1 ? 0 : 12;    // lit / unlit di (29,y)
        const int stereoSrcY = channels >= 2 ? 0 : 12;  // lit / unlit di (0,y)
        p.drawPixmap(QRect(212, 41, 27, 12), m_monoster, QRect(29, monoSrcY, 27, 12));
        p.drawPixmap(QRect(239, 41, 29, 12), m_monoster, QRect(0, stereoSrcY, 29, 12));
    }

    // Tombol transport dari cbuttons.
    if (!m_cbuttons.isNull()) {
        auto cbtn = [&](Hit hit, QRect dst, int sx, int sy, int w, int h) {
            const bool down = m_pressed == hit;
            p.drawPixmap(dst, m_cbuttons, QRect(sx, down ? sy + 18 : sy, w, h));
        };
        cbtn(Hit::Prev, QRect(16, 88, 23, 18), 0, 0, 23, 18);
        cbtn(Hit::Play, QRect(39, 88, 23, 18), 23, 0, 23, 18);
        cbtn(Hit::Pause, QRect(62, 88, 23, 18), 46, 0, 23, 18);
        cbtn(Hit::Stop, QRect(85, 88, 23, 18), 69, 0, 23, 18);
        cbtn(Hit::Next, QRect(108, 88, 22, 18), 92, 0, 22, 18);
        cbtn(Hit::Eject, QRect(136, 89, 22, 16), 114, 0, 22, 16);
    }

    // Shuffle/repeat dari shufrep (off y=0, aktif y=30, ditekan y=15/45).
    if (!m_shufrep.isNull()) {
        const bool shuffleOn = m_player && m_player->shuffle();
        const bool repeatOn = m_player && m_player->repeat() != PlayerController::Repeat::Off;
        const bool shDown = m_pressed == Hit::Shuffle;
        const bool rpDown = m_pressed == Hit::Repeat;
        p.drawPixmap(QRect(164, 89, 46, 15), m_shufrep,
                     QRect(28, shuffleOn ? (shDown ? 45 : 30) : (shDown ? 15 : 0), 46, 15));
        p.drawPixmap(QRect(210, 89, 28, 15), m_shufrep,
                     QRect(0, repeatOn ? (rpDown ? 45 : 30) : (rpDown ? 15 : 0), 28, 15));
        // Tombol EQ/PL: sprite ditekan (46,61)/(69,61) saat ditekan; saat
        // jendelanya terbuka tampil baris aktif y=73 seperti Button Audacious.
        p.drawPixmap(QRect(219, 58, 23, 12), m_shufrep,
                     QRect(m_pressed == Hit::Eq ? 46 : 0, m_eqShown ? 73 : 61, 23, 12));
        p.drawPixmap(QRect(242, 58, 23, 12), m_shufrep,
                     QRect(m_pressed == Hit::Playlist ? 69 : 23, m_playlistShown ? 73 : 61, 23, 12));
    }

    // Posisi lagu: slider disembunyikan saat stop/live/tanpa durasi
    // (mainwin_position->hide() di playback_stop / length==0 Audacious).
    // Saat digeser knob mengikuti posisi pending; seek terjadi saat lepas.
    if (!m_posbar.isNull() && !isStoppedState() && m_durationMs > 0 &&
        !(m_player && m_player->isLiveStream())) {
        p.drawPixmap(QRect(16, 72, 248, 10), m_posbar, QRect(0, 0, 248, 10));
        int pos = 0;
        if ((m_seeking || m_seekActive) && m_posPending >= 0) {
            pos = m_posPending;
        } else if (m_player) {
            pos = int(qBound<qint64>(0, m_player->positionMs() * 219 / m_durationMs, qint64(219)));
        }
        p.drawPixmap(QRect(16 + pos, 72, 29, 10), m_posbar,
                     QRect(m_seeking ? 278 : 248, 0, 29, 10));
    }

    // Volume: frame latar mengikuti posisi (27 frame, y=15*frame seperti
    // mainwin_volume_set_frame) dan knob ditekan memakai sprite (0,422).
    if (!m_volume.isNull()) {
        const int vol = m_player ? qBound(0, m_player->volumePercent(), 100) : 80;
        const int pos = (vol * 51 + 50) / 100;  // mainwin_set_volume_slider
        const int frame = (pos * 27 + 25) / 51;
        p.drawPixmap(QRect(107, 57, 68, 13), m_volume, QRect(0, 15 * frame, 68, 13));
        p.drawPixmap(QRect(107 + pos, 58, 14, 11), m_volume,
                     QRect(m_volumeDrag ? 0 : 15, 422, 14, 11));
    }
    // Balance: frame (9, 15*frame) dengan frame=(|pos-12|*27+6)/12 dari
    // mainwin_balance_set_frame Audacious. Qt tidak punya pan audio, jadi
    // posisi ini disimpan/ditampilkan saja (tidak mengubah suara).
    if (!m_balance.isNull()) {
        const int frame = (qAbs(m_balancePos - 12) * 27 + 6) / 12;
        p.drawPixmap(QRect(177, 57, 38, 13), m_balance, QRect(9, 15 * frame, 38, 13));
        p.drawPixmap(QRect(177 + m_balancePos, 58, 14, 11), m_balance,
                     QRect(m_balanceDrag ? 0 : 15, 422, 14, 11));
    }
}

WinampWindow::Hit WinampWindow::hitTest(const QPoint& pt) const {
    auto in = [&](const QRect& r) { return r.contains(pt); };
    if (in(kMenuBtn.rect)) return Hit::Menu;
    if (in(kMinBtn.rect)) return Hit::Minimize;
    if (in(kShadeBtn.rect)) return Hit::Shade;
    if (in(kCloseBtn.rect)) return Hit::Close;
        if (m_shaded) {
        if (in(QRect(130, 4, 26, 7))) return Hit::SmallTime;
        // Transport kecil dan posbar kecil (posisi sama dengan main.cc).
        if (in(QRect(169, 4, 8, 7))) return Hit::Prev;
        if (in(QRect(177, 4, 10, 7))) return Hit::Play;
        if (in(QRect(187, 4, 10, 7))) return Hit::Pause;
        if (in(QRect(197, 4, 9, 7))) return Hit::Stop;
        if (in(QRect(206, 4, 8, 7))) return Hit::Next;
        if (in(QRect(216, 4, 9, 7))) return Hit::Eject;
        if (in(QRect(226, 4, 17, 7))) return Hit::Sposbar;
        return Hit::None;
    }
    if (pt.y() < kTitleH) return Hit::Titlebar;
    if (in(QRect(16, 88, 23, 18))) return Hit::Prev;
    if (in(QRect(39, 88, 23, 18))) return Hit::Play;
    if (in(QRect(62, 88, 23, 18))) return Hit::Pause;
    if (in(QRect(85, 88, 23, 18))) return Hit::Stop;
    if (in(QRect(108, 88, 22, 18))) return Hit::Next;
    if (in(QRect(136, 89, 22, 16))) return Hit::Eject;
    if (in(QRect(164, 89, 46, 15))) return Hit::Shuffle;
    if (in(QRect(210, 89, 28, 15))) return Hit::Repeat;
    if (in(QRect(219, 58, 23, 12))) return Hit::Eq;
    if (in(QRect(242, 58, 23, 12))) return Hit::Playlist;
    if (in(QRect(16, 72, 248, 10))) return Hit::Posbar;
    if (in(QRect(36, 26, 64, 13))) return Hit::Time;  // klik angka waktu: sisa waktu
    if (in(QRect(107, 57, 68, 13))) return Hit::Volume;
    if (in(QRect(177, 57, 38, 13))) return Hit::Balance;
    return Hit::None;
}

void WinampWindow::mousePressEvent(QMouseEvent* e) {
    setFocus(Qt::MouseFocusReason);
    if (e->button() == Qt::RightButton) {
        // Audacious: klik kanan di transport utama (rew/play/pause/stop/fwd,
        // bukan eject) atau di textbox info = menu playback; di tempat lain
        // = menu utama, keduanya di posisi kursor.
        const Hit h = hitTest(e->pos());
        const QPoint gp = e->globalPosition().toPoint();
        const bool infoRect = !m_shaded && QRect(112, 27, 153, 22).contains(e->pos());
        if ((!m_shaded && (h == Hit::Prev || h == Hit::Play || h == Hit::Pause || h == Hit::Stop ||
                           h == Hit::Next)) || infoRect)
            openPlaybackMenu(gp);
        else
            openMenuAt(gp);
        e->accept();
        return;
    }
    if (e->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(e);
        return;
    }
    const QPoint pt = e->pos();
    const Hit hit = hitTest(pt);
    m_pressed = hit;
    m_pressHit = hit;
    m_shadePressed = hit == Hit::Shade;
    // Aksi tombol berjalan saat dilepas (on_release Audacious, button.cc);
    // saat tekan hanya: mulai geser jendela, slider, dan arm seek REW/FWD.
    switch (hit) {
        case Hit::Titlebar:
        case Hit::None: {
            if (m_coordinator)
                m_coordinator->beginWindowDrag(this, e->globalPosition().toPoint());
            break;
        }
        case Hit::Prev:
        case Hit::Next: {
            if (!m_player || m_shaded) break;  // shade: tombol biasa, aksi saat lepas
            m_seekRew = hit == Hit::Prev;
            m_seekActive = true;
            m_seekMoved = false;
            m_seekStartPos = m_durationMs > 0
                ? int(qBound<qint64>(0, m_player->positionMs() * 219 / m_durationMs, qint64(219)))
                : 0;
            m_seekClock.start();
            m_seekTimer.start();
            break;
        }
        default:
            break;
    }
    if (hit == Hit::Posbar) {
        m_seeking = true;
        m_posPending = posForPosbarX(pt.x());
        mouseMoveEvent(e);
    } else if (hit == Hit::Volume) {
        m_volumeDrag = true;
        mouseMoveEvent(e);
    } else if (hit == Hit::Balance) {
        m_balanceDrag = true;
        mouseMoveEvent(e);
    }
    if (hit == Hit::Sposbar) {
        m_sposPressed = true;
        m_sposPending = sposPosForX(pt.x());
    }
    update();
}

void WinampWindow::activateHit(Hit hit) {
    if (!m_player && hit != Hit::Shade && hit != Hit::Close && hit != Hit::Minimize &&
        hit != Hit::Eq && hit != Hit::Playlist)
        return;
    switch (hit) {
        case Hit::Menu:
            openMenu();
            break;
        case Hit::Minimize:
            window()->showMinimized();  // host (panel kini anak WinampFrame)
            break;
        case Hit::Shade:
            setShaded(!m_shaded);
            break;
        case Hit::Close:
            emit switchToMain();
            break;
        case Hit::Play:
            if (m_player) m_player->play();
            break;
        case Hit::Pause:
            if (m_player) m_player->pause();
            break;
        case Hit::Stop:
            if (m_player) m_player->stop();
            break;
        case Hit::Prev:
            if (m_player) m_player->previous();
            break;
        case Hit::Next:
            if (m_player) m_player->next();
            break;
        case Hit::Eject:
            openFilesDialog();
            break;
        case Hit::Shuffle:
            if (m_player) m_player->setShuffle(!m_player->shuffle());
            break;
        case Hit::Repeat: {
            if (m_player) {
                const auto mode = m_player->repeat();
                const auto nextMode = mode == PlayerController::Repeat::Off
                                          ? PlayerController::Repeat::All
                                          : mode == PlayerController::Repeat::All
                                                ? PlayerController::Repeat::One
                                                : PlayerController::Repeat::Off;
                m_player->setRepeat(nextMode);
                setStatusText(tr("Repeat: %1").arg(nextMode == PlayerController::Repeat::Off
                                                        ? tr("Off")
                                                        : nextMode == PlayerController::Repeat::All
                                                              ? tr("All")
                                                              : tr("One")));
            }
            break;
        }
        case Hit::Eq:
            emit toggleEqualizer();
            break;
        case Hit::Playlist:
            emit togglePlaylist();
            break;
        case Hit::Time:
        case Hit::SmallTime:
            toggleRemainingTime();
            break;
        default:
            break;
    }
}

void WinampWindow::openFilesDialog() {
    // Eject Audacious (action_play_file): pilih berkas lalu putar sebagai
    // antrean biasa, bukan live stream.
    const QStringList files = QFileDialog::getOpenFileNames(
        this, tr("Open Audio File"), QString(), AudioFormats::fileDialogFilter());
    if (!files.isEmpty() && m_player) m_player->playQueue(files, 0);
}

void WinampWindow::openUrlDialog() {
    bool ok = false;
    const QString url = QInputDialog::getText(this, tr("Open URL"), tr("URL:"),
                                              QLineEdit::Normal, QString(), &ok);
    if (ok && !url.isEmpty() && m_player) m_player->playUrl(QUrl(url.trimmed()));
}

void WinampWindow::mouseMoveEvent(QMouseEvent* e) {
    if (m_sposPressed) {
        // Posbar kecil digeser: hanya pratinjau waktu (Audacious motion),
        // seek sebenarnya saat tombol dilepas.
        m_sposPending = sposPosForX(e->pos().x());
        update();
        return;
    }
    if (m_seeking && m_player && m_durationMs > 0) {
        // Posbar: motion hanya pratinjau (teks "Seek to ..." terkunci);
        // seek sebenarnya di mouseReleaseEvent (mainwin_position_motion_cb).
        m_posPending = posForPosbarX(e->pos().x());
        const qint64 target = qint64(m_posPending) * m_durationMs / 219;
        const qint64 lenSec = m_durationMs / 1000;
        const qint64 tSec = target / 1000;
        setStatusText(QStringLiteral("Seek to %1:%2 / %3:%4")
                          .arg(tSec / 60).arg(tSec % 60, 2, 10, QLatin1Char('0'))
                          .arg(lenSec / 60).arg(lenSec % 60, 2, 10, QLatin1Char('0')),
                      -1);
        update();
        return;
    }
    if (m_volumeDrag && m_player) {
        // HSlider Audacious: vol=(pos*100+25)/51, diterapkan langsung.
        const int pos = posForVolumeX(e->pos().x());
        const int vol = (pos * 100 + 25) / 51;
        m_player->setVolume(vol);
        setStatusText(tr("Volume: %1%").arg(vol), -1);
        update();
        return;
    }
    if (m_balanceDrag) {
        m_balancePos = posForBalanceX(e->pos().x());
        int bal;
        if (m_balancePos > 12) bal = ((m_balancePos - 12) * 100 + 6) / 12;
        else bal = ((m_balancePos - 12) * 100 - 6) / 12;
        setStatusText(bal < 0 ? tr("Balance: %1% left").arg(-bal)
                              : bal == 0 ? tr("Balance: center")
                                         : tr("Balance: %1% right").arg(bal),
                      -1);
        update();
        return;
    }
    // Sorot tombol saat kursor di atasnya.
    const Hit hover = hitTest(e->pos());
    if (hover != m_pressed && (hover == Hit::Menu || hover == Hit::Minimize || hover == Hit::Close)) {
        update();
    }
}

void WinampWindow::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) {
        QWidget::mouseReleaseEvent(e);
        return;
    }
    const bool wasSeeking = m_seeking;
    const bool wasVolumeDrag = m_volumeDrag;
    const bool wasBalanceDrag = m_balanceDrag;
    if (m_seekActive) {
        // seek_release Audacious: tidak playing atau ditahan < ambang 200 ms
        // = prev/next; selain itu seek sekali ke posisi pending saat lepas.
        m_seekTimer.stop();
        const bool rew = m_seekRew;
        const qint64 held = m_seekClock.elapsed();
        const bool moved = m_seekMoved;
        m_seekActive = false;
        m_seekMoved = false;
        clearStatusText();
        if (m_player) {
            if (!m_player->isPlaying() || held < 200) {
                if (rew) m_player->previous(); else m_player->next();
            } else if (moved && m_durationMs > 0) {
                const int pos = qBound(0, m_seekStartPos + (rew ? -int(held / 50) : int(held / 50)), 219);
                m_player->seek(qint64(pos) * m_durationMs / 219);
            }
        }
        m_posPending = -1;
    }
    if (wasSeeking && m_player && m_durationMs > 0 && m_posPending >= 0) {
        // Lepas posbar: seek sekali dari posisi lepas (mainwin_position_release_cb).
        const int pos = posForPosbarX(e->pos().x());
        m_player->seek(qint64(pos) * m_durationMs / 219);
    }
    if (wasBalanceDrag) {
        QSettings s;
        s.setValue(QStringLiteral("winamp/balancePos"), m_balancePos);
    }
    if (wasSeeking || wasVolumeDrag || wasBalanceDrag)
        clearStatusText();
    if (m_sposPressed && m_player && m_durationMs > 0 && m_sposPending >= 1) {
        // Lepas posbar kecil: seek ke length*(pos-1)/12, seperti
        // mainwin_spos_release_cb Audacious.
        m_player->seek(m_durationMs * (m_sposPending - 1) / 12);
    }
    // Aksi tombol biasa (on_release): hanya bila dilepas di tombol yang sama
    // dengan saat ditekan. Slider/seek sudah ditangani di atas.
    const Hit releaseHit = hitTest(e->pos());
    const Hit pressHit = m_pressHit;
    m_sposPressed = false;
    m_sposPending = -1;
    m_seeking = false;
    m_posPending = -1;
    m_volumeDrag = false;
    m_balanceDrag = false;
    m_shadePressed = false;
    m_pressed = Hit::None;
    m_pressHit = Hit::None;
    switch (pressHit) {
        case Hit::Menu: case Hit::Minimize: case Hit::Shade: case Hit::Close:
        case Hit::Play: case Hit::Pause: case Hit::Stop: case Hit::Shuffle:
        case Hit::Repeat: case Hit::Eq: case Hit::Playlist: case Hit::Eject:
        case Hit::Time: case Hit::SmallTime:
            if (releaseHit == pressHit) activateHit(pressHit);
            break;
        case Hit::Prev:
        case Hit::Next:
            // Mode shade: tombol biasa. Mode normal: sudah ditangani seek_release.
            if (m_shaded && releaseHit == pressHit) activateHit(pressHit);
            break;
        default:
            break;
    }
    update();
}

void WinampWindow::mouseDoubleClickEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) {
        QWidget::mouseDoubleClickEvent(e);
        return;
    }
    // Klik ganda info: tampilkan judul lengkap sebagai teks status terkunci.
    if (!m_shaded && QRect(112, 27, 153, 22).contains(e->pos()) && !m_title.isEmpty()) {
        const QString full = m_artist.isEmpty() ? m_title : m_artist + QStringLiteral(" - ") + m_title;
        setStatusText(full, 60);
        return;
    }
    if (e->pos().y() < kTitleH) {
        // Shade hanya dari latar titlebar, bukan dari tombol di atasnya
        // (double-press Audacious pada jendela itu sendiri, main.cc:512).
        const Hit h = hitTest(e->pos());
        if (h == Hit::Menu || h == Hit::Minimize || h == Hit::Shade || h == Hit::Close)
            return;
        setShaded(!m_shaded);
        raise();
        activateWindow();
        return;
    }
    QWidget::mouseDoubleClickEvent(e);
}

void WinampWindow::keyPressEvent(QKeyEvent* e) {
    // Step seek menu Audacious: 5 detik. QSettings mempertahankan step_size
    // dan volume_delta bila ada; bawaan Audacious 5 detik dan 2 persen.
    // Accelerator huruf Winamp/Audacious (menus.cc): Z prev, X play, C pause,
    // V stop, B next, S shuffle, R repeat, L open file, +/- volume.
    static constexpr qint64 kStepMs = 5000;
    static constexpr int kVolumeStep = 2;
    if (!m_player) {
        QWidget::keyPressEvent(e);
        return;
    }
    const bool ctrl = e->modifiers().testFlag(Qt::ControlModifier);
    auto setVol = [&](int v) {
        m_player->setVolume(v);
        setStatusText(tr("Volume: %1%").arg(m_player->volumePercent()), 14);  // 700 ms seperti Audacious
    };
    if (ctrl && e->key() == Qt::Key_W) { setShaded(!m_shaded); e->accept(); return; }
    if (ctrl && e->key() == Qt::Key_R) { toggleRemainingTime(); e->accept(); return; }
    if (ctrl && e->key() == Qt::Key_O) { setAlwaysOnTop(!m_alwaysOnTop); e->accept(); return; }
    if (ctrl && e->key() == Qt::Key_Q) { emit switchToMain(); e->accept(); return; }
    if (ctrl && e->key() == Qt::Key_L) { openUrlDialog(); e->accept(); return; }
    // Numpad Audacious (main.cc keypress): KP4/KP6 prev/next lacak, KP7/KP9 seek.
    if (e->modifiers().testFlag(Qt::KeypadModifier)) {
        switch (e->key()) {
            case Qt::Key_4: m_player->previous(); e->accept(); return;
            case Qt::Key_6: m_player->next(); e->accept(); return;
            case Qt::Key_7: m_player->seek(m_player->positionMs() - kStepMs); e->accept(); return;
            case Qt::Key_9: m_player->seek(m_player->positionMs() + kStepMs); e->accept(); return;
            default: break;
        }
    }
    switch (e->key()) {
        case Qt::Key_Left:
            m_player->seek(m_player->positionMs() - kStepMs);
            e->accept();
            return;
        case Qt::Key_Right:
            m_player->seek(m_player->positionMs() + kStepMs);
            e->accept();
            return;
        case Qt::Key_Space:
            m_player->togglePlayPause();
            e->accept();
            return;
        case Qt::Key_Up:
            setVol(m_player->volumePercent() + kVolumeStep);
            e->accept();
            return;
        case Qt::Key_Down:
            setVol(m_player->volumePercent() - kVolumeStep);
            e->accept();
            return;
        case Qt::Key_Plus:
        case Qt::Key_Equal:
            setVol(m_player->volumePercent() + kVolumeStep);
            e->accept();
            return;
        case Qt::Key_Minus:
            setVol(m_player->volumePercent() - kVolumeStep);
            e->accept();
            return;
        case Qt::Key_Z:
            m_player->previous();
            e->accept();
            return;
        case Qt::Key_X:
            m_player->play();
            e->accept();
            return;
        case Qt::Key_C:
            m_player->pause();
            e->accept();
            return;
        case Qt::Key_V:
            m_player->stop();
            e->accept();
            return;
        case Qt::Key_B:
            m_player->next();
            e->accept();
            return;
        case Qt::Key_S:
            m_player->setShuffle(!m_player->shuffle());
            e->accept();
            return;
        case Qt::Key_R:
            activateHit(Hit::Repeat);
            e->accept();
            return;
        case Qt::Key_L:
            openFilesDialog();
            e->accept();
            return;
        case Qt::Key_Tab:
            m_player->next();
            e->accept();
            return;
        case Qt::Key_Backtab:
            m_player->previous();
            e->accept();
            return;
        default:
            QWidget::keyPressEvent(e);
    }
}

void WinampWindow::wheelEvent(QWheelEvent* e) {
    // Audacious MainWindow::scroll: X = seek sebesar step_size,
    // Y = volume sebesar volume_delta (kedua langkah diskrit /120).
    static constexpr qint64 kStepMs = 5000;
    static constexpr int kVolumeStep = 2;
    if (!m_player) {
        QWidget::wheelEvent(e);
        return;
    }
    // Akumulator sisa delta: wheel hi-res/trackpad mengirim <120 per event;
    // Audacious menerima langkah diskrit, sisa tidak boleh hilang.
    const QPoint d = e->angleDelta();
    const QPoint pd = e->pixelDelta();
    m_wheelRemX += d.x() + (d.x() == 0 ? pd.x() * 2 : 0);
    m_wheelRemY += d.y() + (d.y() == 0 ? pd.y() * 2 : 0);
    const int stepsX = m_wheelRemX / 120;
    const int stepsY = m_wheelRemY / 120;
    m_wheelRemX -= stepsX * 120;
    m_wheelRemY -= stepsY * 120;
    if (stepsX != 0) {
        // Tanda Audacious: aud_drct_seek(time - steps_x * step_size * 1000),
        // sehingga wheel X positif memundurkan posisi.
        m_player->seek(m_player->positionMs() - qint64(stepsX) * kStepMs);
    }
    if (stepsY != 0) {
        m_player->setVolume(m_player->volumePercent() + stepsY * kVolumeStep);
        setStatusText(tr("Volume: %1%").arg(m_player->volumePercent()), 14);
    }
    if (stepsX != 0 || stepsY != 0) e->accept();
    else QWidget::wheelEvent(e);
}

void WinampWindow::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls()) e->acceptProposedAction();
    else QWidget::dragEnterEvent(e);
}

void WinampWindow::dropEvent(QDropEvent* e) {
    // Audacious MainWindow::dropEvent membuka daftar yang dijatuhkan sebagai
    // playlist baru. Di sini cukup: file lokal pertama diputar lewat
    // antrean, sisanya ditambahkan; URL non-lokal pertama dipakai playUrl.
    if (!m_player || !e->mimeData()->hasUrls()) return;
    QStringList local;
    QUrl firstRemote;
    for (const QUrl& url : e->mimeData()->urls()) {
        if (url.isLocalFile()) local.append(url.toLocalFile());
        else if (!firstRemote.isValid()) firstRemote = url;
    }
    if (!local.isEmpty()) {
        m_player->appendToQueue(local);
        m_player->playQueue(local, 0);
        e->acceptProposedAction();
    } else if (firstRemote.isValid()) {
        m_player->playUrl(firstRemote);
        e->acceptProposedAction();
    }
}

void WinampWindow::openMenu() {
    // Tombol menu titlebar: menu utama di bawah tombol (menu_popup Audacious).
    openMenuAt(mapToGlobal(QPoint(6, kTitleH)));
}

void WinampWindow::openMenuAt(const QPoint& globalPos) {
    QMenu menu(this);
    const bool playing = m_player && m_player->isPlaying();
    QAction* prev = menu.addAction(Theme::breezeIcon("media-skip-backward"), tr("Previous"));
    QAction* play = menu.addAction(Theme::breezeIcon(playing ? "media-playback-pause" : "media-playback-start"),
                                  playing ? tr("Pause") : tr("Play"));
    QAction* next = menu.addAction(Theme::breezeIcon("media-skip-forward"), tr("Next"));
    QAction* stop = menu.addAction(Theme::breezeIcon("media-playback-stop"), tr("Stop"));
    menu.addSeparator();
    QAction* shuffle = menu.addAction(Theme::breezeIcon("media-playlist-shuffle"), tr("Shuffle"));
    shuffle->setCheckable(true);
    shuffle->setChecked(m_player && m_player->shuffle());
    QAction* repeat = menu.addAction(Theme::breezeIcon("media-repeat-all"), tr("Repeat"));
    repeat->setCheckable(true);
    repeat->setChecked(m_player && m_player->repeat() != PlayerController::Repeat::Off);
    QAction* remaining = menu.addAction(Theme::breezeIcon("chronometer"), tr("Show Remaining Time"));
    remaining->setCheckable(true);
    remaining->setChecked(m_showRemaining);
    QAction* shadedAct = menu.addAction(Theme::breezeIcon("view-restore"), tr("Shade Mode"));
    shadedAct->setCheckable(true);
    shadedAct->setChecked(m_shaded);
    QAction* top = menu.addAction(Theme::breezeIcon("window-keep-above"), tr("Always on Top"));
    top->setCheckable(true);
    top->setChecked(m_alwaysOnTop);
    menu.addSeparator();
    QAction* plAct = menu.addAction(Theme::breezeIcon("view-media-playlist"), tr("Playlist Editor"));
    plAct->setCheckable(true);
    plAct->setChecked(m_playlistShown);
    QAction* eqAct = menu.addAction(Theme::breezeIcon("view-media-equalizer"), tr("Equalizer"));
    eqAct->setCheckable(true);
    eqAct->setChecked(m_eqShown);

    connect(prev, &QAction::triggered, this, [this] { if (m_player) m_player->previous(); });
    connect(play, &QAction::triggered, this, [this] { if (m_player) m_player->togglePlayPause(); });
    connect(next, &QAction::triggered, this, [this] { if (m_player) m_player->next(); });
    connect(stop, &QAction::triggered, this, [this] { if (m_player) m_player->stop(); });
    connect(shuffle, &QAction::toggled, this, [this](bool on) { if (m_player) m_player->setShuffle(on); });
    connect(repeat, &QAction::triggered, this, [this] { activateHit(Hit::Repeat); });
    connect(remaining, &QAction::triggered, this, [this] { toggleRemainingTime(); });
    connect(shadedAct, &QAction::triggered, this, [this] { setShaded(!m_shaded); });
    connect(top, &QAction::toggled, this, [this](bool on) { setAlwaysOnTop(on); });
    connect(plAct, &QAction::triggered, this, &WinampWindow::togglePlaylist);
    connect(eqAct, &QAction::triggered, this, &WinampWindow::toggleEqualizer);

    menu.exec(globalPos);
}

void WinampWindow::onSeekTick() {
    // seek_timeout Audacious: setelah SEEK_THRESHOLD 200 ms, posisi slider
    // 0..219 bergerak 1 unit per SEEK_SPEED 50 ms dari posisi saat tekan.
    // Tick hanya memajukan posisi pending + teks status; seek di lepas tombol
    // (seek_release -> mainwin_position_release_cb), tidak live per tick.
    static constexpr qint64 kSeekThreshold = 200;
    static constexpr qint64 kSeekSpeed = 50;
    if (!m_seekActive || !m_player || m_durationMs <= 0) return;
    const qint64 held = m_seekClock.elapsed();
    if (held < kSeekThreshold) return;
    int pos = int(m_seekStartPos + (m_seekRew ? -held / kSeekSpeed : held / kSeekSpeed));
    pos = qBound(0, pos, 219);
    m_seekMoved = true;
    m_posPending = pos;
    const qint64 lenSec = m_durationMs / 1000;
    const qint64 tSec = qint64(pos) * m_durationMs / 219 / 1000;
    setStatusText(QStringLiteral("Seek to %1:%2 / %3:%4")
                      .arg(tSec / 60).arg(tSec % 60, 2, 10, QLatin1Char('0'))
                      .arg(lenSec / 60).arg(lenSec % 60, 2, 10, QLatin1Char('0')),
                  -1);
    update();
}

void WinampWindow::openPlaybackMenu(const QPoint& globalPos) {
    // Padanan kecil UI_MENU_PLAYBACK Audacious (mainwin_playback_rpress).
    QMenu menu(this);
    const bool playing = m_player && m_player->isPlaying();
    QAction* prev = menu.addAction(Theme::breezeIcon("media-skip-backward"), tr("Previous"));
    QAction* play = menu.addAction(Theme::breezeIcon(playing ? "media-playback-pause" : "media-playback-start"),
                                  playing ? tr("Pause") : tr("Play"));
    QAction* next = menu.addAction(Theme::breezeIcon("media-skip-forward"), tr("Next"));
    QAction* stop = menu.addAction(Theme::breezeIcon("media-playback-stop"), tr("Stop"));
    connect(prev, &QAction::triggered, this, [this] { if (m_player) m_player->previous(); });
    connect(play, &QAction::triggered, this, [this] { if (m_player) m_player->togglePlayPause(); });
    connect(next, &QAction::triggered, this, [this] { if (m_player) m_player->next(); });
    connect(stop, &QAction::triggered, this, [this] { if (m_player) m_player->stop(); });
    menu.exec(globalPos);
}
