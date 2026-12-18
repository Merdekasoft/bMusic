#include "WinampPlaylistWindow.h"

#include "AudioFormats.h"
#include "PlayerController.h"
#include "RadioView.h"
#include "SongInfoDialog.h"
#include "Theme.h"
#include "Track.h"
#include "TrackLibrary.h"
#include "WinampFrame.h"
#include "WinampWindow.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMenu>
#include <QLineEdit>
#include <QMouseEvent>
#include <QMimeData>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QToolTip>
#include <QVBoxLayout>
#include <QTextStream>
#include <QUrl>
#include <QSettings>
#include <QWheelEvent>

#include <algorithm>
#include <functional>

namespace {
// Geometri jendela playlist Winamp Classic. Ukuran bawaan 275x232
// (skins_cfg.cc), tapi jendela bisa diubah ukurannya seperti Audacious:
// snap lebar 25, tinggi 29, minimum 275x116 (PLAYLISTWIN_* di playlistwin.cc).
// Frame atas 20 px, bawah 38 px, sisi 12/19 px seperti skins-qt/skin.cc.
constexpr int kDefW = 275;
constexpr int kDefH = 232;
constexpr int kMinW = 275;   // MAINWIN_WIDTH
constexpr int kMinH = 116;   // MAINWIN_HEIGHT
constexpr int kSnapW = 25;
constexpr int kSnapH = 29;
constexpr int kListX = 12;
constexpr int kListY = 20;
constexpr int kSbW = 8;
constexpr int kThumbH = 18;
constexpr int kTitleH = 20;

}  // namespace

WinampPlaylistWindow::WinampPlaylistWindow(PlayerController* player, TrackLibrary* library, QWidget* parent)
    // Pola persis Window WINDOW_PLAYLIST di Audacious skins-qt (window.cc):
    // Qt::Dialog + Frameless, tanpa parent. Tipe Dialog membuat jendela ini
    // tidak muncul sendiri di task manager; hanya pemutar yang muncul.
    : QWidget(parent), m_player(player), m_library(library) {
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setWindowTitle(tr("Playlist Editor"));
    setWindowRole(QStringLiteral("playlist"));
    setObjectName(QStringLiteral("winampPlaylistWindow"));
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    // Keyboard playlist Audacious (handle_keypress): fokus kuat agar
    // panah/Home/End/Return/Delete bekerja saat jendela ini aktif.
    setFocusPolicy(Qt::StrongFocus);
    setAcceptDrops(true);  // drop berkas ke daftar (playlistwin.cc Audacious)

    m_pledit.load(QStringLiteral(":/winamp-refugee/pledit.png"));
    {
        QPixmap textPm(QStringLiteral(":/winamp-refugee/text.png"));
        m_text = winamp::fontPixmap(textPm);
    }
    // Font playlist di Audacious skins-qt adalah font Qt biasa, bukan bitmap:
    // skins_cfg.cc default "playlist_font" = "Sans Bold 8", dipakai
    // PlaylistWidget::set_font() lewat qfont_from_string() (font-entry.cc).
    m_font.setFamily(QStringLiteral("Sans"));
    m_font.setPointSize(8);
    m_font.setWeight(QFont::Bold);
    m_rowHeight = QFontMetrics(m_font).height();

    // Warna teks dan latar daftar dari pledit.txt skin (format Winamp 2.x).
    QFile ini(QStringLiteral(":/winamp-refugee/pledit.txt"));
    if (ini.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&ini);
        while (!in.atEnd()) {
            const QString line = in.readLine().trimmed();
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq <= 0) continue;
            const QString key = line.left(eq).trimmed().toLower();
            const QColor c(line.mid(eq + 1).trimmed());
            if (key == QStringLiteral("normal") && c.isValid()) m_normalColor = c;
            else if (key == QStringLiteral("normalbg") && c.isValid()) m_bgColor = c;
            else if (key == QStringLiteral("selectedbg") && c.isValid()) m_selColor = c;
            else if (key == QStringLiteral("current") && c.isValid()) m_curColor = c;
        }
    }

    m_timer.setInterval(300);
    connect(&m_timer, &QTimer::timeout, this, &WinampPlaylistWindow::refresh);
    m_timer.start();

    // Gulir sinfo shade (TextBox bitmap Audacious): teks bergerak saat
    // playlist dalam mode shade, seperti playlistwin_sinfo.
    m_sinfoTimer.setInterval(100);
    connect(&m_sinfoTimer, &QTimer::timeout, this, [this] { advanceSinfo(); });

    // Tooltip info baris setelah jeda sebentar (filepopup Audacious).
    m_hoverTimer.setSingleShot(true);
    m_hoverTimer.setInterval(700);
    connect(&m_hoverTimer, &QTimer::timeout, this, [this] {
        if (m_hoverRow < 0 || m_hoverRow >= m_labels.size() || m_resizing || m_sbDrag ||
            m_dragMode != DragMode::None)
            return;
        QString text;
        if (m_view == 1 && m_hoverRow < m_radioRows.size()) {
            const RadioStation& s = m_radioRows.at(m_hoverRow);
            text = s.city.isEmpty() ? s.name : QStringLiteral("%1 - %2").arg(s.name, s.city);
        } else if (m_view == 0 && m_hoverRow < m_paths.size()) {
            const QString path = m_paths.at(m_hoverRow);
            text = m_labels.at(m_hoverRow);
            if (m_library) {
                if (const Track* t = m_library->findByPath(path)) {
                    if (!t->genre.isEmpty()) text += QStringLiteral("\n%1").arg(t->genre);
                    const QString d = rowDurationText(m_hoverRow);
                    if (!d.isEmpty()) text += QStringLiteral("  (%1)").arg(d);
                }
            }
            text += QStringLiteral("\n%1").arg(QFileInfo(path).fileName());
        }
        if (!text.isEmpty())
            QToolTip::showText(mapToGlobal(m_hoverPos) + QPoint(12, 12), text, this);
    });

    if (m_player) {
        connect(m_player, &PlayerController::currentChanged, this, [this] { refresh(); });
        connect(m_player, &PlayerController::queueChanged, this, [this] { refresh(); });
        connect(m_player, &PlayerController::playingChanged, this, [this] { refresh(); });
    }
    {
        QSettings s;
        m_shaded = s.value(QStringLiteral("winamp/shadedPlaylist"), false).toBool();
        m_showRemaining = s.value(QStringLiteral("winamp/showRemaining"), false).toBool();
        // Ukuran tersimpan dari resize sebelumnya (playliswin_resize Audacious:
        // lebar snap 25 dari 275, tinggi snap 29 dari 116).
        int w = s.value(QStringLiteral("winamp/playlistW"), kDefW).toInt();
        int h = s.value(QStringLiteral("winamp/playlistH"), kDefH).toInt();
        m_w = qMax(kMinW, kMinW + ((w - kMinW) / kSnapW) * kSnapW);
        m_h = qMax(kMinH, kMinH + ((h - kMinH) / kSnapH) * kSnapH);
    }
    resize(m_w, m_shaded ? 14 : m_h);
    if (m_shaded) m_sinfoTimer.start();
    refresh();
}

void WinampPlaylistWindow::setShaded(bool shaded) {
    // Pola Audacious skins-qt (view_apply_playlist_shaded): tinggi 14 px,
    // gambar dari skin_draw_playlistwin_shaded di pledit.png.
    if (m_shaded == shaded) return;
    m_shaded = shaded;
    resize(m_w, m_shaded ? 14 : m_h);
    QSettings s;
    s.setValue(QStringLiteral("winamp/shadedPlaylist"), m_shaded);
    if (m_shaded) { m_sinfoOffset = 0; m_sinfoTimer.start(); }
    else m_sinfoTimer.stop();
    update();
}

QString WinampPlaylistWindow::rowDurationText(int row) const {
    if (m_view == 1 || !m_library || row < 0 || row >= m_paths.size()) return {};
    const Track* t = m_library->findByPath(m_paths.at(row));
    if (!t || t->durationMs <= 0) return {};
    const qint64 total = t->durationMs / 1000;
    const qint64 minutes = total / 60;
    const qint64 seconds = total % 60;
    return QStringLiteral("%1:%2").arg(minutes).arg(seconds, 2, 10, QLatin1Char('0'));
}

