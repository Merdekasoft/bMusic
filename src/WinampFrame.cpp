#include "WinampFrame.h"

#include "WinampEqualizerWindow.h"
#include "WinampPlaylistWindow.h"
#include "RadioView.h"
#include "WinampWindow.h"

#include <QEvent>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QRegion>
#include <QScreen>
#include <QSettings>
#include <QWindow>

#include <cstdlib>

namespace {
// Sama dengan SNAP_DISTANCE di dock.cc Audacious.
constexpr int kSnapDistance = 10;

bool isWaylandSession() {
    return QGuiApplication::platformName().startsWith(QStringLiteral("wayland"));
}
}  // namespace

WinampFrame::WinampFrame(PlayerController* player, TrackLibrary* library, QWidget* parent)
    : QWidget(parent) {
    setObjectName(QStringLiteral("winampFrame"));
    setWindowTitle(tr("bMusic"));
    // Satu jendela host tingkat atas: pemutar, playlist, dan equalizer adalah
    // widget anak di dalamnya, bukan jendela sendiri. Jadi task manager hanya
    // menampilkan satu entri, dan panel selalu ikut saat host digeser.
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setWindowRole(QStringLiteral("winampframe"));
    // Host transparan: daerah di luar mask panel tembus ke desktop, dan
    // (di Wayland) mask juga menjadi input region sehingga klik di sana
    // diteruskan ke jendela di bawahnya.
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAutoFillBackground(false);
    {
        const QSettings st;
        m_opacityPercent = qBound(10, st.value(QStringLiteral("winamp/hostOpacity"), 100).toInt(), 100);
        setWindowOpacity(m_opacityPercent / 100.0);
    }
    m_pollTimer.setInterval(16);
    connect(&m_pollTimer, &QTimer::timeout, this, &WinampFrame::pollDrag);

    m_playerWin = new WinampWindow(player, library, nullptr);
    m_playlistWin = new WinampPlaylistWindow(player, library, nullptr);
    m_eqWin = new WinampEqualizerWindow(nullptr);
    for (QWidget* panel : {static_cast<QWidget*>(m_playerWin),
                           static_cast<QWidget*>(m_playlistWin),
                           static_cast<QWidget*>(m_eqWin)}) {
        panel->setParent(this);
        panel->setWindowFlags(Qt::Widget);  // dari jendela sendiri menjadi anak
        panel->installEventFilter(this);
    }
    installEventFilter(this);
    m_playerWin->setCoordinator(this);
    m_playlistWin->setCoordinator(this);
    m_eqWin->setCoordinator(this);

    connect(m_playerWin, &WinampWindow::switchToMain, this, &WinampFrame::switchToMain);
    connect(m_playerWin, &WinampWindow::togglePlaylist, this, &WinampFrame::togglePlaylist);
    connect(m_playerWin, &WinampWindow::toggleEqualizer, this, &WinampFrame::toggleEqualizer);

    m_playlistPos = slotFor(m_playlistWin);
    m_eqPos = slotFor(m_eqWin);
    relayout();
}

WinampFrame::~WinampFrame() {
    // Saat host dihapus, panel anak menerima event Hide. Abaikan event itu
    // supaya posisi bebas terakhir tidak terhapus dari pengaturan.
    m_blockSync = true;
    // Semua panel adalah anak host, jadi ikut terhapus bersama host.
    m_playerWin = nullptr;
    m_playlistWin = nullptr;
    m_eqWin = nullptr;
}

QWidget* WinampFrame::playerWindow() const { return m_playerWin; }

bool WinampFrame::isWinampVisible() const { return isVisible(); }

bool WinampFrame::panelDetached(QWidget* panel) const {
    if (panel == m_playlistWin) return m_playlistDetached;
    if (panel == m_eqWin) return m_eqDetached;
    return false;
}

// Posisi rapat klasik: playlist di kanan pemutar, equalizer tepat di bawah
// pemutar (ikut tinggi pemutar saat shade).
QPoint WinampFrame::slotFor(QWidget* panel) const {
    const int pw = m_playerWin ? m_playerWin->width() : 0;
    const int ph = m_playerWin ? m_playerWin->height() : 0;
    if (panel == m_playlistWin) return QPoint(pw, 0);
    if (panel == m_eqWin) return QPoint(0, ph);
    return QPoint(0, 0);
}