QString WinampPlaylistWindow::shadedInfoText() const {
    // update_rollup_text Audacious: judul terformat + " (durasi)" bila ada;
    // tanpa nomor urutan (show_numbers_in_pl default FALSE).
    if (m_current < 0 || m_current >= m_labels.size()) return {};
    QString s = m_labels.at(m_current);
    const QString d = rowDurationText(m_current);
    if (!d.isEmpty()) s += QStringLiteral(" (%1)").arg(d);
    return s;
}

void WinampPlaylistWindow::advanceSinfo() {
    // Gulir satu arah seperti TextBox Audacious (autoscroll saat shade).
    const QString text = shadedInfoText();
    const int avail = m_w - 35;
    const int total = text.size() * 5;
    if (total <= avail) { if (m_sinfoOffset != 0) { m_sinfoOffset = 0; update(); } return; }
    m_sinfoOffset += 1;
    if (m_sinfoOffset >= total) m_sinfoOffset = 0;
    update();
}

void WinampPlaylistWindow::setQueueProvider(std::function<QStringList()> provider) {
    m_provider = std::move(provider);
    refresh();
}

void WinampPlaylistWindow::refresh() {
    // Antrean yang sama dengan bMusic: PlayerController::order(). Saat antrean
    // belum ada (mis. baru buka aplikasi), pakai daftar lagu yang tampil di
    // jendela bMusic supaya playlist tidak kosong.
    QStringList order = m_player ? m_player->order() : QStringList();
    if (order.isEmpty() && m_provider) order = m_provider();
    // MP3 dan radio TIDAK digabung: daftar menampilkan salah satu secara
    // bergantian (m_view 0 = MP3 saja, 1 = radio saja). m_paths dan
    // m_radioRows tetap disimpan terpisah; rebuildRows() hanya memuat yang
    // sedang tampil ke m_labels.
    QVector<RadioStation> radios;
    if (m_radioProvider) {
        for (const RadioStation& s : m_radioProvider()) {
            if (!s.streamUrl.isEmpty()) radios.append(s);
        }
    }
    const QString current = m_player ? m_player->currentPath() : QString();
    const bool live = m_player && m_player->isLiveStream();
    const QString nowUrl = live ? m_player->liveUrl() : QString();
    const int fileIndex = live ? -1 : order.indexOf(current);
    int radioIndex = -1;
    if (live && !nowUrl.isEmpty()) {
        for (int i = 0; i < radios.size(); ++i) {
            if (radios.at(i).streamUrl == nowUrl) { radioIndex = i; break; }
        }
    }
    auto radioIds = [](const QVector<RadioStation>& v) {
        QStringList ids;
        ids.reserve(v.size());
        for (const RadioStation& s : v) ids.append(s.id);
        return ids;
    };
    if (order != m_paths || radioIds(radios) != radioIds(m_radioRows)) {
        m_paths = order;
        m_radioRows = radios;
        rebuildRows();
    }
    if (fileIndex != m_nowFileIndex || radioIndex != m_nowRadioIndex) {
        m_nowFileIndex = fileIndex;
        m_nowRadioIndex = radioIndex;
        m_current = (m_view == 1) ? radioIndex : fileIndex;
        update();
    }
    m_nowRadioUrl = nowUrl;
    update();
}

void WinampPlaylistWindow::rebuildRows() {
    // Hanya satu daftar yang dimuat: MP3 saja atau radio saja (bergantian).
    m_labels.clear();
    if (m_view == 1) {
        m_labels.reserve(m_radioRows.size());
        for (const RadioStation& s : m_radioRows) {
            const QString label = s.city.isEmpty() ? s.name
                          : QStringLiteral("%1 - %2").arg(s.name, s.city);
            m_labels.append(label);
        }
    } else {
        m_labels.reserve(m_paths.size());
        for (int i = 0; i < m_paths.size(); ++i) m_labels.append(rowLabel(m_paths.at(i), i));
    }
    m_current = (m_view == 1) ? m_nowRadioIndex : m_nowFileIndex;
    for (auto it = m_selectedRows.begin(); it != m_selectedRows.end();) {
        if (*it >= m_labels.size()) it = m_selectedRows.erase(it);
        else ++it;
    }
    clampScroll();
}

void WinampPlaylistWindow::setView(int view) {
    // Ganti tampilan bergantian: daftar MP3 <-> daftar radio. Isi daftar
    // diganti seluruhnya, tidak pernah digabung.
    if (view == m_view) {
        clampScroll();
        update();
        return;
    }
    m_view = view;
    m_selectedRows.clear();
    m_first = 0;
    rebuildRows();
    update();
}

QString WinampPlaylistWindow::rowLabel(const QString& path, int index) const {
    (void) index;
    QString title;
    QString artist;
    QString album;
    if (m_library) {
        if (const Track* t = m_library->findByPath(path)) {
            title = t->title;
            artist = t->artist;
            album = t->album;
        }
    }
    if (title.isEmpty()) title = QFileInfo(path).completeBaseName();
    // Format judul Audacious (generic_title_format): artis - album - judul.
    // Angka urutan tidak ditampilkan: default Audacious show_numbers_in_pl=FALSE.
    QStringList parts;
    if (!artist.isEmpty()) parts.append(artist);
    if (!album.isEmpty()) parts.append(album);
    parts.append(title);
    return parts.join(QStringLiteral(" - "));
}

void WinampPlaylistWindow::clampScroll() {
    const int visible = listH() / m_rowHeight;
    const int maxFirst = qMax(0, m_labels.size() - visible);
    m_first = qBound(0, m_first, maxFirst);
}

int WinampPlaylistWindow::rowAt(const QPoint& pt) const {
    if (!QRect(kListX, kListY, listW(), listH()).contains(pt)) return -1;
    const int row = m_first + (pt.y() - kListY) / m_rowHeight;
    return (row >= 0 && row < m_labels.size()) ? row : -1;
}

void WinampPlaylistWindow::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.fillRect(rect(), m_bgColor);

    if (m_shaded) {
        // Mode shade Audacious (skin_draw_playlistwin_shaded): pojok kiri
        // (72,42) 25x14, tile (72,57), pojok kanan fokus (99,42) / tidak
        // (99,57) 50x14, tombol shade (128,45 / 150,42) dan close
        // (138,45 / 52,42) dari pledit.png, sinfo di (4,4).
        const bool focus = isActiveWindow();
        if (!m_pledit.isNull()) {
            p.drawPixmap(QRect(0, 0, 25, 14), m_pledit, QRect(72, 42, 25, 14));
            for (int x = 25; x + 25 <= m_w - 50; x += 25)
                p.drawPixmap(QRect(x, 0, 25, 14), m_pledit, QRect(72, 57, 25, 14));
            p.drawPixmap(QRect(m_w - 50, 0, 50, 14), m_pledit,
                         QRect(99, focus ? 42 : 57, 50, 14));
            p.drawPixmap(shadeRect(), m_pledit,
                         QRect(m_shadePressed ? 150 : 128, m_shadePressed ? 42 : 45, 9, 9));
            p.drawPixmap(closeRect(), m_pledit,
                         QRect(m_closePressed ? 52 : 138, m_closePressed ? 42 : 45, 9, 9));
        }
        // Sinfo shade: TextBox bitmap skin di (4,4) lebar w-35, menggulir
        // bila teks panjang (Audacious playlistwin_sinfo), bukan font Qt.
        if (!m_text.isNull()) {
            const QString label = shadedInfoText();
            const int avail = m_w - 35;
            if (!label.isEmpty()) {
                const int total = label.size() * 5;
                p.save();
                p.setClipRect(QRect(4, 4, avail, 6));
                winamp::drawBitmapText(p, m_text, QPoint(4 - m_sinfoOffset, 4), label);
                if (total > avail) {
                    const int span = total + 20;
                    const int off = m_sinfoOffset % span;
                    if (off != m_sinfoOffset)
                        winamp::drawBitmapText(p, m_text, QPoint(4 - off, 4), label);
                }
                p.restore();
            }
        }
        return;
    }

    if (!m_pledit.isNull()) {
        // Frame atas: sudut kiri, judul, sudut kanan, petak tile.
        p.drawPixmap(QRect(0, 0, 25, 20), m_pledit, QRect(0, 0, 25, 20));
        p.drawPixmap(QRect((m_w - 100) / 2, 0, 100, 20), m_pledit, QRect(26, 0, 100, 20));
        p.drawPixmap(QRect(m_w - 25, 0, 25, 20), m_pledit, QRect(153, 0, 25, 20));
        // Petak tile di kiri dan kanan judul, sama dengan skin.cc Audacious.
        // Jumlah petak: c = (lebar - 150) / 25; sisanya dibelah dua di kiri/kanan.
        const int tiles = (m_w - (100 + 25 + 25)) / 25;
        for (int i = 0; i < tiles / 2; ++i) {
            p.drawPixmap(QRect(25 + i * 25, 0, 25, 20), m_pledit, QRect(127, 0, 25, 20));
            p.drawPixmap(QRect((m_w + 100) / 2 + i * 25, 0, 25, 20), m_pledit,
                         QRect(127, 0, 25, 20));
        }
        if (tiles & 1) {
            // Sisa satu petak: separuh di kiri judul, separuh di kanan.
            p.drawPixmap(QRect((tiles / 2) * 25 + 25, 0, 12, 20), m_pledit, QRect(127, 0, 12, 20));
            p.drawPixmap(QRect(m_w / 2 + (tiles / 2) * 25 + 50, 0, 13, 20), m_pledit,
                         QRect(127, 0, 13, 20));
        }
        // Frame bawah Audacious (skin_draw_playlistwin_frame_bottom): menu
        // (125 px), petak tile (179,0) 25x38, jendela visualisasi 75x38
        // (205,0) bila lebar cukup, lalu tombol putar (150 px).
        {
            int c = (m_w - 275) / 25;
            if (c >= 3) {
                c -= 3;
                // Visualisasi 75x38 hanya bila sprite cukup lebar (Refugee pledit.png).
                p.drawPixmap(QRect(m_w - (150 + 75), m_h - 38, 75, 38), m_pledit, QRect(205, 0, 75, 38));
            }
            p.drawPixmap(QRect(0, m_h - 38, 125, 38), m_pledit, QRect(0, 72, 125, 38));
            p.drawPixmap(QRect(m_w - 150, m_h - 38, 150, 38), m_pledit, QRect(126, 72, 150, 38));
            for (int i = 0; i < c; ++i)
                p.drawPixmap(QRect(125 + i * 25, m_h - 38, 25, 38), m_pledit, QRect(179, 0, 25, 38));
        }
        // Sisi kiri dan kanan.
        for (int i = 0; i < (m_h - 58) / 29; ++i) {
            p.drawPixmap(QRect(0, 20 + i * 29, 12, 29), m_pledit, QRect(0, 42, 12, 29));
            p.drawPixmap(QRect(m_w - 19, 20 + i * 29, 19, 29), m_pledit, QRect(32, 42, 19, 29));
        }
        // Tombol shade dan close dari pledit.png (posisi Audacious).
        p.drawPixmap(shadeRect(), m_pledit,
                     QRect(m_shadePressed ? 62 : 157, m_shadePressed ? 42 : 3, 9, 9));
        p.drawPixmap(closeRect(), m_pledit,
                     QRect(m_closePressed ? 52 : 167, m_closePressed ? 42 : 3, 9, 9));
    }

    // Daftar lagu: font Qt Sans Bold 8 pt, warna dari pledit.txt, sama
    // dengan PlaylistWidget::draw() di Audacious skins-qt. Judul di kiri
    // (di-elide agar tidak menimpa durasi), durasi di kanan bila metadata
    // durasi tersedia. Tanpa angka urutan: show_numbers_in_pl=FALSE default.
    p.setFont(m_font);
    const QFontMetrics fm(m_font);
    auto durationText = [&](int row) -> QString { return rowDurationText(row); };
    p.fillRect(QRect(kListX, kListY, listW(), listH()), m_bgColor);
    p.save();
    p.setClipRect(QRect(kListX, kListY, listW(), listH()));
    const int visible = listH() / m_rowHeight;
    int durationWidth = 0;
    for (int i = 0; i < visible && m_first + i < m_labels.size(); ++i) {
        const QString d = durationText(m_first + i);
        if (!d.isEmpty()) durationWidth = qMax(durationWidth, fm.horizontalAdvance(d));
    }
    const int durationColumn = durationWidth > 0 ? durationWidth + 6 : 0;
    const int titleWidth = qMax(0, listW() - 6 - durationColumn);
    for (int i = 0; i < visible; ++i) {
        const int row = m_first + i;
        if (row >= m_labels.size()) break;
        const int y = kListY + i * m_rowHeight;
        const QRect rowRect(kListX, y, listW(), m_rowHeight);
        if (m_selectedRows.contains(row)) p.fillRect(rowRect, m_selColor);
        // Garis fokus baris keyboard (PlaylistWidget Audacious), putus-putus.
        if (row == m_focusRow && hasFocus()) {
            p.save();
            p.setPen(QPen(m_curColor, 1, Qt::DashLine));
            p.drawRect(rowRect.adjusted(0, 0, -1, -1));
            p.restore();
        }
        p.setPen(row == m_current ? m_curColor : m_normalColor);
        const QString title = fm.elidedText(m_labels.at(row), Qt::ElideRight, titleWidth);
        p.drawText(kListX + 3, y, titleWidth, m_rowHeight,
                   Qt::AlignLeft | Qt::AlignVCenter, title);
        const QString d = durationText(row);
        if (!d.isEmpty())
            p.drawText(kListX + 3 + titleWidth, y, durationColumn, m_rowHeight,
                       Qt::AlignRight | Qt::AlignVCenter, d);
    }
    p.restore();

    // Scrollbar: jalur tile + thumb.
    if (!m_pledit.isNull()) {
        for (int y = kListY; y < kListY + listH(); y += 29)
            p.drawPixmap(QRect(sbX(), y, kSbW, 29), m_pledit, QRect(36, 42, kSbW, 29));
        const int visible = listH() / m_rowHeight;
        const int maxFirst = qMax(0, m_labels.size() - visible);
        const int travel = listH() - kThumbH;
        const int thumbY = kListY + (maxFirst > 0 ? travel * m_first / maxFirst : 0);
        p.drawPixmap(QRect(sbX(), thumbY, kSbW, kThumbH), m_pledit,
                     QRect(m_sbDrag ? 61 : 52, 53, kSbW, kThumbH));
    }

    // Teks bawah Audacious (playlistwin.cc): waktu putar di (w-82,h-15)
    // dan (w-64,h-15), info "terpilih/total" di (w-143,h-28), bitmap skin.
    if (!m_text.isNull() && m_player && m_view == 0) {
        const qint64 pos = m_player->positionMs();
        qint64 dur = 0;
        if (m_view == 0 && m_current >= 0 && m_current < m_paths.size() && m_library) {
            const Track* cur = m_library->findByPath(m_paths.at(m_current));
            if (cur) dur = cur->durationMs;
        }
        const QString t = winamp::formatTimeText(pos, dur, m_showRemaining);
        winamp::drawBitmapText(p, m_text, QPoint(m_w - 82, m_h - 15), t.left(3));
        winamp::drawBitmapText(p, m_text, QPoint(m_w - 64, m_h - 15), t.mid(4));
        auto fmtLen = [](qint64 ms) -> QString {
            // str_format_time Audacious tanpa leading zero: "m:ss".
            const qint64 total = qMax<qint64>(0, ms) / 1000;
            const qint64 minutes = total / 60;
            const qint64 seconds = total % 60;
            return QStringLiteral("%1:%2").arg(minutes).arg(seconds, 2, 10, QLatin1Char('0'));
        };
        qint64 selMs = 0;
        qint64 totMs = 0;
        bool anyDur = false;
        for (int i = 0; i < m_paths.size(); ++i) {
            const QString d = rowDurationText(i);
            if (d.isEmpty()) continue;
            anyDur = true;
            const Track* tr = m_library ? m_library->findByPath(m_paths.at(i)) : nullptr;
            const qint64 ms = tr ? tr->durationMs : 0;
            totMs += ms;
            if (m_selectedRows.contains(i)) selMs += ms;
        }
        if (anyDur) {
            if (m_selectedRows.isEmpty()) selMs = totMs;
            const QString info = QStringLiteral("%1/%2").arg(fmtLen(selMs), fmtLen(totMs));
            winamp::drawBitmapText(p, m_text, QPoint(m_w - 143, m_h - 28), info);
        }
    }
}