QPoint* WinampFrame::storedPos(QWidget* panel) {
    if (panel == m_playlistWin) return &m_playlistPos;
    if (panel == m_eqWin) return &m_eqPos;
    return nullptr;
}

QPoint WinampFrame::panelPos(QWidget* panel) const {
    if (!panel) return QPoint();
    if (panelDetached(panel)) {
        if (panel == m_playlistWin) return m_playlistPos;
        if (panel == m_eqWin) return m_eqPos;
    }
    return slotFor(panel);
}

void WinampFrame::placePanel(QWidget* panel, const QPoint& pos) {
    if (!panel) return;
    QPoint p(qMax(0, pos.x()), qMax(0, pos.y()));
    if (QPoint* stored = storedPos(panel)) *stored = p;
    panel->move(p);
    relayout();
}

// Host = gabungan persegi panel yang tampil; mask = gabungan yang sama.
void WinampFrame::relayout() {
    if (!m_playerWin) return;
    m_playerWin->move(0, 0);
    QRect bounds = m_playerWin->rect();
    QRegion region(m_playerWin->rect());

    QWidget* panels[2] = {m_playlistWin, m_eqWin};
    const bool shown[2] = {m_playlistShown, m_eqShown};
    for (int i = 0; i < 2; ++i) {
        QWidget* panel = panels[i];
        if (!panel || !shown[i]) continue;
        QPoint pos = panelDetached(panel) ? panelPos(panel) : slotFor(panel);
        pos.setX(qMax(0, pos.x()));
        pos.setY(qMax(0, pos.y()));
        if (QPoint* stored = storedPos(panel)) {
            if (panelDetached(panel)) *stored = pos;
        }
        panel->move(pos);
        const QRect r(pos, panel->size());
        bounds = bounds.united(r);
        region += r;
    }

    resize(bounds.size());
    setMask(region);
}

void WinampFrame::playerHeightChanged() {
    // Slot equalizer ikut tinggi pemutar baru.
    relayout();
}

void WinampFrame::attachPanel(QWidget* panel) {
    if (!panel || panel == m_playerWin) return;
    if (panel == m_playlistWin) m_playlistDetached = false;
    else if (panel == m_eqWin) m_eqDetached = false;
    else return;
    relayout();
}

void WinampFrame::detachPanel(QWidget* panel) {
    if (!panel || panel == m_playerWin) return;
    QPoint* stored = storedPos(panel);
    if (!stored) return;
    *stored = slotFor(panel);  // mulai dari posisi rapatnya sekarang
    if (panel == m_playlistWin) m_playlistDetached = true;
    else m_eqDetached = true;
    relayout();
}

void WinampFrame::applyPanelVisibility(QWidget* panel, bool shown) {
    if (!panel || panel == m_playerWin) return;
    const bool prevBlock = m_blockSync;
    m_blockSync = true;
    panel->setVisible(shown);
    m_blockSync = prevBlock;
    relayout();
}