void WinampPlaylistWindow::mousePressEvent(QMouseEvent* e) {
    setFocus(Qt::MouseFocusReason);
    if (e->button() == Qt::RightButton) {
        // Klik kanan: di atas baris = menu konteks baris; di luar baris =
        // menu playlist umum (playlist-widget.cc Audacious).
        const int row = rowAt(e->position().toPoint());
        if (row >= 0) {
            m_focusRow = row;
            m_anchorRow = row;
            if (!m_selectedRows.contains(row)) {
                m_selectedRows.clear();
                m_selectedRows.insert(row);
            }
            update();
            openRowContextMenu(e->globalPosition().toPoint(), row);
        } else {
            openLoadListMenu();
        }
        e->accept();
        return;
    }
    if (e->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(e);
        return;
    }
    const QPoint pt = e->pos();
    // Pegangan resize Audacious (DragHandle): sudut kanan bawah 20x20,
    // atau (w-31,0) 9x14 saat shade. Cek paling awal agar tidak tertukar
    // dengan tombol/tidak memulai geser jendela.
    if (resizeHandleRect().contains(pt)) {
        m_resizing = true;
        m_resizeBaseW = m_w;
        m_resizeBaseH = m_h;
        m_resizeStart = e->globalPosition().toPoint();
        e->accept();
        return;
    }
    m_shadePressed = shadeRect().contains(pt);
    m_closePressed = closeRect().contains(pt);
    // Klik teks waktu bawah: ubah mode waktu, seperti Audacious.
    if (!m_shaded && (QRect(m_w - 82, m_h - 15, 15, 7).contains(pt)
                      || QRect(m_w - 64, m_h - 15, 10, 7).contains(pt))) {
        m_showRemaining = !m_showRemaining;
        QSettings s;
        s.setValue(QStringLiteral("winamp/showRemaining"), m_showRemaining);
        update();
        return;
    }
    if (shadeRect().contains(pt)) {
        setShaded(!m_shaded);
        update();
        return;
    }
    if (closeRect().contains(pt)) {
        hide();
        return;
    }
    if (pt.y() < kTitleH) {
        // Geser jendela lewat titlebar (kecuali tombol di kanan).
        if (pt.x() < m_w - 26) {
            // Pola Audacious skins-qt: tekan kiri pada latar mulai geser,
            // dilakukan WinampFrame (dock_move_start).
            if (m_coordinator)
                m_coordinator->beginWindowDrag(this, e->globalPosition().toPoint());
        }
        return;
    }
    if (pt.x() >= sbX() && pt.y() >= kListY && pt.y() < kListY + listH()) {
        m_sbDrag = true;
        const int visible = listH() / m_rowHeight;
        const int maxFirst = qMax(0, m_labels.size() - visible);
        const int travel = listH() - kThumbH;
        m_first = travel > 0 ? qBound(0, (pt.y() - kListY - kThumbH / 2) * maxFirst / travel, maxFirst) : 0;
        update();
        return;
    }
    // Tombol baris bawah dan transport.
    if (addRect().contains(pt)) {
        addFiles();
        return;
    }
    if (subRect().contains(pt)) {
        removeSelected();
        return;
    }
    if (selRect().contains(pt)) {
        toggleSelectAll();
        return;
    }
    if (miscRect().contains(pt)) {
        openMiscMenu();
        return;
    }
    if (listRect().contains(pt)) {
        openLoadListMenu();
        return;
    }
    if (prevRect().contains(pt)) {
        if (m_player) m_player->previous();
        return;
    }
    if (playRect().contains(pt)) {
        if (m_player) m_player->play();
        return;
    }
    if (pauseRect().contains(pt)) {
        if (m_player) m_player->pause();
        return;
    }
    if (stopRect().contains(pt)) {
        if (m_player) m_player->stop();
        return;
    }
    if (nextRect().contains(pt)) {
        if (m_player) m_player->next();
        return;
    }
    if (ejectRect().contains(pt)) {
        playFileDialog();
        return;
    }
    if (scrollUpRect().contains(pt)) {
        const int step = qMax(1, (listH() / m_rowHeight) / 3);
        m_first = qMax(0, m_first - step);
        update();
        return;
    }
    if (scrollDownRect().contains(pt)) {
        const int visible = listH() / m_rowHeight;
        m_first = qMin(qMax(0, m_labels.size() - visible), m_first + qMax(1, visible / 3));
        update();
        return;
    }

    const int row = rowAt(pt);
    if (row >= 0) {
        // Modifier mouse Audacious (playlist-widget.cc button_press):
        // tanpa mod = pilih satu + siap pindah baris (DRAG_MOVE);
        // Shift = rentang dari anchor; Ctrl = toggle baris.
        const bool shift = e->modifiers().testFlag(Qt::ShiftModifier);
        const bool ctrl = e->modifiers().testFlag(Qt::ControlModifier);
        m_focusRow = row;
        m_dragStartRow = row;
        m_dragLastRow = row;
        if (ctrl) {
            if (m_selectedRows.contains(row)) m_selectedRows.remove(row);
            else m_selectedRows.insert(row);
            m_dragMode = DragMode::SelectDrag;
        } else if (shift) {
            if (m_anchorRow < 0) m_anchorRow = row;
            selectRangeTo(row);
            m_dragMode = DragMode::SelectDrag;
        } else {
            m_anchorRow = row;
            m_selectedRows.clear();
            m_selectedRows.insert(row);
            m_dragMode = DragMode::MoveDrag;
        }
        update();
    }
}

void WinampPlaylistWindow::mouseMoveEvent(QMouseEvent* e) {
    if (m_resizing) {
        // resize_drag Audacious: ukuran dasar + offset global (+ snap/3),
        // lalu snap di applyPlaylistSize. Saat shade tinggi diabaikan.
        const QPoint g = e->globalPosition().toPoint();
        const int nw = m_resizeBaseW + (g.x() - m_resizeStart.x()) + kSnapW / 3;
        const int nh = m_resizeBaseH + (g.y() - m_resizeStart.y()) + kSnapH / 3;
        applyPlaylistSize(nw, nh);
        e->accept();
        return;
    }
    if (m_sbDrag) {
        const int visible = listH() / m_rowHeight;
        const int maxFirst = qMax(0, m_labels.size() - visible);
        const int travel = listH() - kThumbH;
        const int y = e->pos().y() - kListY - kThumbH / 2;
        m_first = travel > 0 ? qBound(0, y * maxFirst / travel, maxFirst) : 0;
        update();
        return;
    }
    if (m_dragMode == DragMode::SelectDrag) {
        const int row = rowAt(e->position().toPoint());
        if (row >= 0 && row != m_dragLastRow) {
            const bool ctrl = e->modifiers().testFlag(Qt::ControlModifier);
            if (ctrl) {
                // Toggle tiap baris yang dimasuki selama drag.
                if (m_selectedRows.contains(row)) m_selectedRows.remove(row);
                else m_selectedRows.insert(row);
            } else {
                selectRangeTo(row);
            }
            m_focusRow = row;
            m_dragLastRow = row;
            update();
        }
        return;
    }
    if (m_dragMode == DragMode::MoveDrag) {
        // Baris benar-benar dipindah saat tombol dilepas (moveSelectedToRow);
        // selama drag tidak mengubah apa pun, tooltip disembunyikan.
        QToolTip::hideText();
        m_hoverTimer.stop();
        return;
    }
    // Hover: jadwalkan tooltip info baris setelah jeda (filepopup).
    const int row = rowAt(e->position().toPoint());
    m_hoverPos = e->pos();
    if (row != m_hoverRow) {
        m_hoverRow = row;
        QToolTip::hideText();
        if (row >= 0) m_hoverTimer.start();
        else m_hoverTimer.stop();
    } else if (row >= 0) {
        m_hoverTimer.start();  // kursor diam di baris yang sama: jadwalkan ulang
    }
}

void WinampPlaylistWindow::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) {
        QWidget::mouseReleaseEvent(e);
        return;
    }
    if (m_resizing) {
        m_resizing = false;
        // Simpan ukuran logis (config.playlist_width/height Audacious).
        QSettings s;
        s.setValue(QStringLiteral("winamp/playlistW"), m_w);
        s.setValue(QStringLiteral("winamp/playlistH"), m_h);
        e->accept();
        return;
    }
    if (m_dragMode == DragMode::MoveDrag && m_view == 0) {
        const int target = rowAt(e->position().toPoint());
        if (target >= 0 && target != m_dragStartRow)
            moveSelectedToRow(target);  // DRAG_MOVE Audacious: shift_entries
    }
    m_dragMode = DragMode::None;
    m_dragStartRow = -1;
    m_dragLastRow = -1;
    m_sbDrag = false;
    m_shadePressed = false;
    m_closePressed = false;
    update();
}

    void WinampPlaylistWindow::mouseDoubleClickEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton && e->pos().y() < (m_shaded ? 14 : kTitleH)) {
        // Pola Audacious (MainWindow::button_press): klik ganda titlebar = shade.
        setShaded(!m_shaded);
        return;
    }
    if (e->button() == Qt::LeftButton) {
        const int row = rowAt(e->position().toPoint());
        if (row >= 0) {
            m_focusRow = row;
            m_anchorRow = row;
            m_selectedRows.clear();
            m_selectedRows.insert(row);
            if (m_view == 1) {
                // Tampilan radio: baris langsung indeks stasiun.
                if (m_radioPlayHandler && row < m_radioRows.size())
                    m_radioPlayHandler(m_radioRows.at(row));  // jalur radio iTunes
            } else if (m_player && row < m_paths.size()) {
                m_player->playQueue(m_paths, row);  // antrean yang sama dengan bMusic
            }
            update();
            return;
        }
    }
    QWidget::mouseDoubleClickEvent(e);
}

void WinampPlaylistWindow::wheelEvent(QWheelEvent* e) {
    const int delta = e->angleDelta().y();
    if (delta == 0) {
        QWidget::wheelEvent(e);
        return;
    }
    // Audacious PlWindow::scroll: geser sebesar rows/3 per langkah wheel
    // (bukan 3 baris tetap), arah mengikuti delta.
    const float d = -e->angleDelta().y() / 120.0f;
    if (d != 0.0f) {
        const int rows = qMax(1, listH() / m_rowHeight);
        m_first += int(d * rows / 3.0f);
    }
    clampScroll();
    e->accept();
}

// ---- Drop berkas ke daftar (playlistwin.cc drag_data_received) ----

void WinampPlaylistWindow::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls()) {
        e->acceptProposedAction();
        m_hoverTimer.stop();
    } else {
        QWidget::dragEnterEvent(e);
    }
}

void WinampPlaylistWindow::dragMoveEvent(QDragMoveEvent* e) {
    if (e->mimeData()->hasUrls()) e->acceptProposedAction();
    else QWidget::dragMoveEvent(e);
}

void WinampPlaylistWindow::dropEvent(QDropEvent* e) {
    if (!m_player || !e->mimeData()->hasUrls()) return;
    QStringList local;
    QUrl firstRemote;
    for (const QUrl& url : e->mimeData()->urls()) {
        if (url.isLocalFile()) local.append(url.toLocalFile());
        else if (!firstRemote.isValid()) firstRemote = url;
    }
    if (!local.isEmpty()) {
        QStringList supported;
        for (const QString& p : local)
            if (AudioFormats::isSupported(p)) supported.append(p);
        if (supported.isEmpty()) supported = local;
        if (m_view == 0 && m_player->hasQueue()) {
            const int row = rowAt(e->position().toPoint());
            m_player->insertIntoQueue(supported, row);  // -1 = akhir
        } else {
            m_player->appendToQueue(supported);
        }
        e->acceptProposedAction();
        refresh();
    } else if (firstRemote.isValid()) {
        m_player->playUrl(firstRemote);
        e->acceptProposedAction();
    }
}

void WinampPlaylistWindow::leaveEvent(QEvent* e) {
    m_hoverRow = -1;
    m_hoverTimer.stop();
    QToolTip::hideText();
    QWidget::leaveEvent(e);
}

void WinampPlaylistWindow::selectRangeTo(int row) {
    if (m_anchorRow < 0) m_anchorRow = row;
    m_selectedRows.clear();
    const int a = qMin(m_anchorRow, row);
    const int b = qMax(m_anchorRow, row);
    for (int i = a; i <= b && i < m_labels.size(); ++i) m_selectedRows.insert(i);
}

bool WinampPlaylistWindow::moveSelectedToRow(int target) {
    if (m_view == 1 || !m_player || m_selectedRows.isEmpty() || m_paths.size() < 2) return false;
    target = qBound(0, target, m_paths.size() - 1);
    bool moved = false;
    for (int guard = 0; guard < m_paths.size() + 1 && m_focusRow != target; ++guard) {
        const QStringList before = m_paths;
        moveSelectedRows(target > m_focusRow ? 1 : -1);
        if (m_paths == before) break;
        moved = true;
    }
    ensureFocusVisible();
    update();
    return moved;
}

QString WinampPlaylistWindow::rowMatchesText(int row) const {
    if (row < 0 || row >= m_labels.size()) return {};
    QString text = m_labels.at(row);
    if (m_view == 0 && row < m_paths.size()) {
        const QString path = m_paths.at(row);
        text += QLatin1Char(' ') + QFileInfo(path).fileName();
        if (m_library) {
            if (const Track* t = m_library->findByPath(path))
                text += QLatin1Char(' ') + t->genre;
        }
    }
    return text;
}

void WinampPlaylistWindow::openSearchDialog() {
    // Search and Select Audacious (search-select.cc), disederhanakan menjadi
    // satu kata kunci: cocokkan judul/artis/album/berkas, pilih semua cocok.
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Search and Select"));
    auto* layout = new QVBoxLayout(&dlg);
    auto* edit = new QLineEdit(&dlg);
    edit->setPlaceholderText(tr("Title, artist, album, or file name"));
    layout->addWidget(edit);
    auto* buttons = new QHBoxLayout();
    auto* selectBtn = new QPushButton(tr("Select Matches"), &dlg);
    auto* playBtn = new QPushButton(tr("Play First Match"), &dlg);
    auto* cancelBtn = new QPushButton(tr("Cancel"), &dlg);
    buttons->addWidget(selectBtn);
    buttons->addWidget(playBtn);
    buttons->addWidget(cancelBtn);
    layout->addLayout(buttons);
    int chosenRow = -1;
    auto findMatches = [&]() {
        const QString key = edit->text().trimmed();
        QVector<int> hits;
        if (key.isEmpty()) return hits;
        for (int i = 0; i < m_labels.size(); ++i)
            if (rowMatchesText(i).contains(key, Qt::CaseInsensitive)) hits.append(i);
        return hits;
    };
    connect(selectBtn, &QPushButton::clicked, &dlg, [&, this] {
        const QVector<int> hits = findMatches();
        if (!hits.isEmpty()) {
            m_selectedRows.clear();
            for (int h : hits) m_selectedRows.insert(h);
            m_focusRow = hits.first();
            m_anchorRow = hits.first();
            ensureFocusVisible();
            update();
        }
        dlg.accept();
    });
    connect(playBtn, &QPushButton::clicked, &dlg, [&, this] {
        const QVector<int> hits = findMatches();
        if (!hits.isEmpty()) chosenRow = hits.first();
        dlg.accept();
    });
    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    connect(edit, &QLineEdit::returnPressed, selectBtn, &QPushButton::click);
    edit->setFocus();
    dlg.exec();
    if (chosenRow >= 0) {
        m_selectedRows.clear();
        m_selectedRows.insert(chosenRow);
        m_focusRow = chosenRow;
        m_anchorRow = chosenRow;
        if (m_view == 1) {
            if (m_radioPlayHandler && chosenRow < m_radioRows.size())
                m_radioPlayHandler(m_radioRows.at(chosenRow));
        } else if (m_player && chosenRow < m_paths.size()) {
            m_player->playQueue(m_paths, chosenRow);
        }
        ensureFocusVisible();
        update();
    }
}