void WinampFrame::showWinamp(const QPoint& anchorBottomRight) {
    QSettings st;
    m_playlistShown = st.value(QStringLiteral("winamp/playlistShown"), true).toBool();
    m_eqShown = st.value(QStringLiteral("winamp/eqShown"), true).toBool();
    // Posisi bebas playlist/equalizer dari sesi terakhir dipulihkan. Bila
    // panel dulu menempel, ia mulai menempel lagi di slotnya.
    m_playlistDetached = st.value(QStringLiteral("winamp/playlistDetached"), false).toBool();
    m_eqDetached = st.value(QStringLiteral("winamp/eqDetached"), false).toBool();

    m_blockSync = true;
    m_playlistPos = m_playlistDetached
                        ? QPoint(st.value(QStringLiteral("winamp/playlistPanelX"), 0).toInt(),
                                 st.value(QStringLiteral("winamp/playlistPanelY"), 0).toInt())
                        : slotFor(m_playlistWin);
    m_eqPos = m_eqDetached
                  ? QPoint(st.value(QStringLiteral("winamp/eqPanelX"), 0).toInt(),
                           st.value(QStringLiteral("winamp/eqPanelY"), 0).toInt())
                  : slotFor(m_eqWin);
    if (m_playlistWin) m_playlistWin->setVisible(m_playlistShown);
    if (m_eqWin) m_eqWin->setVisible(m_eqShown);
    m_playerWin->setVisible(true);
    relayout();  // ukuran host dari panel menempel menentukan titik jangkar

    const bool hasHostPos = st.contains(QStringLiteral("winamp/hostX"));
    const bool hasLegacyPos = st.contains(QStringLiteral("winamp/playerX"));
    if (hasHostPos) {
        move(st.value(QStringLiteral("winamp/hostX")).toInt(),
             st.value(QStringLiteral("winamp/hostY")).toInt());
    } else if (hasLegacyPos) {
        move(st.value(QStringLiteral("winamp/playerX")).toInt(),
             st.value(QStringLiteral("winamp/playerY")).toInt());
    } else {
        const int w = width();
        const int h = height();
        QPoint p(anchorBottomRight.x() - w, anchorBottomRight.y() - h);
        const QRect avail = QGuiApplication::primaryScreen()
                                ? QGuiApplication::primaryScreen()->availableGeometry()
                                : QRect(0, 0, 1920, 1080);
        p.setX(qBound(avail.left() + 12, p.x(), avail.right() - w - 12));
        p.setY(qBound(avail.top() + 12, p.y(), avail.bottom() - h - 12));
        move(p);
    }
    // Posisi bebas bisa basi (layar lain dilepas). Bila panel tidak lagi
    // menyentuh layar mana pun, kembalikan ke slot menempelnya.
    auto onAnyScreen = [](const QRect& r) {
        for (QScreen* screen : QGuiApplication::screens()) {
            if (screen->availableGeometry().intersects(r)) return true;
        }
        return false;
    };
    bool fixed = false;
    if (m_playlistDetached && m_playlistWin &&
        !onAnyScreen(QRect(pos() + m_playlistPos, m_playlistWin->size()))) {
        m_playlistDetached = false;
        fixed = true;
    }
    if (m_eqDetached && m_eqWin &&
        !onAnyScreen(QRect(pos() + m_eqPos, m_eqWin->size()))) {
        m_eqDetached = false;
        fixed = true;
    }
    if (fixed) relayout();

    m_blockSync = false;

    show();
    raise();
    activateWindow();
    m_playerWin->setPlaylistShown(m_playlistShown);
    m_playerWin->setEqShown(m_eqShown);
}

void WinampFrame::hideWinamp() {
    savePositions();
    endDrag();
    m_blockSync = true;
    hide();
    m_blockSync = false;
}

void WinampFrame::savePositions() const {
    QSettings st;
    if (isVisible()) {
        st.setValue(QStringLiteral("winamp/hostX"), x());
        st.setValue(QStringLiteral("winamp/hostY"), y());
    }
    // Panel yang dilepas menyimpan posisi bebasnya terhadap pemutar (0,0).
    st.setValue(QStringLiteral("winamp/playlistDetached"),
                m_playlistDetached && m_playlistShown);
    st.setValue(QStringLiteral("winamp/eqDetached"), m_eqDetached && m_eqShown);
    if (m_playlistDetached) {
        st.setValue(QStringLiteral("winamp/playlistPanelX"), m_playlistPos.x());
        st.setValue(QStringLiteral("winamp/playlistPanelY"), m_playlistPos.y());
    }
    if (m_eqDetached) {
        st.setValue(QStringLiteral("winamp/eqPanelX"), m_eqPos.x());
        st.setValue(QStringLiteral("winamp/eqPanelY"), m_eqPos.y());
    }
    st.setValue(QStringLiteral("winamp/playlistShown"), m_playlistShown);
    st.setValue(QStringLiteral("winamp/eqShown"), m_eqShown);
}

// Panel memanggil ini saat titlebar/latarnya ditekan kiri.
//  - Pemutar: geser host (semua anak ikut sendiri).
//  - Playlist/EQ: lepas panel itu bila masih rapat, lalu geser panelnya
//    sendiri di dalam host memakai selisih posisi mouse. Host membesar
//    bila perlu, mask diperbarui oleh relayout().
bool WinampFrame::beginWindowDrag(QWidget* dragged, const QPoint& globalPos) {
    if (!dragged) return false;
    if (dragged == m_playerWin && !isVisible()) return false;
    if ((dragged == m_playlistWin || dragged == m_eqWin) && !dragged->isVisible()) return false;
    if (m_dragTarget != DragTarget::None) endDrag();

    m_lastMouse = globalPos;
    m_dragPress = globalPos;
    m_dragClock.start();

    if (dragged == m_playerWin) {
        m_dragTarget = DragTarget::Host;
        m_dragPanel = nullptr;
        m_dragArmed = false;
        m_manualMoving = true;
        if (isWaylandSession()) {
            if (QWindow* wh = windowHandle()) {
                if (wh->startSystemMove()) m_manualMoving = false;
            }
        }
        m_pollTimer.start();
        return true;
    }

    if (dragged == m_playlistWin || dragged == m_eqWin) {
        m_dragTarget = DragTarget::Panel;
        m_dragPanel = dragged;
        m_manualMoving = true;
        // Panel belum dilepas di sini: klik pendek tidak boleh melepas, dan
        // di Wayland event MouseMove kadang datang lebih dulu daripada
        // pembaruan status tombol. Pelepasan terjadi saat mouse benar-benar
        // bergerak (lihat eventFilter).
        m_dragArmed = false;
        m_dragBasePos = panelDetached(dragged) ? panelPos(dragged) : slotFor(dragged);
        m_pollTimer.start();
        return true;
    }
    return false;
}