void WinampPlaylistWindow::showRowInfo(int row) {
    if (row < 0 || row >= m_labels.size()) return;
    // Baris MP3 memakai dialog Song Information milik bMusic (mode bMusic):
    // sampul, kolom tag yang bisa diubah, dan simpan ke berkas.
    if (m_view == 0 && row < m_paths.size()) {
        const QString path = m_paths.at(row);
        if (m_library && m_library->findByPath(path)) {
            if (SongInfoDialog::edit(this, m_library, path)) {
                refresh();
                update();
            }
            return;
        }
    }
    QString body;
    if (m_view == 1 && row < m_radioRows.size()) {
        const RadioStation& s = m_radioRows.at(row);
        body = QStringLiteral("%1\n%2\n%3").arg(s.name, s.city, s.streamUrl);
    } else if (m_view == 0 && row < m_paths.size()) {
        const QString path = m_paths.at(row);
        body = m_labels.at(row);
        if (m_library) {
            if (const Track* t = m_library->findByPath(path)) {
                if (!t->genre.isEmpty()) body += QStringLiteral("\n%1").arg(t->genre);
                const QString d = rowDurationText(row);
                if (!d.isEmpty()) body += QStringLiteral("\n%1").arg(d);
            }
        }
        body += QStringLiteral("\n%1").arg(path);
    }
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Song Information"));
    auto* layout = new QVBoxLayout(&dlg);
    auto* titleLabel = new QLabel(m_labels.value(row), &dlg);
    titleLabel->setWordWrap(true);
    layout->addWidget(titleLabel);
    auto* bodyLabel = new QLabel(body, &dlg);
    bodyLabel->setWordWrap(true);
    bodyLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(bodyLabel);
    auto* okBtn = new QPushButton(tr("OK"), &dlg);
    layout->addWidget(okBtn);
    connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    dlg.exec();
}

void WinampPlaylistWindow::openRowContextMenu(const QPoint& globalPos, int row) {
    // Padanan UI_MENU_PLAYLIST_CONTEXT Audacious (menus.cc): Song Info, Open
    // Containing Folder, Cut/Copy/Paste, Remove, Select All, Sort, Queue.
    QMenu menu(this);
    QAction* playAct = menu.addAction(Theme::breezeIcon("media-playback-start"), tr("Play"));
    QAction* infoAct = menu.addAction(Theme::breezeIcon("document-properties"), tr("Song Information"));
    QAction* folderAct = menu.addAction(Theme::breezeIcon("document-open-folder"), tr("Open Containing Folder"));
    folderAct->setEnabled(m_view == 0 && row < m_paths.size());
    menu.addSeparator();
    QAction* cutAct = menu.addAction(Theme::breezeIcon("edit-cut"), tr("Cut"));
    QAction* copyAct = menu.addAction(Theme::breezeIcon("edit-copy"), tr("Copy"));
    QAction* pasteAct = menu.addAction(Theme::breezeIcon("edit-paste"), tr("Paste"));
    pasteAct->setEnabled(m_view == 0 && QApplication::clipboard()->mimeData()->hasUrls());
    cutAct->setEnabled(m_view == 0);
    copyAct->setEnabled(m_view == 0);
    menu.addSeparator();
    QAction* removeAct = menu.addAction(Theme::breezeIcon("list-remove"), tr("Remove Selected"));
    removeAct->setEnabled(m_view == 0);
    QAction* selectAllAct = menu.addAction(Theme::breezeIcon("edit-select-all"), tr("Select All"));
    QAction* searchAct = menu.addAction(Theme::breezeIcon("edit-find"), tr("Search and Select..."));
    menu.addSeparator();
    QMenu* sortMenu = menu.addMenu(Theme::breezeIcon("view-sort-ascending"), tr("Sort"));
    QAction* byTitle = sortMenu->addAction(Theme::breezeIcon("view-sort-ascending"), tr("by Title"));
    QAction* byArtist = sortMenu->addAction(Theme::breezeIcon("view-sort-ascending"), tr("by Artist"));
    QAction* byFile = sortMenu->addAction(Theme::breezeIcon("view-sort-ascending"), tr("by File Name"));

    connect(playAct, &QAction::triggered, this, [this, row] {
        if (m_view == 1) {
            if (m_radioPlayHandler && row < m_radioRows.size())
                m_radioPlayHandler(m_radioRows.at(row));
        } else if (m_player && row < m_paths.size()) {
            m_player->playQueue(m_paths, row);
        }
    });
    connect(infoAct, &QAction::triggered, this, [this, row] { showRowInfo(row); });
    connect(folderAct, &QAction::triggered, this, [this, row] {
        if (row >= 0 && row < m_paths.size())
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(m_paths.at(row)).absolutePath()));
    });
    auto copySelection = [this] {
        QList<QUrl> urls;
        for (int r : m_selectedRows)
            if (r >= 0 && r < m_paths.size()) urls.append(QUrl::fromLocalFile(m_paths.at(r)));
        auto* mime = new QMimeData();
        mime->setUrls(urls);
        QApplication::clipboard()->setMimeData(mime);
    };
    connect(copyAct, &QAction::triggered, this, copySelection);
    connect(cutAct, &QAction::triggered, this, [this, copySelection] {
        copySelection();
        removeSelected();
    });
    connect(pasteAct, &QAction::triggered, this, [this] {
        if (!m_player) return;
        QStringList files;
        for (const QUrl& u : QApplication::clipboard()->mimeData()->urls())
            if (u.isLocalFile()) files.append(u.toLocalFile());
        m_player->appendToQueue(files);
        refresh();
    });
    connect(removeAct, &QAction::triggered, this, [this] { removeSelected(); });
    connect(selectAllAct, &QAction::triggered, this, [this] { toggleSelectAll(); });
    connect(searchAct, &QAction::triggered, this, [this] { openSearchDialog(); });
    connect(byTitle, &QAction::triggered, this, [this] { sortQueue(0); });
    connect(byArtist, &QAction::triggered, this, [this] { sortQueue(1); });
    connect(byFile, &QAction::triggered, this, [this] { sortQueue(2); });
    menu.exec(globalPos);
}

void WinampPlaylistWindow::addFiles() {
    if (!m_player) return;
    const QString start = m_paths.isEmpty() ? QString() : QFileInfo(m_paths.first()).absolutePath();
    const QStringList files = QFileDialog::getOpenFileNames(
        this, tr("Add Files"), start, AudioFormats::fileDialogFilter());
    if (files.isEmpty()) return;
    m_player->appendToQueue(files);
    refresh();
}

void WinampPlaylistWindow::removeSelected() {
    if (m_view == 1) return;  // tampilan radio: tidak ada berkas untuk dihapus di sini
    if (!m_player || m_selectedRows.isEmpty()) return;
    // Hapus dari baris paling bawah dulu supaya nomor baris lain tidak bergeser.
    // Hanya baris berkas yang bisa dihapus dari antrean; baris radio tidak
    // dihapus di sini (stasiun dikelola dari halaman Radio iTunes).
    QList<int> rows = m_selectedRows.values();
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    m_selectedRows.clear();
    for (int row : rows) {
        if (row >= 0 && row < m_paths.size()) m_player->removeFromQueue(row);
    }
    refresh();
}

void WinampPlaylistWindow::toggleSelectAll() {
    if (!m_selectedRows.isEmpty() && m_selectedRows.size() == m_labels.size()) {
        m_selectedRows.clear();
    } else {
        m_selectedRows.clear();
        for (int i = 0; i < m_labels.size(); ++i) m_selectedRows.insert(i);
    }
    update();
}

void WinampPlaylistWindow::openMiscMenu() {
    QMenu menu(this);
    QAction* byTitle = menu.addAction(Theme::breezeIcon("view-sort-ascending"), tr("Sort by Title"));
    QAction* byArtist = menu.addAction(Theme::breezeIcon("view-sort-ascending"), tr("Sort by Artist"));
    QAction* byFile = menu.addAction(Theme::breezeIcon("view-sort-ascending"), tr("Sort by File Name"));
    menu.addSeparator();
    QAction* searchAct = menu.addAction(Theme::breezeIcon("edit-find"), tr("Search and Select..."));

    connect(byTitle, &QAction::triggered, this, [this] { sortQueue(0); });
    connect(byArtist, &QAction::triggered, this, [this] { sortQueue(1); });
    connect(byFile, &QAction::triggered, this, [this] { sortQueue(2); });
    connect(searchAct, &QAction::triggered, this, [this] { openSearchDialog(); });

    menu.exec(mapToGlobal(miscRect().bottomLeft()));
}

void WinampPlaylistWindow::sortQueue(int mode) {
    if (m_view == 1) return;  // tampilan radio: sortir hanya untuk daftar MP3
    if (!m_player || m_paths.isEmpty()) return;
    QList<QPair<QString, QString>> items;  // (kunci urut, path)
    items.reserve(m_paths.size());
    for (const QString& path : m_paths) {
        QString key;
        if (mode != 2 && m_library) {
            if (const Track* t = m_library->findByPath(path)) key = (mode == 0) ? t->title : t->artist;
        }
        if (key.isEmpty()) key = QFileInfo(path).completeBaseName();
        // Urutan sekunder: nomor/urutan asli supaya hasil stabil.
        items.append({key.toLower(), path});
    }
    std::stable_sort(items.begin(), items.end(),
                     [](const QPair<QString, QString>& a, const QPair<QString, QString>& b) {
                         return a.first < b.first;
                     });
    QStringList sorted;
    sorted.reserve(items.size());
    for (const auto& it : items) sorted.append(it.second);
    m_player->setQueueOrder(sorted);
    refresh();
}

void WinampPlaylistWindow::setRadioProvider(std::function<QVector<RadioStation>()> provider) {
    m_radioProvider = std::move(provider);
    refresh();
}

void WinampPlaylistWindow::setRadioPlayHandler(std::function<void(const RadioStation&)> handler) {
    m_radioPlayHandler = std::move(handler);
}

void WinampPlaylistWindow::setRadioBrowseHandler(std::function<void()> handler) {
    m_radioBrowseHandler = std::move(handler);
}

// Menu tombol LIST: Music Playlist (tampilkan daftar MP3 saja, tanpa radio,
// dan geser ke lagu yang sedang diputar bila ada), Export Playlist, Import
// Playlist, Radio Playlist (tampilkan daftar radio saja, tanpa MP3), dan
// Browse Radio (dialog direktori online; stasiun yang disimpan muncul di
// daftar radio).
// MP3 dan radio bergantian, tidak digabung dalam satu daftar. Export/Import
// selalu bekerja pada daftar MP3 (m_paths), apa pun tampilan aktifnya.
void WinampPlaylistWindow::openLoadListMenu() {
    QMenu menu(this);
    QAction* musicAct = menu.addAction(Theme::breezeIcon("view-media-playlist"), tr("Music Playlist"));
    QAction* exportAct = menu.addAction(Theme::breezeIcon("document-export"), tr("Export Playlist"));
    QAction* importAct = menu.addAction(Theme::breezeIcon("document-import"), tr("Import Playlist"));
    QAction* radioAct = menu.addAction(Theme::breezeIcon("network-connect"), tr("Radio Playlist"));
    QAction* browseAct = menu.addAction(Theme::breezeIcon("document-open"), tr("Browse Radio"));
    musicAct->setEnabled(!m_paths.isEmpty());
    exportAct->setEnabled(!m_paths.isEmpty());
    radioAct->setEnabled(!m_radioRows.isEmpty());
    browseAct->setEnabled(static_cast<bool>(m_radioBrowseHandler));
    connect(musicAct, &QAction::triggered, this, [this] { showFilesView(); });
    connect(exportAct, &QAction::triggered, this, [this] { exportPlaylist(); });
    connect(importAct, &QAction::triggered, this, [this] { importPlaylist(); });
    connect(radioAct, &QAction::triggered, this, [this] { showRadioView(); });
    connect(browseAct, &QAction::triggered, this, [this] {
        if (m_radioBrowseHandler) m_radioBrowseHandler();
        showRadioView();
        refresh();
    });
    const QPoint topLeft = mapToGlobal(listRect().bottomLeft());
    menu.exec(QPoint(topLeft.x(), topLeft.y() - menu.sizeHint().height()));
}

void WinampPlaylistWindow::showFilesView() {
    // Music Playlist: tampilkan daftar MP3 saja (radio disembunyikan),
    // tidak digabung. Bila lagu sedang diputar, geser ke barisnya.
    setView(0);
    scrollToNowPlaying();
    update();
}

void WinampPlaylistWindow::showRadioView() {
    // Radio Playlist: tampilkan daftar radio saja (MP3 disembunyikan),
    // tidak digabung. Bila stasiun sedang diputar, daftar sudah menyorotnya
    // lewat m_nowRadioIndex; geser agar terlihat bila perlu.
    setView(1);
    scrollToNowPlaying();
    update();
}

void WinampPlaylistWindow::scrollToNowPlaying() {
    if (m_current < 0) return;
    const int visible = qMax(1, listH() / m_rowHeight);
    m_selectedRows.clear();
    m_selectedRows.insert(m_current);
    if (m_current < m_first)
        m_first = m_current;
    else if (m_current >= m_first + visible)
        m_first = m_current - visible + 1;
    clampScroll();
    update();
}

void WinampPlaylistWindow::exportPlaylist() {
    if (m_paths.isEmpty()) return;
    const QString start = m_paths.isEmpty() ? QString() : QFileInfo(m_paths.first()).absolutePath();
    const QString path = QFileDialog::getSaveFileName(this, tr("Export Playlist"),
        QDir(start).filePath(QStringLiteral("playlist.m3u")),
        tr("Playlist M3U (*.m3u)"));
    if (path.isEmpty()) return;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return;
    QTextStream out(&file);
    out << "#EXTM3U\n";
    for (int i = 0; i < m_paths.size(); ++i) {
        const QString local = m_paths.at(i);
        // Selalu label berkasnya, bukan m_labels tampilan aktif (radio).
        const QString title = rowLabel(local, i);
        qint64 durationSec = -1;
        if (m_library) {
            if (const Track* t = m_library->findByPath(local)) {
                if (t->durationMs > 0) durationSec = (t->durationMs + 500) / 1000;
            }
        }
        out << "#EXTINF:" << durationSec << ',' << title << '\n';
        out << QUrl::fromLocalFile(local).toString() << '\n';
    }
}

void WinampPlaylistWindow::importPlaylist() {
    if (!m_player) return;
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Import Playlist"), QString(),
        tr("Playlist (*.m3u *.m3u8 *.pls);;All Files (*)"));
    if (path.isEmpty()) return;

    QStringList list;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return;
    QTextStream in(&file);
    const bool pls = path.endsWith(QLatin1String(".pls"), Qt::CaseInsensitive);
    const QString baseDir = QFileInfo(path).absolutePath();
    while (!in.atEnd()) {
        QString line = in.readLine().trimmed();
        if (line.isEmpty()) continue;
        if (pls) {
            if (!line.startsWith(QLatin1String("File"), Qt::CaseInsensitive)) continue;
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq <= 0) continue;
            line = line.mid(eq + 1).trimmed();
        } else if (line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        const QUrl url(line);
        QString local = url.isLocalFile() ? url.toLocalFile()
                        : (url.scheme().isEmpty() ? line : QString());
        // Path relatif pada .m3u/.pls relatif terhadap folder playlist-nya
        // (Audacious playlist-files), bukan terhadap direktori kerja.
        if (!local.isEmpty() && url.scheme().isEmpty() && !QFileInfo(local).isAbsolute())
            local = QDir(baseDir).filePath(local);
        local = QDir::cleanPath(local);
        if (!local.isEmpty() && AudioFormats::isSupported(local) && !list.contains(local))
            list.append(local);
    }
    file.close();
    if (list.isEmpty()) return;
    m_selectedRows.clear();
    m_first = 0;
    m_player->playQueue(list, 0);
    refresh();
}