void WinampFrame::endDrag() {
    if (m_dragTarget == DragTarget::None) {
        m_pollTimer.stop();
        m_dragPanel = nullptr;
        return;
    }
    const DragTarget target = m_dragTarget;
    QWidget* panel = m_dragPanel;
    m_dragTarget = DragTarget::None;
    m_dragPanel = nullptr;
    m_manualMoving = false;
    m_pollTimer.stop();
    if (target == DragTarget::Panel && panel) tryReattach(panel);
    relayout();
    savePositions();
}

bool WinampFrame::tryReattach(QWidget* panel) {
    if (!panel || panel == m_playerWin) return false;
    if (!panelDetached(panel)) return false;
    if (panel == m_playlistWin && !m_playlistShown) return false;
    if (panel == m_eqWin && !m_eqShown) return false;

    const QPoint pos = panelPos(panel);
    const QSize size = panel->size();
    const QPoint slot = slotFor(panel);
    const bool nearSlot = std::abs(pos.x() - slot.x()) <= kSnapDistance &&
                          std::abs(pos.y() - slot.y()) <= kSnapDistance;
    // Dijatuhkan di atas pemutar juga menempel.
    const QRect playerRect(m_playerWin->pos(), m_playerWin->size());
    const bool overPlayer = playerRect.contains(QPoint(pos.x() + size.width() / 2,
                                                       pos.y() + size.height() / 2));
    if (nearSlot || overPlayer) {
        attachPanel(panel);
        return true;
    }
    return false;
}

void WinampFrame::dockMoveHost(const QPoint& globalPos) {
    if (m_dragTarget != DragTarget::Host) return;
    const QPoint delta = globalPos - m_lastMouse;
    if (delta.isNull()) return;
    move(pos() + delta);
    m_lastMouse = globalPos;
}

void WinampFrame::moveDraggedPanel(const QPoint& globalPos) {
    if (m_dragTarget != DragTarget::Panel || !m_dragPanel || !m_dragArmed) return;
    // Posisi absolut dari titik tekan, bukan akumulasi selisih: satu event
    // yang hilang tidak membuat panel tertinggal dari kursor.
    QPoint next = m_dragBasePos + (globalPos - m_dragPress);
    next.setX(qMax(0, next.x()));
    next.setY(qMax(0, next.y()));
    placePanel(m_dragPanel, next);
    m_lastMouse = globalPos;
}

// Jaring pengaman: akhiri drag bila tombol kiri sudah lepas tanpa event
// release sampai ke klien (misalnya kursor keluar dari permukaan jendela).
void WinampFrame::pollDrag() {
    if (m_dragTarget == DragTarget::None) {
        m_pollTimer.stop();
        return;
    }
    // Beri waktu singkat: di Wayland status tombol bisa belum terbaca tepat
    // setelah tekan, dan drag panel belum dimulai sebelum mouse bergerak.
    if (m_dragClock.elapsed() < 300) return;
    if (m_dragTarget == DragTarget::Panel && !m_dragArmed) return;
    if ((QGuiApplication::mouseButtons() & Qt::LeftButton) == 0) endDrag();
}

void WinampFrame::setWindowOpacityPercent(int percent) {
    m_opacityPercent = qBound(10, percent, 100);
    setWindowOpacity(m_opacityPercent / 100.0);
    QSettings st;
    st.setValue(QStringLiteral("winamp/hostOpacity"), m_opacityPercent);
}