void WinampPlaylistWindow::playFileDialog() {
    if (!m_player) return;
    const QString start = m_paths.isEmpty() ? QString() : QFileInfo(m_paths.first()).absolutePath();
    const QStringList files = QFileDialog::getOpenFileNames(
        this, tr("Open Audio File"), start, AudioFormats::fileDialogFilter());
    if (!files.isEmpty()) m_player->playQueue(files, 0);
}

// ---- Resize jendela (playlistwin_resize + resize_drag Audacious) ----

void WinampPlaylistWindow::applyPlaylistSize(int w, int h) {
    // Snap: lebar kelipatan 25 dari minimum 275, tinggi kelipatan 29 dari
    // minimum 116 (PLAYLISTWIN_WIDTH_SNAP/HEIGHT_SNAP). Saat shade hanya
    // lebar yang berubah; tinggi logis tetap disimpan untuk unshade.
    const int tx = qMax(kMinW, kMinW + ((w - kMinW) / kSnapW) * kSnapW);
    const int ty = m_shaded ? m_h : qMax(kMinH, kMinH + ((h - kMinH) / kSnapH) * kSnapH);
    if (tx == m_w && ty == m_h) return;
    m_w = tx;
    m_h = ty;
    resize(m_w, m_shaded ? 14 : m_h);
    clampScroll();
    clampFocusRow();
    update();
}

// ---- Baris fokus keyboard (PlaylistWidget::handle_keypress) ----

void WinampPlaylistWindow::clampFocusRow() {
    if (m_labels.isEmpty()) {
        m_focusRow = -1;
        m_anchorRow = -1;
        return;
    }
    m_focusRow = qBound(0, m_focusRow < 0 ? 0 : m_focusRow, m_labels.size() - 1);
    m_anchorRow = qBound(0, m_anchorRow < 0 ? m_focusRow : m_anchorRow, m_labels.size() - 1);
}

void WinampPlaylistWindow::ensureFocusVisible() {
    clampFocusRow();
    if (m_focusRow < 0) return;
    const int visible = qMax(1, listH() / m_rowHeight);
    if (m_focusRow < m_first)
        m_first = m_focusRow;
    else if (m_focusRow >= m_first + visible)
        m_first = m_focusRow - visible + 1;
    clampScroll();
}

void WinampPlaylistWindow::moveSelectedRows(int delta) {
    // Alt+panah Audacious (select_move): hanya daftar MP3; daftar radio
    // berasal dari provider dan tidak bisa diurut ulang di sini.
    if (m_view == 1 || !m_player || m_selectedRows.isEmpty() || m_paths.size() < 2) return;
    QStringList order = m_paths;
    auto sel = m_selectedRows;
    if (delta < 0) {
        for (int i = 1; i < order.size(); ++i) {
            if (sel.contains(i) && !sel.contains(i - 1)) {
                order.swapItemsAt(i, i - 1);
                sel.remove(i);
                sel.insert(i - 1);
            }
        }
    } else {
        for (int i = order.size() - 2; i >= 0; --i) {
            if (sel.contains(i) && !sel.contains(i + 1)) {
                order.swapItemsAt(i, i + 1);
                sel.remove(i);
                sel.insert(i + 1);
            }
        }
    }
    if (order == m_paths) return;
    m_selectedRows = sel;
    if (m_focusRow >= 0) m_focusRow += delta;
    if (m_anchorRow >= 0) m_anchorRow += delta;
    m_player->setQueueOrder(order);
    refresh();
    ensureFocusVisible();
    update();
}

void WinampPlaylistWindow::keyPressEvent(QKeyEvent* e) {
    // PlaylistWidget::handle_keypress Audacious, disederhanakan setara:
    // tanpa modifier pilih satu baris; Shift rentang dari anchor; Ctrl
    // geser fokus saja (+Ctrl+Space toggle); Alt pindah baris terpilih.
    // Return putar baris fokus; Delete hapus; Escape kembali ke lagu aktif.
    const int n = m_labels.size();
    if (e->modifiers().testFlag(Qt::ControlModifier) && e->key() == Qt::Key_F) {
        openSearchDialog();  // Search and Select Audacious (Ctrl+F)
        e->accept();
        return;
    }
    if (e->modifiers().testFlag(Qt::ControlModifier) && e->key() == Qt::Key_A) {
        toggleSelectAll();
        e->accept();
        return;
    }
    if (n == 0) {
        QWidget::keyPressEvent(e);
        return;
    }
    clampFocusRow();
    const int rows = qMax(1, listH() / m_rowHeight);
    const bool shift = e->modifiers().testFlag(Qt::ShiftModifier);
    const bool ctrl = e->modifiers().testFlag(Qt::ControlModifier);
    const bool alt = e->modifiers().testFlag(Qt::AltModifier);
    int target = m_focusRow;
    bool isMove = true;
    switch (e->key()) {
        case Qt::Key_Up: target = m_focusRow - 1; break;
        case Qt::Key_Down: target = m_focusRow + 1; break;
        case Qt::Key_PageUp: target = m_focusRow - rows; break;
        case Qt::Key_PageDown: target = m_focusRow + rows; break;
        case Qt::Key_Home: target = 0; isMove = false; break;
        case Qt::Key_End: target = n - 1; isMove = false; break;
        case Qt::Key_Return:
        case Qt::Key_Enter: {
            if (m_focusRow >= 0 && m_focusRow < n) {
                m_selectedRows.clear();
                m_selectedRows.insert(m_focusRow);
                if (m_view == 1) {
                    if (m_radioPlayHandler && m_focusRow < m_radioRows.size())
                        m_radioPlayHandler(m_radioRows.at(m_focusRow));
                } else if (m_player && m_focusRow < m_paths.size()) {
                    m_player->playQueue(m_paths, m_focusRow);
                }
            }
            e->accept();
            update();
            return;
        }
        case Qt::Key_Escape: {
            if (m_current >= 0 && m_current < n) {
                m_focusRow = m_current;
                m_anchorRow = m_current;
                m_selectedRows.clear();
                m_selectedRows.insert(m_current);
                ensureFocusVisible();
            }
            e->accept();
            update();
            return;
        }
        case Qt::Key_Delete:
        case Qt::Key_Backspace:
            if (m_view == 0) removeSelected();
            clampFocusRow();
            ensureFocusVisible();
            e->accept();
            update();
            return;
        case Qt::Key_Space:
            if (ctrl && m_focusRow >= 0) {
                if (m_selectedRows.contains(m_focusRow))
                    m_selectedRows.remove(m_focusRow);
                else
                    m_selectedRows.insert(m_focusRow);
                e->accept();
                update();
                return;
            }
            QWidget::keyPressEvent(e);
            return;
        default:
            QWidget::keyPressEvent(e);
            return;
    }
    target = qBound(0, target, n - 1);
    if (alt) {
        moveSelectedRows(target > m_focusRow ? 1 : -1);
    } else if (ctrl) {
        // select_slide: fokus bergerak, pilihan tidak berubah.
        m_focusRow = target;
    } else if (shift) {
        // select_extend: pilihan dari anchor sampai target.
        m_focusRow = target;
        m_selectedRows.clear();
        const int a = qMin(m_anchorRow, m_focusRow);
        const int b = qMax(m_anchorRow, m_focusRow);
        for (int i = a; i <= b; ++i) m_selectedRows.insert(i);
    } else {
        // select_single: satu baris; Home/End memakai target absolut.
        m_focusRow = target;
        m_anchorRow = target;
        m_selectedRows.clear();
        m_selectedRows.insert(target);
        (void) isMove;
    }
    ensureFocusVisible();
    e->accept();
    update();
}