void WinampFrame::paintEvent(QPaintEvent* e) {
    // Host sendiri tidak menggambar apa pun: bersihkan ke transparan penuh
    // agar daerah di luar mask benar-benar tembus pandang.
    QPainter p(this);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.fillRect(e->rect(), Qt::transparent);
}

void WinampFrame::setQueueProvider(std::function<QStringList()> provider) {
    if (m_playlistWin) m_playlistWin->setQueueProvider(std::move(provider));
}

void WinampFrame::setRadioProvider(std::function<QVector<RadioStation>()> provider) {
    if (m_playlistWin) m_playlistWin->setRadioProvider(std::move(provider));
}

void WinampFrame::setRadioPlayHandler(std::function<void(const RadioStation&)> handler) {
    if (m_playlistWin) m_playlistWin->setRadioPlayHandler(std::move(handler));
}

void WinampFrame::setRadioBrowseHandler(std::function<void()> handler) {
    if (m_playlistWin) m_playlistWin->setRadioBrowseHandler(std::move(handler));
}

void WinampFrame::setRadioInfo(const QString& title, const QString& second) {
    if (m_playerWin) m_playerWin->setRadioInfo(title, second);
}

void WinampFrame::togglePlaylist() {
    m_playlistShown = !m_playlistShown;
    if (!m_playlistShown) {
        m_playlistDetached = false;
        m_playlistPos = slotFor(m_playlistWin);
    }
    applyPanelVisibility(m_playlistWin, m_playlistShown);
    if (m_playerWin) m_playerWin->setPlaylistShown(m_playlistShown);
    savePositions();
}

void WinampFrame::toggleEqualizer() {
    m_eqShown = !m_eqShown;
    if (!m_eqShown) {
        m_eqDetached = false;
        m_eqPos = slotFor(m_eqWin);
    }
    applyPanelVisibility(m_eqWin, m_eqShown);
    if (m_playerWin) m_playerWin->setEqShown(m_eqShown);
    savePositions();
}

bool WinampFrame::eventFilter(QObject* obj, QEvent* e) {
    const bool isPlaylist = obj == m_playlistWin;
    const bool isEq = obj == m_eqWin;
    const bool isPlayer = obj == m_playerWin;
    const bool isPanel = isPlaylist || isEq || isPlayer;

    // Host yang sedang tersembunyi (mis. mode bMusic aktif) juga menyembunyikan
    // panel; itu bukan aksi pengguna, jadi jangan ubah status tersimpan.
    if (e->type() == QEvent::Hide && (isPlaylist || isEq) && !m_blockSync && isVisible()) {
        // Tombol close panel menyembunyikan panelnya sendiri: selaraskan
        // flag host, beri tahu tombol pemutar, lalu kecilkan union host.
        if (isPlaylist) {
            m_playlistShown = false;
            m_playlistDetached = false;
            if (m_playerWin) m_playerWin->setPlaylistShown(false);
        } else {
            m_eqShown = false;
            m_eqDetached = false;
            if (m_playerWin) m_playerWin->setEqShown(false);
        }
        relayout();
        savePositions();
    } else if (e->type() == QEvent::Resize && isPanel) {
        // Ukuran panel berubah (shade/resize): union host mengikuti.
        relayout();
    } else if (m_dragTarget != DragTarget::None && e->type() == QEvent::MouseMove && isPanel) {
        if (m_manualMoving) {
            auto* me = static_cast<QMouseEvent*>(e);
            const QPoint gp = me->globalPosition().toPoint();
            if (m_dragTarget == DragTarget::Host) {
                dockMoveHost(gp);
                return true;
            }
            if (m_dragTarget == DragTarget::Panel && obj == m_dragPanel) {
                if (!m_dragArmed) {
                    // Ambang 3 px: klik pendek tetap klik, bukan lepas panel.
                    if ((gp - m_dragPress).manhattanLength() < 3) return true;
                    m_dragArmed = true;
                    if (!panelDetached(m_dragPanel)) detachPanel(m_dragPanel);
                    m_dragPanel->raise();  // panel yang digeser di atas panel lain
                }
                moveDraggedPanel(gp);
                return true;
            }
        }
    } else if (m_dragTarget != DragTarget::None && e->type() == QEvent::MouseButtonRelease) {
        auto* me = static_cast<QMouseEvent*>(e);
        if (me->button() == Qt::LeftButton) {
            endDrag();
            return true;
        }
    }
    return QWidget::eventFilter(obj, e);
}
