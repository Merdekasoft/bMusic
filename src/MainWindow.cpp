#include "MainWindow.h"

#include "AlbumDetailView.h"
#include "AlbumGridView.h"
#include "AlbumListModel.h"
#include "ArtistsView.h"
#include "AudioFormats.h"
#include "GenresView.h"
#include "RadioView.h"
#include "CoverArt.h"
#include "Id3Reader.h"
#include "LibraryStore.h"
#include "Mpris2.h"
#include "PlaylistManager.h"
#include "Scanner.h"
#include "SidebarDelegate.h"
#include "SidebarModel.h"
#include "SidebarView.h"
#include "SongInfoDialog.h"
#include "Theme.h"
#include "TrackLibrary.h"
#include "TrackTableModel.h"
#include "Widgets.h"
#include "WinampFrame.h"

#include <QTimer>
#include "bos_window_controls.h"

#include <QAction>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QCursor>
#include <QDBusObjectPath>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHelpEvent>
#include <QIcon>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPixmap>
#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QStyle>
#include <QApplication>
#include <QBoxLayout>
#include <QWindow>
#include <QResizeEvent>
#include <QShowEvent>
#include <QHideEvent>
#include <QRandomGenerator>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QProcess>
#include <QSystemTrayIcon>
#include <QToolTip>
#include <QTreeWidget>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>

namespace {

constexpr int kSaveDelayMs = 3000;
constexpr int kFilterDelayMs = 120;
constexpr int kResizeMargin = 6;  // tepi transparan untuk resize, sama dengan kMargin terminal
constexpr qreal kWindowRadius = 12.0;  // sudut membulat jendela (pola bnote: 12)
constexpr int kWindowEdge = 5;  // margin holder transparan (pola pdf: EDGE=5); bayangan KWin jatuh di pita ini

QIcon breezeIcon(const char* name) {
    return QIcon::fromTheme(QString::fromLatin1(name));
}

// Ikon Quit: silang (X) dari tema (Breeze), fallback ke application-exit bila tema tak punya.
QIcon quitIcon() {
    QIcon icon = QIcon::fromTheme(QStringLiteral("window-close"));
    if (icon.isNull()) icon = QIcon::fromTheme(QStringLiteral("application-exit"));
    return icon;
}

namespace {
enum class TrayGlyph { Play, Pause, Stop, Star, ChevronDown, ChevronUp, Close };

QIcon createTrayMenuIcon(TrayGlyph g, bool disabled = false) {
    const QColor bg = disabled ? QColor(0xEE, 0xF0, 0xF1) : QColor(0xEE, 0xF0, 0xF1);
    const QColor border = disabled ? QColor(0xdc, 0xe1, 0xe7) : QColor(0xc6, 0xcc, 0xd4);
    const QColor sym = disabled ? QColor(0xa3, 0xaa, 0xb3) : QColor(0x3b, 0x40, 0x48);
    auto render = [&](int size, qreal dpr) {
        QPixmap pm(qCeil(size * dpr), qCeil(size * dpr));
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(border, 1.0));
        p.setBrush(bg);
        p.drawEllipse(QRectF(1.0, 1.0, size - 2.0, size - 2.0));
        p.setPen(QPen(sym, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        const qreal c = size / 2.0;
        const qreal u = size / 22.0;  // skala simbol terhadap kanvas 22px
        switch (g) {
        case TrayGlyph::Play: {
            QPolygonF tri{QPointF(c - 2.5 * u + 0.5, c - 3.5 * u), QPointF(c - 2.5 * u + 0.5, c + 3.5 * u),
                          QPointF(c + 3.5 * u + 0.5, c)};
            p.setPen(Qt::NoPen);
            p.setBrush(sym);
            p.drawPolygon(tri);
            break;
        }
        case TrayGlyph::Pause:
            p.setPen(Qt::NoPen);
            p.setBrush(sym);
            p.drawRoundedRect(QRectF(c - 2.8 * u, c - 3.5 * u, 2.0 * u, 7.0 * u), 1.0 * u, 1.0 * u);
            p.drawRoundedRect(QRectF(c + 0.8 * u, c - 3.5 * u, 2.0 * u, 7.0 * u), 1.0 * u, 1.0 * u);
            break;
        case TrayGlyph::Stop:
            p.setPen(Qt::NoPen);
            p.setBrush(sym);
            p.drawRoundedRect(QRectF(c - 3.5 * u, c - 3.5 * u, 7.0 * u, 7.0 * u), 1.2 * u, 1.2 * u);
            break;
        case TrayGlyph::Star: {
            QPolygonF star;
            for (int i = 0; i < 10; ++i) {
                const qreal ang = -M_PI_2 + i * M_PI / 5.0;
                const qreal r = (i % 2 == 0) ? 4.8 * u : 2.2 * u;
                star << QPointF(c + r * qCos(ang), c + r * qSin(ang));
            }
            p.drawPolygon(star);
            break;
        }
        case TrayGlyph::ChevronDown:
            p.drawPolyline(QPolygonF{QPointF(c - 3.5 * u, c - 1.8 * u), QPointF(c, c + 1.8 * u), QPointF(c + 3.5 * u, c - 1.8 * u)});
            break;
        case TrayGlyph::ChevronUp:
            p.drawPolyline(QPolygonF{QPointF(c - 3.5 * u, c + 1.8 * u), QPointF(c, c - 1.8 * u), QPointF(c + 3.5 * u, c + 1.8 * u)});
            break;
        case TrayGlyph::Close:
            p.drawLine(QPointF(c - 3.5 * u, c - 3.5 * u), QPointF(c + 3.5 * u, c + 3.5 * u));
            p.drawLine(QPointF(c + 3.5 * u, c - 3.5 * u), QPointF(c - 3.5 * u, c + 3.5 * u));
            break;
        }
        p.end();
        return pm;
    };
    QIcon icon;
    // MenuStyle menggambar ikon item menu pada 16px logis; render sumbernya
    // pada 16/32 agar tetap tajam di layar 1x maupun high-DPI.
    const QPixmap p16 = render(16, 1.0);
    const QPixmap p32 = render(32, 2.0);
    icon.addPixmap(p16, disabled ? QIcon::Disabled : QIcon::Normal);
    icon.addPixmap(p32, disabled ? QIcon::Disabled : QIcon::Normal);
    return icon;
}
}  // namespace

// Memasang filter resize pada jendela dan seluruh anaknya.
void installResizeFilter(QWidget* w, QObject* receiver) {
    w->installEventFilter(receiver);
    w->setMouseTracking(true);
    for (QObject* child : w->children()) {
        if (auto* cw = qobject_cast<QWidget*>(child)) installResizeFilter(cw, receiver);
    }
}

}  // namespace

// Resolver playlist radio: ekstrak URL stream pertama dari berkas .pls / .m3u.
QString parsePlsUrl(const QString& text) {
    for (const QString& raw : text.split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (!line.startsWith(QStringLiteral("File"), Qt::CaseInsensitive)) continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq < 0) continue;
        const QString value = line.mid(eq + 1).trimmed();
        if (value.startsWith(QStringLiteral("http://")) || value.startsWith(QStringLiteral("https://")))
            return value;
    }
    return QString();
}

QString parseM3uUrl(const QString& text) {
    for (const QString& raw : text.split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) continue;  // lewati komentar/metadata
        if (line.startsWith(QStringLiteral("http://")) || line.startsWith(QStringLiteral("https://")))
            return line;
    }
    return QString();
}

// Tooltip lagu bersudut membulat dengan bayangan lembut. Sengaja berupa WIDGET ANAK di dalam
// jendela utama (bukan jendela Qt::ToolTip terpisah): di Wayland jendela tooltip menjadi
// xdg_popup yang posisinya diatur compositor (move() global tidak berlaku, bisa tak tampil atau
// salah tempat), sedangkan widget anak digambar di buffer jendela sendiri sehingga perilakunya
// sama di Wayland dan X11. Jendela utama sudah translucent, jadi bayangan ber-alpha tampil benar.
class SongTipPopup : public QWidget {
public:
    explicit SongTipPopup(QWidget* parent) : QWidget(parent) {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setFocusPolicy(Qt::NoFocus);
        m_label = new QLabel(this);
        m_label->setTextFormat(Qt::RichText);
        m_label->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        m_label->setStyleSheet(QStringLiteral("QLabel { background: transparent; border: none; }"));
        auto* l = new QVBoxLayout(this);
        const int m = kShadow + kPad;
        l->setContentsMargins(m, m, m, m);
        l->addWidget(m_label);
        hide();
    }

    void setContent(const QString& html) {
        m_label->setText(html);
        adjustSize();
    }

    // `cursor`: posisi kursor dalam koordinat parent. Muncul di bawah-kanan kursor,
    // dibalik ke atas / digeser bila keluar dari batas jendela.
    void showNear(const QPoint& cursor) {
        const QRect bounds = parentWidget() ? parentWidget()->rect() : QRect(0, 0, 4000, 4000);
        QPoint pos = cursor + QPoint(2, 18) - QPoint(kShadow, kShadow);
        if (pos.x() + width() - kShadow > bounds.right() - 2)
            pos.setX(bounds.right() - 2 - width() + kShadow);
        if (pos.y() + height() - kShadow > bounds.bottom() - 2)
            pos.setY(cursor.y() - 4 - height() + kShadow);
        pos.setX(qMax(bounds.left() + 2 - kShadow, pos.x()));
        pos.setY(qMax(bounds.top() + 2 - kShadow, pos.y()));
        move(pos);
        show();
        raise();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QRectF body = QRectF(rect()).adjusted(kShadow, kShadow, -kShadow, -kShadow);

        // Bayangan: lapisan rounded-rect tipis yang makin lebar; menumpuk jadi gradasi lembut.
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 5));
        for (int i = 8; i >= 1; --i) {
            const QRectF r = body.translated(0, 2).adjusted(-i, -i, i, i);
            p.drawRoundedRect(r, kRadius + i, kRadius + i);
        }

        p.setBrush(QColor(0xfb, 0xfb, 0xfb));
        p.setPen(QPen(QColor(0, 0, 0, 40), 1.0));
        p.drawRoundedRect(body.adjusted(0.5, 0.5, -0.5, -0.5), kRadius, kRadius);
    }

private:
    static constexpr int kShadow = 10;   // ruang untuk bayangan di sekeliling badan
    static constexpr int kPad = 10;      // jarak isi ke tepi badan
    static constexpr qreal kRadius = 10.0;
    QLabel* m_label = nullptr;
};

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent) {
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    // Tanpa dekorasi native: FramelessWindowHint mencegah KWin Wayland menambahkan SSD
    // ganda di atas titlebar bawaan bMusic. Ikuti pola bnote (QWidget frameless).
    setAttribute(Qt::WA_TranslucentBackground, true);
    setWindowTitle(QStringLiteral("bMusic"));
    setWindowIcon(Theme::appIcon());
    setAcceptDrops(true);
    setMinimumSize(880, 520);
    resize(1120, 700);

    m_library = new TrackLibrary(this);
    m_playlistManager = new PlaylistManager(this);
    m_trackModel = new TrackTableModel(m_library, m_playlistManager, this);
    m_albumModel = new AlbumListModel(m_library, this);
    m_player = new PlayerController(this);
    m_sidebarModel = new SidebarModel(m_playlistManager, this);
    m_net = new QNetworkAccessManager(this);
    m_mpris = new Mpris2(this);

    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(kSaveDelayMs);
    m_filterTimer.setSingleShot(true);
    m_filterTimer.setInterval(kFilterDelayMs);

    buildUi();
    updateMaximizedChrome();  // margin layout 0/6 mengikuti status maximize (pola terminal)
    createActions();
    buildMenus();
    wireSignals();
    buildTray();
    installResizeFilter(this, this);
    restoreSettings();

    // Inisialisasi berat (baca cache library, jalankan thread pemindai, terapkan
    // sumber, dan perbarui status) ditunda hingga jendela pertama kali tampil agar
    // cold start terasa instan. libraryChanged akan menyegarkan model & tampilan.
    QTimer::singleShot(0, this, [this]() {
        loadLibrary();
        startScanner();
        applySource(m_currentSource);
        updateStatusBar();
        updateTransportState();
        updateTrackActions();
        // Berkas dari "Open With"/argumen baris perintah baru bisa dipindai setelah
        // library dimuat dan thread pemindai berjalan.
        if (!m_startupPaths.isEmpty()) {
            const QStringList paths = m_startupPaths;
            const bool play = m_startupPlay;
            m_startupPaths.clear();
            m_startupPlay = false;
            openPaths(paths, play);
        }
    });
}

MainWindow::~MainWindow() {
    if (m_scanCancel) m_scanCancel->store(true);
    if (m_scanThread.isRunning()) {
        m_scanThread.quit();
        m_scanThread.wait();
    }
}

// ====================================================================== UI

void MainWindow::buildUi() {
    // Pola pdf persis: jendela -> holder (margin EDGE=5, transparan) ->
    // root (#root: background+border+border-radius dari stylesheet) ->
    // toolbar/splitter/statusbar di dalamnya (margin root 1px). Semua
    // anak di bawah root; bentuk sudut hanya dari #root, sehingga KWin
    // tidak menggambar bayangan persegi di area transparan luar sudut.
    auto* holder = new QWidget(this);
    holder->setObjectName(QStringLiteral("holder"));
    holder->setAttribute(Qt::WA_TranslucentBackground, true);
    auto* holderLayout = new QVBoxLayout(holder);
    holderLayout->setContentsMargins(kWindowEdge, kWindowEdge, kWindowEdge, kWindowEdge);
    holderLayout->setSpacing(0);
    m_holderLayout = holderLayout;
    setCentralWidget(holder);

    m_rootWidget = new QWidget(holder);
    m_rootWidget->setObjectName(QStringLiteral("root"));
    m_rootWidget->setAttribute(Qt::WA_StyledBackground, true);
    auto* root = new QVBoxLayout(m_rootWidget);
    root->setContentsMargins(1, 1, 1, 1);
    root->setSpacing(0);
    m_rootLayout = root;
    holderLayout->addWidget(m_rootWidget);

    // ---- toolbar: menu | transport | volume | LCD | cari | tombol jendela
    m_toolbar = new QFrame(m_rootWidget);
    m_toolbar->setObjectName(QStringLiteral("toolbar"));
    m_toolbar->setFixedHeight(72);
    auto* tl = new QHBoxLayout(m_toolbar);
    tl->setContentsMargins(8, 0, 10, 0);
    tl->setSpacing(0);

    m_prev = new IconButton(Glyph::Prev, QSize(28, 28), 15);
    m_play = new IconButton(Glyph::Play, QSize(34, 34), 19);
    m_next = new IconButton(Glyph::Next, QSize(28, 28), 15);
    m_prev->setCircle(true);
    m_play->setCircle(true);
    m_next->setCircle(true);
    m_prev->setToolTip(tr("Previous"));
    m_play->setToolTip(tr("Play"));
    m_next->setToolTip(tr("Next"));
    tl->addWidget(m_prev);
    tl->addWidget(m_play);
    tl->addWidget(m_next);
    tl->addSpacing(22);

    m_volButton = new IconButton(Glyph::SpeakerHigh, QSize(22, 22), 16);
    m_volume = new ClickSlider(Qt::Horizontal);
    m_volume->setObjectName(QStringLiteral("volume"));
    m_volume->setRange(0, 100);
    m_volume->setValue(80);
    m_volume->setFixedWidth(88);
    m_volume->setFixedHeight(18);
    m_volume->setToolTip(tr("Volume"));
    tl->addWidget(m_volume);
    tl->addSpacing(2);
    tl->addWidget(m_volButton);

    tl->addStretch(1);
    m_lcd = new LcdDisplay;
    m_lcd->setPlayer(m_player);  // spektrum LCD memakai level audio asli
    tl->addWidget(m_lcd, 8);
    tl->addStretch(1);

    m_search = new QLineEdit;
    m_search->setObjectName(QStringLiteral("search"));
    m_search->setPlaceholderText(tr("Search"));
    m_search->setClearButtonEnabled(true);
    m_search->setFixedWidth(190);
    m_search->addAction(Theme::sidebarIcon(Glyph::Search), QLineEdit::LeadingPosition);
    tl->addWidget(m_search);

    tl->addSpacing(8);
    // Tombol BOS: digambar dari SVG dekorasi KWin yang sama, ikut berubah saat tema diganti.
    m_winControls = new bos::WindowControls(m_toolbar);
    m_winControls->setContentsMargins(0, 6, 0, 0);
    tl->addWidget(m_winControls, 0, Qt::AlignTop);

    // ---- isi: sidebar | daftar lagu
    m_sidebarContainer = new SidebarContainer;
    m_sidebarView = m_sidebarContainer->sidebarView();
    m_sidebarView->setModel(m_sidebarModel);  // koneksi currentChanged dipasang di dalam setModel()
    m_sidebarView->setItemDelegate(new SidebarDelegate(m_sidebarView));
    m_sidebarView->setItemsExpandable(false);
    m_sidebarView->setRootIsDecorated(false);
    m_sidebarView->setHeaderHidden(true);
    m_sidebarView->expandAll();
    m_sidebarView->setCurrentIndex(m_sidebarModel->musicIndex());
    m_sidebarView->setMinimumWidth(140);
    m_sidebarView->setMaximumWidth(320);

    // ---- area konten kanan: tabel lagu | grid album | detail album
    m_table = new SongTable;
    configureTable();

    m_contentStack = new QStackedWidget;
    m_contentStack->setObjectName(QStringLiteral("contentStack"));
    m_contentStack->addWidget(m_table);                                    // halaman 0: TracksView
    m_artistsView = new ArtistsView(m_library, m_albumModel);
    m_contentStack->addWidget(m_artistsView);                              // halaman 1: ArtistsView
    m_genresView = new GenresView(m_library);
    m_contentStack->addWidget(m_genresView);                              // halaman 2: GenresView
    m_radioView = new RadioView;
    m_radioView->setObjectName(QStringLiteral("radioView"));
    m_contentStack->addWidget(m_radioView);                                // halaman 3: RadioView
    m_albumGrid = new AlbumGridView(m_albumModel);
    m_contentStack->addWidget(m_albumGrid);                                // halaman 4: AlbumGridView
    m_albumDetail = new AlbumDetailView(m_library);
    m_contentStack->addWidget(m_albumDetail);                              // halaman 5: AlbumDetailView

    m_splitter = new QSplitter(Qt::Horizontal, m_rootWidget);
    m_splitter->setHandleWidth(1);
    m_splitter->setChildrenCollapsible(false);
    m_splitter->addWidget(m_sidebarContainer);
    m_splitter->addWidget(m_contentStack);
    m_splitter->setStretchFactor(0, 0);
    m_splitter->setStretchFactor(1, 1);
    m_splitter->setSizes({180, 900});
    m_splitter->setHandleWidth(1);
    m_splitter->setStyleSheet("QSplitter::handle { background: #B8BEC8; width: 1px; }");

    // ---- status bar: acak/ulangi | + playlist | ringkasan
    auto* status = new QFrame(m_rootWidget);
    status->setObjectName(QStringLiteral("statusbar"));
    status->setFixedHeight(26);
    m_statusbar = status;
    auto* sl = new QHBoxLayout(status);
    sl->setContentsMargins(8, 0, 8, 0);
    sl->setSpacing(0);
    m_shuffleBtn = new IconButton(Glyph::Shuffle, QSize(26, 22), 16);
    m_shuffleBtn->setCheckable(true);
    m_shuffleBtn->setToolTip(tr("Shuffle"));
    m_shuffleBtn->setColors(QColor(0x9C, 0xA3, 0xAF), Theme::kAccent, Theme::kAccent.darker(120));
    m_repeatBtn = new IconButton(Glyph::Repeat, QSize(26, 22), 16);
    m_repeatBtn->setCheckable(true);
    m_repeatBtn->setToolTip(tr("Repeat"));
    m_repeatBtn->setColors(QColor(0x9C, 0xA3, 0xAF), Theme::kAccent, Theme::kAccent.darker(120));
    m_addPlaylist = new IconButton(Glyph::Plus, QSize(22, 22), 14);
    m_addPlaylist->setToolTip(tr("New Playlist"));
    m_addPlaylist->setColors(QColor(0x9C, 0xA3, 0xAF), Theme::kAccent, Theme::kAccent.darker(120));
    m_status = new QLabel;
    m_status->setAlignment(Qt::AlignCenter);
    sl->addWidget(m_shuffleBtn);
    sl->addWidget(m_repeatBtn);
    sl->addSpacing(4);
    sl->addWidget(m_addPlaylist);
    sl->addStretch(1);
    sl->addWidget(m_status);
    sl->addStretch(1);
    sl->addSpacing(74);  // penyeimbang agar teks tepat di tengah

    root->addWidget(m_toolbar);
    root->addWidget(m_splitter, 1);
    root->addWidget(status);
}

void MainWindow::updateColumnRatios() {
    // Tidak dipakai: kolom Name memakai Stretch agar mengisi lebar penuh.
}

void MainWindow::applyColumnWidths() {
    // Tidak dipakai: kolom Name memakai Stretch agar mengisi lebar penuh.
}

void MainWindow::configureTable() {
    if (m_table->model() != m_trackModel) m_table->setModel(m_trackModel);
    m_table->setSortingEnabled(true);

    QHeaderView* h = m_table->horizontalHeader();
    h->setStretchLastSection(false);
    h->setMinimumSectionSize(50);
    h->setSectionResizeMode(QHeaderView::Interactive);
    h->setSectionResizeMode(TrackTableModel::ColPlaying, QHeaderView::Fixed);
    h->setSectionResizeMode(TrackTableModel::ColTitle, QHeaderView::Stretch);
    h->setSectionResizeMode(TrackTableModel::ColArtist, QHeaderView::Stretch);
    h->setSectionResizeMode(TrackTableModel::ColAlbum, QHeaderView::Stretch);
    h->setSectionResizeMode(TrackTableModel::ColTime, QHeaderView::Fixed);
    h->setSectionResizeMode(TrackTableModel::ColGenre, QHeaderView::Fixed);
    h->setSectionResizeMode(TrackTableModel::ColYear, QHeaderView::Fixed);

    h->resizeSection(TrackTableModel::ColPlaying, 28);
    h->setSectionHidden(TrackTableModel::ColPlaying, false);
    h->resizeSection(TrackTableModel::ColTime, 68);
    h->resizeSection(TrackTableModel::ColGenre, 120);
    h->resizeSection(TrackTableModel::ColYear, 65);
    if (h->sortIndicatorSection() < 0)
        h->setSortIndicator(TrackTableModel::ColTitle, Qt::AscendingOrder);
}

void MainWindow::createActions() {
    m_actAddFiles = new QAction(tr("Add Files to Library…"), this);
    m_actAddFiles->setShortcut(QKeySequence::Open);
    m_actAddFiles->setIcon(breezeIcon("list-add"));
    m_actAddFolder = new QAction(tr("Add Folder to Library…"), this);
    m_actAddFolder->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O));
    m_actAddFolder->setIcon(breezeIcon("folder-add"));

    m_actRemove = new QAction(tr("Remove from Library"), this);
    m_actRemove->setShortcut(QKeySequence::Delete);
    m_actRemove->setShortcutContext(Qt::WidgetShortcut);
    m_actRemove->setEnabled(false);
    m_actRemove->setIcon(breezeIcon("list-remove"));
    m_table->addAction(m_actRemove);

    m_actSongInfo = new QAction(tr("Song Information…"), this);
    m_actSongInfo->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_I));
    m_actSongInfo->setEnabled(false);
    m_actSongInfo->setIcon(breezeIcon("document-properties"));

    m_actQuit = new QAction(tr("Quit"), this);
    m_actQuit->setShortcut(QKeySequence::Quit);
    m_actQuit->setMenuRole(QAction::QuitRole);
    m_actQuit->setIcon(quitIcon());

    m_actMinimize = new QAction(tr("Minimize"), this);
    m_actMinimize->setIcon(breezeIcon("window-minimize"));
    m_actMaximize = new QAction(tr("Maximize"), this);
    m_actMaximize->setIcon(breezeIcon("window-maximize"));
    m_actClose = new QAction(tr("Close Window"), this);
    m_actClose->setIcon(breezeIcon("window-close"));

    m_actPlayPause = new QAction(tr("Play"), this);
    m_actPlayPause->setShortcuts({QKeySequence(Qt::Key_Space), QKeySequence(Qt::Key_MediaTogglePlayPause)});
    m_actPlayPause->setIcon(breezeIcon("media-playback-start"));
    m_actNext = new QAction(tr("Next Song"), this);
    m_actNext->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Right), QKeySequence(Qt::Key_MediaNext)});
    m_actNext->setIcon(breezeIcon("media-skip-forward"));
    m_actPrev = new QAction(tr("Previous Song"), this);
    m_actPrev->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Left), QKeySequence(Qt::Key_MediaPrevious)});
    m_actPrev->setIcon(breezeIcon("media-skip-backward"));

    m_actShuffle = new QAction(tr("Shuffle"), this);
    m_actShuffle->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_S));
    m_actShuffle->setIcon(breezeIcon("media-playlist-no-shuffle"));

    const QString repeatNames[3] = {tr("Repeat Off"), tr("Repeat All"), tr("Repeat One")};
    const char* repeatIcons[3] = {"media-repeat-none", "media-repeat-all", "media-repeat-single"};
    for (int i = 0; i < 3; ++i) {
        m_actRepeat[i] = new QAction(repeatNames[i], this);
        m_actRepeat[i]->setIcon(breezeIcon(repeatIcons[i]));
    }

    m_actVolUp = new QAction(tr("Increase Volume"), this);
    m_actVolUp->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Up));
    m_actVolUp->setIcon(breezeIcon("audio-volume-high"));
    m_actVolDown = new QAction(tr("Decrease Volume"), this);
    m_actVolDown->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Down));
    m_actVolDown->setIcon(breezeIcon("audio-volume-low"));

    m_actFind = new QAction(tr("Search"), this);
    m_actFind->setShortcut(QKeySequence::Find);
    m_actFind->setIcon(breezeIcon("edit-find"));
    m_actReveal = new QAction(tr("Show Current Song"), this);
    m_actReveal->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_L));
    m_actReveal->setIcon(breezeIcon("document-open"));

    m_actAbout = new QAction(tr("About bMusic"), this);
    m_actAbout->setMenuRole(QAction::AboutRole);
    m_actAbout->setIcon(breezeIcon("help-about"));

    // Jendela pemutar Winamp Classic terpisah (bukan skin jendela utama).
    m_actWinampPlayer = new QAction(tr("Change Skin"), this);
    m_actWinampPlayer->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_W));
    // Pintasan berlaku juga saat fokus ada di jendela Winamp (skin bergantian).
    m_actWinampPlayer->setShortcutContext(Qt::ApplicationShortcut);
    m_actWinampPlayer->setIcon(breezeIcon("media-playback-start"));

    // Dua skin: 1) iTunes (bawaan), 2) Winamp (bawaan .wsz atau berkas pengguna).
    m_actItunesSkin = new QAction(tr("Skin 1: iTunes"), this);
    m_actItunesSkin->setIcon(breezeIcon("preferences-desktop-color"));
    m_actItunesSkin->setCheckable(true);
    m_actWinampBuiltinSkin = new QAction(tr("Skin 2: Classic"), this);
    m_actWinampBuiltinSkin->setIcon(breezeIcon("preferences-desktop-color"));
    m_actWinampBuiltinSkin->setCheckable(true);
    m_actWinampSkin = new QAction(tr("Skin from File…"), this);
    m_actWinampSkin->setIcon(breezeIcon("document-open"));
    m_actWinampSkinClear = new QAction(tr("Back to iTunes"), this);

    addActions({m_actAddFiles, m_actAddFolder, m_actSongInfo, m_actQuit, m_actMinimize, m_actMaximize,
                m_actClose, m_actPlayPause, m_actNext, m_actPrev, m_actShuffle, m_actVolUp, m_actVolDown,
                m_actFind, m_actReveal});
}

void MainWindow::buildMenus() {
    auto populate = [this](auto addMenu) {
        QMenu* file = addMenu(tr("&File"));
        file->setIcon(breezeIcon("folder"));
        file->addAction(m_actAddFiles);
        file->addAction(m_actAddFolder);
        file->addSeparator();
        file->addAction(m_actRemove);
        file->addSeparator();
        file->addAction(m_actSongInfo);
        file->addSeparator();
        file->addAction(m_actQuit);

        QMenu* control = addMenu(tr("&Controls"));
        control->setIcon(breezeIcon("media-playback-start"));
        control->addAction(m_actPlayPause);
        control->addAction(m_actNext);
        control->addAction(m_actPrev);
        control->addSeparator();
        control->addAction(m_actShuffle);
        m_repeatMenu = control->addMenu(tr("Repeat: Off"));
        m_repeatMenu->setIcon(breezeIcon("media-repeat-none"));
        for (QAction* a : m_actRepeat) m_repeatMenu->addAction(a);
        control->addSeparator();
        control->addAction(m_actVolUp);
        control->addAction(m_actVolDown);

        QMenu* view = addMenu(tr("&View"));
        view->setIcon(breezeIcon("view-list-details"));
        m_actShowSidebar = view->addAction(tr("Show Sidebar"));
        m_actShowSidebar->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_S));
        m_actShowSidebar->setCheckable(true);
        m_actShowSidebar->setChecked(true);
        view->addSeparator();
        view->addAction(m_actReveal);
        view->addAction(m_actFind);
        view->addSeparator();
        view->addSeparator();
        view->addAction(m_actWinampPlayer);

        QMenu* help = addMenu(tr("&Help"));
        help->setIcon(breezeIcon("help-about"));
        help->addAction(m_actAbout);
    };

    // Menu bar tersembunyi: Qt memakai menu native (DBusMenu) sehingga isinya
    // tampil di global menu panel, bukan di dalam jendela (pola bnote).
    auto* bar = new QMenuBar(this);
    bar->setObjectName(QStringLiteral("globalMenu"));
    bar->setNativeMenuBar(true);
    bar->setVisible(false);
    populate([bar](const QString& title) { return bar->addMenu(title); });
}

void MainWindow::buildWinampMenus() {
    // Menu global yang sama untuk jendela Winamp: action yang sama dipakai
    // di dua menu bar (bMusic dan Winamp), jadi tidak ada logika ganda.
    // Bar hanya dibuat sekali: WinampFrame dibuat lazy, pemanggil memastikan.
    // Bar menempel pada jendela host WinampFrame (satu-satunya jendela
    // tingkat atas mode Winamp, pola DockHost libaudqt Audacious).
    if (!m_winampFrame || !m_actAddFiles) return;
    auto* bar = new QMenuBar(m_winampFrame);
    bar->setObjectName(QStringLiteral("winampGlobalMenu"));
    bar->setNativeMenuBar(true);
    bar->setVisible(false);

    auto* file = bar->addMenu(tr("&File"));
    file->setIcon(breezeIcon("folder"));
    file->addAction(m_actAddFiles);
    file->addAction(m_actAddFolder);
    file->addSeparator();
    file->addAction(m_actRemove);
    file->addSeparator();
    file->addAction(m_actSongInfo);
    file->addSeparator();
    file->addAction(m_actQuit);

    auto* control = bar->addMenu(tr("&Controls"));
    control->setIcon(breezeIcon("media-playback-start"));
    control->addAction(m_actPlayPause);
    control->addAction(m_actNext);
    control->addAction(m_actPrev);
    control->addSeparator();
    control->addAction(m_actShuffle);
    m_winampRepeatMenu = control->addMenu(tr("Repeat: Off"));
    m_winampRepeatMenu->setIcon(breezeIcon("media-repeat-none"));
    for (QAction* a : m_actRepeat) m_winampRepeatMenu->addAction(a);
    control->addSeparator();
    control->addAction(m_actVolUp);
    control->addAction(m_actVolDown);

    auto* view = bar->addMenu(tr("&View"));
    view->setIcon(breezeIcon("view-list-details"));
    if (m_actShowSidebar) view->addAction(m_actShowSidebar);
    view->addSeparator();
    view->addAction(m_actReveal);
    view->addAction(m_actFind);
    view->addSeparator();
    view->addAction(m_actWinampPlayer);

    auto* help = bar->addMenu(tr("&Help"));
    help->setIcon(breezeIcon("help-about"));
    help->addAction(m_actAbout);
}

void MainWindow::wireSignals() {
    // ---- jendela & menu
    auto toggleMax = [this]() {
        if (isMaximized()) showNormal();
        else showMaximized();
    };
    connect(m_actMinimize, &QAction::triggered, this, &QWidget::showMinimized);
    connect(m_actMaximize, &QAction::triggered, this, toggleMax);
    connect(m_actClose, &QAction::triggered, this, &QWidget::close);

    // ---- transport
    connect(m_play, &QAbstractButton::clicked, this, &MainWindow::onPlayPause);
    connect(m_actPlayPause, &QAction::triggered, this, &MainWindow::onPlayPause);
    connect(m_next, &QAbstractButton::clicked, this, [this]() { skipBy(+1); });
    connect(m_actNext, &QAction::triggered, this, [this]() { skipBy(+1); });
    connect(m_prev, &QAbstractButton::clicked, this, [this]() { skipBy(-1); });
    connect(m_actPrev, &QAction::triggered, this, [this]() { skipBy(-1); });

    connect(m_shuffleBtn, &QAbstractButton::toggled, this, &MainWindow::setShuffle);
    connect(m_actShuffle, &QAction::triggered, this,
            [this]() { setShuffle(!m_player->shuffle()); });
    connect(m_repeatBtn, &QAbstractButton::clicked, this, &MainWindow::cycleRepeat);
    for (int i = 0; i < 3; ++i) {
        connect(m_actRepeat[i], &QAction::triggered, this,
                [this, i]() { setRepeat(static_cast<PlayerController::Repeat>(i)); });
    }

    // ---- volume
    connect(m_volume, &QSlider::valueChanged, m_player, &PlayerController::setVolume);
    connect(m_volume, &QSlider::valueChanged, this, &MainWindow::updateVolumeIcon);
    connect(m_volButton, &QAbstractButton::clicked, this, [this]() { m_volume->setValue(100); });
    connect(m_actVolUp, &QAction::triggered, this, [this]() { m_volume->setValue(m_volume->value() + 5); });
    connect(m_actVolDown, &QAction::triggered, this, [this]() { m_volume->setValue(m_volume->value() - 5); });

    // ---- sidebar: model sudah dipasang di buildUi(), jadi currentChanged tersambung dengan benar.
    connect(m_actShowSidebar, &QAction::triggered, this, &MainWindow::toggleSidebar);
    connect(m_actWinampPlayer, &QAction::triggered, this, &MainWindow::toggleWinampMode);
    connect(m_actItunesSkin, &QAction::triggered, this, &MainWindow::applyItunesSkinAction);
    connect(m_actWinampBuiltinSkin, &QAction::triggered, this, &MainWindow::applyBuiltinWinampSkinAction);
    connect(m_actWinampSkin, &QAction::triggered, this, &MainWindow::selectWinampSkin);
    connect(m_actWinampSkinClear, &QAction::triggered, this, &MainWindow::clearWinampSkin);
    connect(m_sidebarContainer, &SidebarContainer::sourceChanged, m_trackModel, &TrackTableModel::setSource);
    connect(m_sidebarContainer, &SidebarContainer::sourceChanged, this, [this](const Source& src) {
        configureTable();  // konfigurasi ulang setelah setModel/data refresh source
        onSourceChanged(src);
    });
    connect(m_sidebarView, &QWidget::customContextMenuRequested, this, &MainWindow::onSidebarContextMenu);
    connect(m_addPlaylist, &QAbstractButton::clicked, this, &MainWindow::createPlaylist);
    connect(m_playlistManager, &PlaylistManager::playlistsChanged, this, &MainWindow::onPlaylistsChanged);

    // ---- pemutar -> UI
    connect(m_player, &PlayerController::currentChanged, this, &MainWindow::onCurrentChanged);
    connect(m_player, &PlayerController::playingChanged, this, &MainWindow::onPlayingChanged);
    connect(m_player, &PlayerController::positionChanged, m_lcd, &LcdDisplay::setPosition);
    connect(m_player, &PlayerController::positionChanged, this, &MainWindow::onPlayerPosition);
    connect(m_player, &PlayerController::durationChanged, this, &MainWindow::onDurationChanged);
    connect(m_player, &PlayerController::loadFailed, this, [this](const QString& path, const QString& msg) {
        Q_UNUSED(msg);
        if (m_player->isLiveStream()) {
            onRadioFailed();  // stream radio: pesan halus di LCD, tanpa dialog error
            return;
        }
        m_status->setText(tr("Cannot play \"%1\"").arg(QFileInfo(path).fileName()));
        QTimer::singleShot(4000, this, [this]() { updateStatusBar(); });
    });
    connect(m_player, &PlayerController::finished, this, [this]() {
        m_lcd->setPosition(0);
        updateTransportState();
    });
    connect(m_lcd, &LcdDisplay::seekRequested, m_player, &PlayerController::seek);

    // ---- daftar lagu
    connect(m_table, &QAbstractItemView::activated, this, [this](const QModelIndex& idx) {
        if (!idx.isValid() || m_trackModel->isGroupHeader(idx)) return;  // header tidak memutar lagu
        playVisibleRow(idx.row());
    });
    connect(m_table, &QWidget::customContextMenuRequested, this, &MainWindow::onTableContextMenu);
    connect(m_table, &SongTable::filesDropped, this, &MainWindow::addPaths);
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            [this]() { updateTrackActions(); });
    // Kolom fixed distabilkan ukurannya jika header/model di-refresh.
    connect(m_table->horizontalHeader(), &QHeaderView::sectionResized, this,
            [this](int logical, int /*oldSize*/, int newSize) {
                if (m_applyingColumnWidths) return;
                auto* h = m_table->horizontalHeader();
                int fixed = -1;
                if (logical == TrackTableModel::ColPlaying) fixed = 28;
                else if (logical == TrackTableModel::ColTime) fixed = 68;
                else if (logical == TrackTableModel::ColGenre) fixed = 120;
                else if (logical == TrackTableModel::ColYear) fixed = 65;
                if (fixed > 0 && newSize != fixed) {
                    m_applyingColumnWidths = true;
                    h->resizeSection(logical, fixed);
                    m_applyingColumnWidths = false;
                }
            });
    connect(m_actRemove, &QAction::triggered, this, &MainWindow::removeSelected);
    connect(m_actSongInfo, &QAction::triggered, this, [this]() { editSongInfo(selectedTrackPath()); });

    // ---- grid & detail album
    connect(m_albumGrid, &AlbumGridView::albumActivated, this, &MainWindow::openAlbum);
    connect(m_albumGrid, &AlbumGridView::playAlbumRequested, this, [this](const QModelIndex& idx) {
        if (idx.isValid()) playAlbum(m_albumModel->albumAt(idx.row()), false);
    });
    connect(m_albumDetail, &AlbumDetailView::backRequested, this, &MainWindow::backToAlbumGrid);
    connect(m_albumDetail, &AlbumDetailView::playAlbumRequested, this,
            [this](bool shuffle) { playAlbum(m_openAlbum, shuffle); });
    connect(m_albumDetail, &AlbumDetailView::trackActivated, this, &MainWindow::playAlbumTrack);
    connect(m_player, &PlayerController::currentChanged, m_albumDetail, &AlbumDetailView::setNowPlaying);
    connect(m_player, &PlayerController::playingChanged, m_albumDetail, &AlbumDetailView::setPlaying);

    // ---- tampilan Artists
    connect(m_artistsView, &ArtistsView::playRequested, this, [this](const QVector<int>& trackIndices, bool shuffle) {
        QStringList order;
        order.reserve(trackIndices.size());
        for (int ti : trackIndices) {
            if (ti >= 0 && ti < m_library->size()) order.append(m_library->at(ti).path);
        }
        if (order.isEmpty()) return;
        if (shuffle) std::shuffle(order.begin(), order.end(), QRandomGenerator::securelySeeded());
        m_player->playQueue(order, 0);
    });
    connect(m_artistsView, &ArtistsView::trackActivated, this, [this](const QVector<int>& trackIndices, int row) {
        if (row < 0 || row >= trackIndices.size()) return;
        QStringList order;
        order.reserve(trackIndices.size());
        for (int ti : trackIndices) {
            if (ti >= 0 && ti < m_library->size()) order.append(m_library->at(ti).path);
        }
        if (order.isEmpty() || row >= order.size()) return;
        m_player->playQueue(order, row);
    });
    connect(m_player, &PlayerController::currentChanged, m_artistsView, &ArtistsView::setNowPlaying);
    connect(m_player, &PlayerController::playingChanged, m_artistsView, &ArtistsView::setPlaying);

    // ---- tampilan Genres
    connect(m_genresView, &GenresView::playRequested, this, [this](const QVector<int>& trackIndices, bool shuffle) {
        QStringList order; order.reserve(trackIndices.size());
        for (int ti : trackIndices) if (ti >= 0 && ti < m_library->size()) order.append(m_library->at(ti).path);
        if (order.isEmpty()) return;
        if (shuffle) std::shuffle(order.begin(), order.end(), QRandomGenerator::securelySeeded());
        m_player->playQueue(order, 0);
    });
    connect(m_genresView, &GenresView::trackActivated, this, [this](const QVector<int>& trackIndices, int row) {
        if (row < 0 || row >= trackIndices.size()) return;
        QStringList order; order.reserve(trackIndices.size());
        for (int ti : trackIndices) if (ti >= 0 && ti < m_library->size()) order.append(m_library->at(ti).path);
        if (order.isEmpty() || row >= order.size()) return;
        m_player->playQueue(order, row);
    });
    connect(m_player, &PlayerController::currentChanged, m_genresView, &GenresView::setNowPlaying);
    connect(m_player, &PlayerController::playingChanged, m_genresView, &GenresView::setPlaying);

    // ---- Radio
    connect(m_radioView, &RadioView::stationActivated, this, &MainWindow::startRadio);
    connect(m_radioView, &RadioView::stationPlayRequested, this, &MainWindow::startRadio);
    connect(m_player, &PlayerController::streamMetadataChanged, this, &MainWindow::onRadioMetadataChanged);
    connect(m_player, &PlayerController::streamBuffering, this, &MainWindow::onRadioBuffering);
    connect(m_player, &PlayerController::streamReconnectStatus, this, [this](int attempt, int max) {
        if (!m_player->isLiveStream()) return;
        if (attempt > 0) {
            m_radioReconnectText = tr("Reconnecting (%1/%2)...").arg(attempt).arg(max);
            m_radioConnecting = true;
            m_radioFailed = false;
            m_radioTimeout.stop();  // proses reconnect yang mengambil alih pemantauan
            m_radioView->setBuffering(true);
            m_radioView->setPlaying(false);
        } else {
            m_radioReconnectText.clear();
        }
        updateRadioLcd();
    });
    connect(m_radioView, &RadioView::stationsChanged, this, [this]() {
        updateStatusBar();
        updateTransportState();
    });
    connect(m_radioView, &RadioView::sleepExpired, this, [this]() {
        if (m_player->isLiveStream()) m_player->stop();  // sleep timer: hentikan radio
    });
    connect(m_radioView, &RadioView::logoCached, this, [this](const QString& url) {
        rebuildTrayFavorites();  // ikon logo di submenu favorit menyusul setelah unduhan
        if (url == m_radioNowLogoUrl) {
            updateMpris();  // logo stasiun aktif tiba -> perbarui artUrl
            loadRadioLogoForLcd(url);
            updateRadioLcd();
        }
    });
    connect(m_radioView, &RadioView::thumbReady, this, [this](const QString& url) {
        if (url == m_radioNowLogoUrl) {
            loadRadioLogoForLcd(url);
            updateRadioLcd();
        }
    });
    connect(m_player, &PlayerController::streamQualityChanged, this, &MainWindow::onRadioQuality);
    // Klik judul di LCD (mode radio) -> dialog riwayat lagu siaran.
    connect(m_lcd, &LcdDisplay::titleClicked, this, [this]() { m_radioView->openHistoryDialog(); });
    // Mode Buffer (Normal / Koneksi Lambat) dari menu ⋮ -> terapkan ke pemutar.
    connect(m_radioView, &RadioView::bufferModeChanged, this, [this](bool slow) {
        m_player->setSlowBufferMode(slow);
        // Mode lambat: beri waktu koneksi lebih lama sebelum dianggap offline.
        m_radioTimeout.setInterval(slow ? 30000 : 12000);
    });

    m_player->setSlowBufferMode(m_radioView->slowBufferMode());  // terapkan pilihan tersimpan
    m_radioTimeout.setSingleShot(true);
    m_radioTimeout.setInterval(m_radioView->slowBufferMode() ? 30000 : 12000);
    connect(&m_radioTimeout, &QTimer::timeout, this, &MainWindow::onRadioTimeout);
    // Timer durasi dengar radio: hanya berdetak saat stream benar-benar berbunyi, dan
    // hanya memperbarui label timer di LCD (tidak memicu update MPRIS tiap detik).
    m_radioElapsedTimer.setInterval(1000);
    connect(&m_radioElapsedTimer, &QTimer::timeout, this, [this]() {
        if (!m_player->isLiveStream() || !m_player->isPlaying()) return;
        ++m_radioElapsedSec;
        m_lcd->setRadioElapsed(radioElapsedText());
    });

    // ---- MPRIS2 (applet media desktop / keyboard media)
    if (m_mpris->registerService()) {
        connect(m_mpris, &Mpris2::playPauseRequested, this, &MainWindow::onPlayPause);
        connect(m_mpris, &Mpris2::playRequested, this, [this]() {
            if (!m_player->isPlaying()) onPlayPause();
        });
        connect(m_mpris, &Mpris2::pauseRequested, this, [this]() {
            if (m_player->isPlaying()) onPlayPause();
        });
        connect(m_mpris, &Mpris2::stopRequested, this, [this]() {
            if (m_player->isLiveStream() || m_player->hasQueue()) m_player->stop();
        });
        connect(m_mpris, &Mpris2::nextRequested, this, [this]() { skipBy(+1); });
        connect(m_mpris, &Mpris2::previousRequested, this, [this]() { skipBy(-1); });
        connect(m_mpris, &Mpris2::seekRequested, this, [this](qlonglong offsetUs) {
            m_player->seek(m_player->positionMs() + offsetUs / 1000);
        });
        connect(m_mpris, &Mpris2::setPositionRequested, this,
                [this](qlonglong posUs) { m_player->seek(posUs / 1000); });
        connect(m_mpris, &Mpris2::raiseRequested, this, [this]() {
            showNormal();
            raise();
            activateWindow();
        });
        connect(m_mpris, &Mpris2::quitRequested, this, &QWidget::close);
        connect(m_mpris, &Mpris2::openUriRequested, this, [this](const QString& uri) {
            const QString local = QUrl(uri).isLocalFile() ? QUrl(uri).toLocalFile() : uri;
            if (QFileInfo::exists(local)) openPaths({local}, true);
        });
        connect(m_mpris, &Mpris2::shuffleRequested, this, &MainWindow::setShuffle);
        connect(m_mpris, &Mpris2::loopStatusRequested, this, [this](const QString& s) {
            setRepeat(s == QStringLiteral("Track")    ? PlayerController::Repeat::One
                      : s == QStringLiteral("Playlist") ? PlayerController::Repeat::All
                                                        : PlayerController::Repeat::Off);
        });
        connect(m_mpris, &Mpris2::volumeRequested, this,
                [this](double v) { m_volume->setValue(qRound(v * 100)); });
    }

    connect(m_albumModel, &AlbumListModel::changed, this, [this]() {
        updateStatusBar();
        updateTransportState();
        if (!m_openAlbum.key.isEmpty()) {
            const int row = m_albumModel->rowOfKey(m_openAlbum.key);
            if (row >= 0) m_openAlbum = m_albumModel->albumAt(row);
        }
    });

    // ---- model
    auto refreshAfterLibrary = [this]() {
        m_trackModel->refresh();
        configureTable();  // pastikan header tetap stretch/fixed setelah refresh data
        updateStatusBar();
        updateTransportState();
        scheduleSave();
    };
    connect(m_library, &TrackLibrary::libraryChanged, this, refreshAfterLibrary);
    connect(m_library, &TrackLibrary::trackChanged, this, [this]() {
        if (m_currentSource.type == SourceType::RecentlyPlayed ||
            m_currentSource.type == SourceType::TopPlayed) {
            m_trackModel->setSource(m_currentSource);  // urutan berubah setelah statistik putar
        } else {
            m_trackModel->refresh();
            configureTable();
        }
        updateStatusBar();
        updateTransportState();
    });

    // ---- pencarian
    connect(m_search, &QLineEdit::textChanged, this, [this]() { m_filterTimer.start(); });
    connect(&m_filterTimer, &QTimer::timeout, this, [this]() {
        const QString text = m_search->text().trimmed();
        m_trackModel->setSearchText(text);
        m_albumModel->setSearchText(text);  // grid: judul album atau artis
        if (m_artistsView) m_artistsView->setSearchText(text);  // panel kiri artis
        if (m_genresView) m_genresView->setSearchText(text);
        if (m_radioView) m_radioView->setSearchText(text);
        updateStatusBar();
        updateTransportState();
    });
    connect(m_actFind, &QAction::triggered, this, &MainWindow::focusSearch);
    connect(m_actReveal, &QAction::triggered, this, &MainWindow::revealCurrent);

    // ---- berkas & lain-lain
    connect(m_actAddFiles, &QAction::triggered, this, &MainWindow::addFilesDialog);
    connect(m_actAddFolder, &QAction::triggered, this, &MainWindow::addFolderDialog);
    connect(m_actQuit, &QAction::triggered, this, &QWidget::close);
    connect(m_actAbout, &QAction::triggered, this, &MainWindow::about);
    connect(&m_saveTimer, &QTimer::timeout, this, &MainWindow::saveLibrary);
}

// ====================================================================== pemindai & library

void MainWindow::startScanner() {
    m_scanCancel = std::make_shared<std::atomic_bool>(false);
    m_scanner = new Scanner(m_scanCancel);
    m_scanner->moveToThread(&m_scanThread);
    connect(&m_scanThread, &QThread::finished, m_scanner, &QObject::deleteLater);
    connect(m_scanner, &Scanner::batchReady, this, &MainWindow::onBatchReady);
    connect(m_scanner, &Scanner::progress, this, [this](int n) {
        m_scannedCount = n;
        updateStatusBar();
    });
    connect(m_scanner, &Scanner::finished, this, &MainWindow::onScanFinished);
    m_scanThread.start();
}

void MainWindow::loadLibrary() {
    m_library->load();
}

void MainWindow::addPaths(const QStringList& paths) {
    if (paths.isEmpty()) return;
    if (!m_scanner) {  // belum siap: simpan, diproses setelah pemindai berjalan
        m_startupPaths += paths;
        return;
    }
    ++m_pendingScans;
    m_scannedCount = 0;
    Scanner* scanner = m_scanner;
    const QStringList known = m_library->paths();
    QMetaObject::invokeMethod(scanner, [scanner, paths, known]() { scanner->scan(paths, known); }, Qt::QueuedConnection);
    updateStatusBar();
}

void MainWindow::openPaths(const QStringList& paths, bool play) {
    QStringList abs;
    for (const QString& p : paths) {
        const QFileInfo fi(p);
        if (fi.exists()) abs.append(QDir::cleanPath(fi.absoluteFilePath()));
    }
    if (abs.isEmpty()) return;
    if (!m_scanner) {  // dipanggil sebelum library/pemindai siap
        m_startupPaths += abs;
        m_startupPlay = m_startupPlay || play;
        return;
    }

    m_pendingPlayPath.clear();
    m_pendingPlayDir.clear();
    if (play) {
        if (QFileInfo(abs.first()).isDir()) m_pendingPlayDir = abs.first();
        else m_pendingPlayPath = abs.first();
    }
    addPaths(abs);
    if (play) tryPendingPlay(false);
}

void MainWindow::onBatchReady(const TrackList& tracks) {
    TrackList adjusted = tracks;
    LibraryStore::applyInfo(adjusted);
    m_library->addTracks(adjusted);
    tryPendingPlay(false);
    updateStatusBar();
    updateTransportState();
}

void MainWindow::onScanFinished() {
    m_pendingScans = qMax(0, m_pendingScans - 1);
    if (m_pendingScans == 0) tryPendingPlay(true);
    updateStatusBar();
    updateTransportState();
    scheduleSave();
}

void MainWindow::tryPendingPlay(bool final) {
    if (!m_pendingPlayPath.isEmpty()) {
        const int ti = m_library->indexOfPath(m_pendingPlayPath);
        if (ti >= 0) {
            int row = rowOfTrackIndex(ti);
            if (row < 0 && (!m_search->text().isEmpty() || m_currentSource.type != SourceType::Music)) {
                // Lagu baru tersaring oleh pencarian/sumber sidebar -> tampilkan Music lagi.
                m_search->clear();
                m_trackModel->setSearchText(QString());
                applySource(Source{});
                row = rowOfTrackIndex(ti);
            }
            if (row >= 0) {
                m_pendingPlayPath.clear();
                m_pendingPlayDir.clear();
                playVisibleRow(row);
                return;
            }
        }
    } else if (!m_pendingPlayDir.isEmpty()) {
        const QString prefix = m_pendingPlayDir + QLatin1Char('/');
        const auto indices = m_trackModel->visibleTrackIndices();
        for (int ti : indices) {
            if (m_library->at(ti).path.startsWith(prefix)) {
                m_pendingPlayPath.clear();
                m_pendingPlayDir.clear();
                playVisibleRow(m_trackModel->rowOfTrackIndex(ti));
                return;
            }
        }
    } else {
        return;
    }

    if (final) {
        m_pendingPlayPath.clear();
        m_pendingPlayDir.clear();
    }
}

void MainWindow::scheduleSave() {
    m_saveTimer.start();
}

void MainWindow::saveLibrary() {
    m_library->save();
}

// ====================================================================== pemutaran

int MainWindow::rowOfTrackIndex(int trackIndex) const {
    return m_trackModel->rowOfTrackIndex(trackIndex);
}

void MainWindow::playVisibleRow(int row) {
    if (!m_trackModel->isTrackRow(row)) return;
    const auto indices = m_trackModel->visibleTrackIndices();  // headergroups terlewati
    QStringList order;
    order.reserve(int(indices.size()));
    for (int ti : indices) order.append(m_library->at(ti).path);

    const int ti = m_trackModel->trackIndexAt(row);
    const auto it = std::find(indices.begin(), indices.end(), ti);
    const int queueIndex = it == indices.end() ? 0 : int(it - indices.begin());
    m_player->playQueue(order, queueIndex);
}

void MainWindow::updateContentPage() {
    if (!m_contentStack) return;
    QWidget* page = m_table;
    if (m_currentSource.type == SourceType::Albums) page = m_albumGrid;
    else if (m_currentSource.type == SourceType::Artists) page = m_artistsView;
    else if (m_currentSource.type == SourceType::Genres) page = m_genresView;
    else if (m_currentSource.type == SourceType::Radio) page = m_radioView;
    if (m_contentStack->currentWidget() != page) m_contentStack->setCurrentWidget(page);
    if (m_currentSource.type == SourceType::Radio && m_radioView) {
        QElapsedTimer t;
        t.start();
        m_radioView->ensureLogos();
        qInfo("bMusic: Radio tab open ensureLogos %lld ms", static_cast<long long>(t.elapsed()));
    }
    if (m_currentSource.type == SourceType::Artists && m_artistsView) m_artistsView->ensureDefaultSelection();
    if (m_currentSource.type == SourceType::Genres && m_genresView) m_genresView->ensureDefaultSelection();
}

void MainWindow::openAlbum(const QModelIndex& index) {
    if (!index.isValid() || !m_albumModel) return;
    m_openAlbum = m_albumModel->albumAt(index.row());
    m_albumDetail->setAlbum(m_openAlbum);
    m_albumDetail->setNowPlaying(m_player->currentPath());
    m_albumDetail->setPlaying(m_player->isPlaying());
    m_contentStack->setCurrentWidget(m_albumDetail);
}

void MainWindow::backToAlbumGrid() {
    if (m_contentStack) m_contentStack->setCurrentWidget(m_albumGrid);
}

void MainWindow::playAlbum(const AlbumEntry& album, bool shuffle) {
    QStringList order;
    order.reserve(album.trackIndices.size());
    for (int ti : album.trackIndices) {
        if (ti >= 0 && ti < m_library->size()) order.append(m_library->at(ti).path);
    }
    if (order.isEmpty()) return;
    if (shuffle) {
        std::shuffle(order.begin(), order.end(), QRandomGenerator::securelySeeded());
    }
    m_player->playQueue(order, 0);
}

void MainWindow::playAlbumTrack(int row) {
    const QVector<int> indices = m_albumDetail->trackIndices();
    if (row < 0 || row >= indices.size()) return;
    QStringList order;
    order.reserve(indices.size());
    for (int ti : indices) {
        if (ti >= 0 && ti < m_library->size()) order.append(m_library->at(ti).path);
    }
    if (order.isEmpty() || row >= order.size()) return;
    m_player->playQueue(order, row);
}

void MainWindow::onPlayPause() {
    if (m_player->isLiveStream() || m_player->hasQueue()) {
        m_player->togglePlayPause();
        return;
    }
    if (m_currentSource.type == SourceType::Albums) {
        if (m_albumModel->albumCount() > 0) {
            if (m_contentStack->currentWidget() == m_albumDetail && !m_openAlbum.trackIndices.isEmpty()) {
                playAlbum(m_openAlbum, false);
            } else {
                playAlbum(m_albumModel->albumAt(0), false);
            }
        }
        return;
    }
    if (m_currentSource.type == SourceType::Artists) {
        if (m_artistsView && m_artistsView->visibleSongCount() > 0) m_artistsView->playSelected(false);
        return;
    }
    if (m_currentSource.type == SourceType::Genres) {
        if (m_genresView && m_genresView->visibleSongCount() > 0) m_genresView->playSelected(false);
        return;
    }
    if (m_currentSource.type == SourceType::Radio) {
        restoreLastRadio();  // tombol Play di halaman Radio: putar stasiun terakhir
        return;
    }
    if (m_trackModel->trackRowCount() == 0) return;
    const QModelIndexList sel = m_table->selectionModel()->selectedRows();
    int row = 0;
    while (row < m_trackModel->rowCount() && !m_trackModel->isTrackRow(row)) ++row;
    if (!sel.isEmpty() && m_trackModel->isTrackRow(sel.first().row())) row = sel.first().row();
    playVisibleRow(row);
}

void MainWindow::onCurrentChanged(const QString& path) {
    if (m_player->isLiveStream()) {
        m_trackModel->setNowPlaying(QString());
        m_albumDetail->setNowPlaying(QString());
        m_artistsView->setNowPlaying(QString());
        m_genresView->setNowPlaying(QString());
        m_radioView->setNowPlayingUrl(path);
        m_playCounted = false;
        m_lastPosition = 0;
        updateRadioLcd();
        updateStatusBar();
        updateTransportState();
        // Show radio station logo in sidebar cover art
        if (m_sidebarContainer) m_sidebarContainer->setCoverArt(m_radioNowLogo);
        return;
    }

    clearRadioState();

    const Track* found = m_library->findByPath(path);
    Track t;
    if (found) {
        t = *found;
    } else {
        t.id = path;
        t.path = path;
        t.title = QFileInfo(path).completeBaseName();
    }
    if (path != m_lastCoverPath) {
        m_lastCover = coverFor(path);
        m_lastCoverPath = path;
        if (m_lastCover.isNull()) fetchCoverAsync(path, t);
    }
    m_lcd->showTrack(t, m_lastCover);
    if (m_sidebarContainer) m_sidebarContainer->setCoverArt(m_lastCover);
    m_trackModel->setNowPlaying(path);
    m_albumDetail->setNowPlaying(path);
    m_artistsView->setNowPlaying(path);
    m_genresView->setNowPlaying(path);
    m_playCounted = false;
    m_lastPosition = 0;
    updateTransportState();
    updateMpris();  // metadata lagu -> MPRIS2
}

void MainWindow::onPlayingChanged(bool playing) {
    m_play->setGlyph(playing ? Glyph::Pause : Glyph::Play);
    m_play->setToolTip(playing ? tr("Pause") : tr("Play"));
    m_actPlayPause->setText(playing ? tr("Pause") : tr("Play"));
    m_actPlayPause->setIcon(breezeIcon(playing ? "media-playback-pause" : "media-playback-start"));
    m_trackModel->setPlaying(playing);
    m_albumDetail->setPlaying(playing);
    m_artistsView->setPlaying(playing);
    m_genresView->setPlaying(playing);
    m_radioView->setPlaying(playing);

    if (m_player->isLiveStream()) {
        if (playing) {
            m_radioTimeout.stop();
            m_radioReconnectText.clear();  // audio jalan lagi: status reconnect disembunyikan
            m_radioConnecting = false;
            m_radioFailed = false;
            m_radioView->setBuffering(false);
        }
        updateRadioLcd();  // LIVE hanya menyala saat audio benar-benar berjalan
    }
    updateMpris();  // PlaybackStatus Playing/Paused -> MPRIS2
}

void MainWindow::onRadioMetadataChanged(const QString& title) {
    if (!m_player->isLiveStream()) return;
    m_radioMetadata = title.trimmed();
    m_radioView->recordRadioHistory(m_radioMetadata, m_radioNowName);  // riwayat ICY sesi ini
    updateRadioLcd();
}

void MainWindow::onRadioQuality(const QString& codec, int bitrate) {
    if (!m_player->isLiveStream()) {
        m_radioQualityText.clear();
        m_radioBitrateText.clear();
        return;
    }
    // Ringkas: "AAC 128 kbps" / "AAC" / "128 kbps" (kosong bila metadata belum terbaca).
    const QString c = codec.trimmed();
    const QString b = bitrate > 0 ? tr("%1 kbps").arg(bitrate) : QString();
    m_radioQualityText = c.isEmpty() ? b : (b.isEmpty() ? c : c + QLatin1Char(' ') + b);
    // LCD hanya menampilkan bitrate agar baris kedua tetap ringkas.
    if (bitrate > 0) m_radioBitrateText = b;
    updateRadioLcd();
}

void MainWindow::onRadioBuffering(bool buffering) {
    if (!m_player->isLiveStream()) return;
    m_radioConnecting = buffering;
    if (buffering) m_radioFailed = false;
    m_radioView->setBuffering(buffering);
    updateRadioLcd();
}

void MainWindow::onRadioFailed() {
    if (!m_player->isLiveStream()) return;
    m_radioTimeout.stop();
    m_radioReconnectText.clear();
    m_radioConnecting = false;
    m_radioFailed = true;
    m_radioView->setBuffering(false);
    m_radioView->setPlaying(false);
    updateRadioLcd();
    m_status->setText(tr("Stream offline / failed to connect"));
    QTimer::singleShot(4000, this, [this]() { updateStatusBar(); });
}

void MainWindow::onRadioTimeout() {
    if (m_player->isLiveStream() && !m_player->isPlaying()) onRadioFailed();
}

void MainWindow::startRadio(const RadioStation& s) {
    m_radioNowUrl = s.streamUrl;
    m_radioNowName = s.name;
    // Baris kedua LCD: kota • genre; bitrate menyusul dari metadata stream.
    QStringList place;
    if (!s.city.isEmpty()) place << s.city;
    else if (!s.region.isEmpty()) place << s.region;
    if (!s.genre.isEmpty()) place << s.genre;
    m_radioNowSubtitle = place.join(QStringLiteral(" • "));
    m_radioNowLogoUrl = s.logoUrl;
    m_radioMetadata.clear();
    m_radioReconnectText.clear();
    m_radioElapsedSec = 0;       // stasiun baru: timer dengar mulai dari 00:00:00
    m_radioElapsedTimer.stop();
    m_radioQualityText.clear();  // kualitas dibaca ulang dari metadata stream baru
    m_radioBitrateText = s.bitrate > 0 ? tr("%1 kbps").arg(s.bitrate) : QString();
    m_radioNowLogo = QImage();
    loadRadioLogoForLcd(m_radioNowLogoUrl);
    m_radioConnecting = true;
    m_radioFailed = false;
    // Riwayat stasiun terakhir: diputar lagi oleh tombol Play di halaman Radio.
    QSettings st;
    st.setValue(QStringLiteral("radioLastStationId"), s.id);
    st.setValue(QStringLiteral("radioLastStationUrl"), s.streamUrl);
    m_radioView->setNowPlayingUrl(s.streamUrl);
    m_radioView->setBuffering(true);
    updateRadioLcd();  // status menyambung tampil seketika, sebelum stream menjawab
    ++m_radioResolveGen;
    const QString path = QUrl(s.streamUrl).path().toLower();
    if (path.endsWith(QStringLiteral(".pls")) ||
        (path.endsWith(QStringLiteral(".m3u")) && !path.endsWith(QStringLiteral(".m3u8")))) {
        resolveAndPlayRadio(s.streamUrl, m_radioResolveGen);  // resolver: ekstrak URL stream dulu
    } else {
        m_player->playUrl(QUrl(s.streamUrl), s.streamUrl);
    }

    // Request logo from cache for LCD display
    if (!s.logoUrl.isEmpty()) {
        m_radioView->requestLogoForStation(s.logoUrl);
    }
}

void MainWindow::resolveAndPlayRadio(const QString& playlistUrl, int generation) {
    QNetworkRequest req{QUrl(playlistUrl)};
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("bMusic/1.0 (playlist resolver)"));
    QNetworkReply* reply = m_net->get(req);
    QTimer::singleShot(10000, reply, [reply]() { reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, playlistUrl]() {
        reply->deleteLater();
        if (generation != m_radioResolveGen) return;  // pengguna sudah memilih stasiun lain

        QString resolved;
        if (reply->error() == QNetworkReply::NoError) {
            const QString text = QString::fromUtf8(reply->readAll());
            const bool pls = QUrl(playlistUrl).path().toLower().endsWith(QStringLiteral(".pls"));
            resolved = pls ? parsePlsUrl(text) : parseM3uUrl(text);
        }
        if (resolved.isEmpty()) resolved = playlistUrl;  // gagal resolve: coba URL asli
        if (!m_player->isLiveStream() && generation != m_radioResolveGen) return;
        m_player->playUrl(QUrl(resolved), m_radioNowUrl.isEmpty() ? playlistUrl : m_radioNowUrl);
    });
}

// Isi LCD mode radio: baris 1 judul ICY (atau nama stasiun), baris 2 status/pill + meta.
// Nama stasiun hanya diulang di baris 2 bila baris 1 sudah berisi judul lagu.
QString MainWindow::radioElapsedText() const {
    const int s = qMax(0, m_radioElapsedSec);
    return QStringLiteral("%1:%2:%3")
        .arg(s / 3600, 2, 10, QLatin1Char('0'))
        .arg((s / 60) % 60, 2, 10, QLatin1Char('0'))
        .arg(s % 60, 2, 10, QLatin1Char('0'));
}

void MainWindow::loadRadioLogoForLcd(const QString& logoUrl) {
    if (logoUrl.isEmpty() || !m_radioView) {
        m_radioNowLogo = QImage();
        return;
    }
    // Sumber sama dengan grid: thumbnail final (rounded) -> cache disk radio_logos.
    QImage img = m_radioView->thumbForUrl(logoUrl);
    if (img.isNull()) {
        const QString path = m_radioView->localLogoPath(logoUrl);
        if (!path.isEmpty()) img = QImage(path);
    }
    m_radioNowLogo = img;
}

void MainWindow::updateRadioLcd() {
    // Selagi stasiun .pls/.m3u masih di-resolve, pemutar belum berstatus live; LCD tetap
    // menampilkan status menyambung agar tidak tertinggal pada item yang lama.
    if (!m_player->isLiveStream() && !m_radioConnecting) {
        m_radioElapsedTimer.stop();
        return;
    }

    const QString station = m_radioNowName.isEmpty() ? m_radioNowUrl : m_radioNowName;
    const bool live = m_player->isLiveStream();
    const bool playing = live && m_player->isPlaying();
    const bool hasTitle = !m_radioMetadata.isEmpty();

    // "Jakarta • Pop • 128 kbps"
    QStringList bits;
    if (!m_radioNowSubtitle.isEmpty()) bits << m_radioNowSubtitle;
    if (!m_radioBitrateText.isEmpty()) bits << m_radioBitrateText;
    const QString meta = bits.join(QStringLiteral(" • "));

    QStringList activeBits;
    if (hasTitle) activeBits << station;
    if (!meta.isEmpty()) activeBits << meta;
    const QString activeMeta = activeBits.join(QStringLiteral(" • "));

    // Timer durasi dengar: berjalan hanya saat playing; jeda mempertahankan angka.
    if (playing) {
        if (!m_radioElapsedTimer.isActive()) m_radioElapsedTimer.start();
    } else {
        m_radioElapsedTimer.stop();
    }

    LcdDisplay::RadioLcd radio;
    radio.logo = m_radioNowLogo;
    radio.detail = m_radioQualityText;
    radio.elapsed = radioElapsedText();

    // Mendahulukan status menyambung/membuffer: stasiun baru belum tentu langsung
    // berbunyi, dan audio lama bisa masih berjalan sebentar saat stasiun diganti.
    if (m_radioFailed) {
        radio.phase = LcdDisplay::RadioPhase::Offline;
        radio.title = station;
        radio.status = tr("Stream offline / failed to connect");
    } else if (m_radioConnecting || !m_radioReconnectText.isEmpty()) {
        radio.phase = LcdDisplay::RadioPhase::Loading;
        radio.title = station;
        radio.status = !m_radioReconnectText.isEmpty()
                           ? m_radioReconnectText
                           : (hasTitle ? tr("Buffering...") : tr("Connecting..."));
    } else if (playing) {
        radio.phase = LcdDisplay::RadioPhase::Playing;
        radio.title = hasTitle ? m_radioMetadata : station;
        radio.meta = activeMeta;
    } else {
        radio.phase = LcdDisplay::RadioPhase::Paused;
        radio.title = hasTitle ? m_radioMetadata : station;
        radio.meta = activeMeta;
    }
    m_lcd->showRadio(radio);
    // LCD Winamp: baris 1 judul ICY/nama stasiun, baris 2 nama stasiun + kota/genre/bitrate.
    // Tanda bullet diganti '-' karena font bitmap skin tidak punya glyph bullet.
    QString winampMeta = meta;
    winampMeta.replace(QStringLiteral(" \u2022 "), QStringLiteral(" - "));
    QString winampSecond;
    if (hasTitle && !station.isEmpty()) winampSecond = station;
    if (!winampMeta.isEmpty()) {
        if (!winampSecond.isEmpty()) winampSecond += QStringLiteral(" - ");
        winampSecond += winampMeta;
    }
    if (m_winampFrame)
        m_winampFrame->setRadioInfo(radio.title, winampSecond);
    updateMpris();  // metadata ICY / status berubah -> kirim ke applet media
}

// Next/Previous: radio berpindah stasiun dalam daftar tampil; lagu biasa maju antrean.
void MainWindow::skipBy(int delta) {
    if (m_player->isLiveStream()) {
        m_radioView->playAdjacentStation(delta);
        return;
    }
    if (delta > 0) m_player->next();
    else m_player->previous();
}

// Tombol Play di halaman Radio saat tidak ada yang diputar: lanjutkan stasiun terakhir.
void MainWindow::restoreLastRadio() {
    const QSettings st;
    const QString id = st.value(QStringLiteral("radioLastStationId")).toString();
    if (!id.isEmpty() && m_radioView->playStationById(id)) return;
    // Fallback: URL terakhir (id bisa berubah bila stasiun diedit) lalu stasiun pertama.
    const QString url = st.value(QStringLiteral("radioLastStationUrl")).toString();
    if (!url.isEmpty()) {
        const auto all = m_radioView->allStations();
        for (const RadioStation& s : all) {
            if (s.streamUrl == url) { startRadio(s); return; }
        }
    }
    if (m_radioView->visibleStationCount() > 0) m_radioView->playAdjacentStation(+1);
}

// Sinkron metadata & status pemutar ke MPRIS2 (org.mpris.MediaPlayer2.Player).
void MainWindow::updateMpris() {
    if (!m_mpris) return;
    const bool live = m_player->isLiveStream();

    QVariantMap meta;
    if (live) {
        // xesam:title: judul ICY bila ada, kalau tidak nama stasiun.
        const QString title = m_radioMetadata.isEmpty() ? m_radioNowName : m_radioMetadata;
        if (!title.isEmpty()) meta.insert(QStringLiteral("xesam:title"), title);
        if (!m_radioNowName.isEmpty())
            meta.insert(QStringLiteral("xesam:artist"), QStringList{m_radioNowName});
        if (!m_radioNowUrl.isEmpty()) meta.insert(QStringLiteral("xesam:url"), m_radioNowUrl);
        // mpris:artUrl: file lokal hasil cache RadioLogoCache.
        const QString art = m_radioView->localLogoPath(m_radioNowLogoUrl);
        if (!art.isEmpty()) meta.insert(QStringLiteral("mpris:artUrl"), QUrl::fromLocalFile(art).toString());
        // mpris:trackid omitted for compatibility (no track list)
    } else {
        const QString path = m_player->currentPath();
        const Track* t = m_library->findByPath(path);
        const QString title = t && !t->title.isEmpty() ? t->title : QFileInfo(path).completeBaseName();
        if (!title.isEmpty()) meta.insert(QStringLiteral("xesam:title"), title);
        if (t && !t->artist.isEmpty()) meta.insert(QStringLiteral("xesam:artist"), QStringList{t->artist});
        if (t && !t->album.isEmpty()) meta.insert(QStringLiteral("xesam:album"), t->album);
        if (!path.isEmpty()) meta.insert(QStringLiteral("xesam:url"), QUrl::fromLocalFile(path).toString());
        // MPRIS hanya bisa menunjuk berkas nyata: materialkan sampul (cover
        // tertanam/folder) ke cache lokal sekali saat lagu ini diputar.
        const QString cover = LibraryStore::coverPath(path);
        if (!cover.isEmpty() && !QFile::exists(cover)) {
            const QImage art = CoverArt::load(path);
            if (!art.isNull()) LibraryStore::saveCover(path, art);
        }
        if (!cover.isEmpty() && QFile::exists(cover))
            meta.insert(QStringLiteral("mpris:artUrl"), QUrl::fromLocalFile(cover).toString());
        if (t && t->durationMs > 0) meta.insert(QStringLiteral("mpris:length"), qint64(t->durationMs) * 1000);
        // mpris:trackid omitted for compatibility (no track list)
    }
    m_mpris->setMetadata(meta);

    m_mpris->setPlaybackStatus(m_player->isPlaying() ? QStringLiteral("Playing")
                                                     : (live || m_player->hasQueue() ? QStringLiteral("Paused")
                                                                                     : QStringLiteral("Stopped")));
    m_mpris->setCanPlay(live || m_player->hasQueue() || m_radioView->visibleStationCount() > 0);
    m_mpris->setCanGoNext(live || m_player->hasQueue());
    m_mpris->setCanGoPrevious(live || m_player->hasQueue());
    m_mpris->setCanSeek(!live && m_player->hasQueue());
    m_mpris->setPositionUs(live ? 0 : m_player->positionMs() * 1000);
    m_mpris->setShuffleState(m_player->shuffle());
    m_mpris->setLoopStatusState(m_player->repeat() == PlayerController::Repeat::One ? QStringLiteral("Track")
                                : m_player->repeat() == PlayerController::Repeat::All ? QStringLiteral("Playlist")
                                                                                      : QStringLiteral("None"));
    m_mpris->setVolumeState(m_volume->value() / 100.0);
}

// System tray: kontrol cepat Play/Pause & Stop + submenu "Radio Favorit".
void MainWindow::buildTray() {
    qDebug() << "QSystemTrayIcon::isSystemTrayAvailable()" << QSystemTrayIcon::isSystemTrayAvailable();
    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        qDebug() << "System tray not available";
        return;
    }
    m_tray = new QSystemTrayIcon(this);
    qDebug() << "Tray created";
    m_tray->setIcon(Theme::appIcon());
    m_tray->setToolTip(tr("bMusic"));

    m_trayMenu = new QMenu(this);
    m_trayMenu->setObjectName(QStringLiteral("trayMenu"));
    m_trayPlayPause = m_trayMenu->addAction(tr("Play"));
    m_trayPlayPause->setIcon(createTrayMenuIcon(TrayGlyph::Play));
    connect(m_trayPlayPause, &QAction::triggered, this, &MainWindow::onPlayPause);
    m_trayStop = m_trayMenu->addAction(tr("Stop"));
    m_trayStop->setIcon(createTrayMenuIcon(TrayGlyph::Stop));
    connect(m_trayStop, &QAction::triggered, this, [this]() {
        if (m_player->isLiveStream() || m_player->hasQueue()) m_player->stop();
    });
    m_trayMenu->addSeparator();
    m_trayFavMenu = m_trayMenu->addMenu(createTrayMenuIcon(TrayGlyph::Star), tr("Favorite Radio"));
    m_trayFavMenu->setObjectName(QStringLiteral("trayFavorites"));
    rebuildTrayFavorites();
    m_trayMenu->addSeparator();
    m_trayShowAct = m_trayMenu->addAction(breezeIcon("window-restore"), tr("Show bMusic"));
    connect(m_trayShowAct, &QAction::triggered, this, &MainWindow::toggleWindowFromTray);
    updateTrayShowAction();
    m_trayMenu->addSeparator();
    QAction* quitAct = m_trayMenu->addAction(createTrayMenuIcon(TrayGlyph::Close), tr("Quit"));
    connect(quitAct, &QAction::triggered, this, [this]() {
        close();
        qApp->quit();
    });
    connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
        if (r == QSystemTrayIcon::Trigger || r == QSystemTrayIcon::DoubleClick) {
            toggleWindowFromTray();
        }
    });

    m_tray->setContextMenu(m_trayMenu);
    qDebug() << "Tray show() called, isVisible:" << m_tray->isVisible();
    m_tray->show();
    qDebug() << "After show(), isVisible:" << m_tray->isVisible();

    // Isi ulang submenu favorit setiap kali daftar stasiun / status favorit berubah.
    connect(m_radioView, &RadioView::stationsChanged, this, &MainWindow::rebuildTrayFavorites);
    connect(m_player, &PlayerController::playingChanged, this, [this](bool playing) {
        m_trayPlayPause->setText(playing ? tr("Pause") : tr("Play"));
        m_trayPlayPause->setIcon(createTrayMenuIcon(playing ? TrayGlyph::Pause : TrayGlyph::Play));
        m_trayStop->setEnabled(m_player->isLiveStream() || m_player->hasQueue());
    });
    m_trayStop->setEnabled(false);
}

// Mode yang sedang dipakai: jendela Winamp tampil, atau mode Winamp terakhir
// tersimpan dan jendela Winamp sudah pernah dibuat.
bool MainWindow::winampModeActive() const {
    if (m_winampFrame && m_winampFrame->isWinampVisible()) return true;
    return m_winampFrame && !isVisible() &&
           QSettings().value(QStringLiteral("winamp/lastMode")).toString() == QStringLiteral("winamp");
}

void MainWindow::updateTrayShowAction() {
    if (!m_trayShowAct) return;
    const bool winampVisible = m_winampFrame && m_winampFrame->isWinampVisible();
    const bool visible = isVisible() || winampVisible;
    const QString name = tr("bMusic");
    m_trayShowAct->setText(visible ? tr("Hide %1").arg(name) : tr("Show %1").arg(name));
    m_trayShowAct->setIcon(createTrayMenuIcon(visible ? TrayGlyph::ChevronUp : TrayGlyph::ChevronDown));
}

void MainWindow::toggleWindowFromTray() {
    // Tray mengikuti mode terakhir: bila mode Winamp dipakai, yang ditampilkan
    // atau disembunyikan adalah jendela Winamp, bukan jendela bMusic.
    if (m_winampFrame && m_winampFrame->isWinampVisible()) {
        m_winampFrame->hideWinamp();
    } else if (isVisible()) {
        hide();
    } else if (winampModeActive()) {
        layoutWinampWindows();
        m_winampFrame->raise();
        m_winampFrame->activateWindow();
    } else {
        showNormal();
        raise();
        activateWindow();
    }
    updateTrayShowAction();
}

void MainWindow::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    // Skin bergantian: jendela bMusic tampil, jendela Winamp disembunyikan
    // (mis. saat dibuka dari tray).
    if (m_winampFrame && m_winampFrame->isWinampVisible()) m_winampFrame->hideWinamp();
    updateTrayShowAction();
    // Mode terakhir dipulihkan sekali saat aplikasi dibuka: bila pengguna
    // terakhir memakai jendela Winamp, buka jendela Winamp lagi.
    if (!m_viewModeRestored) {
        m_viewModeRestored = true;
        if (QSettings().value(QStringLiteral("winamp/lastMode")).toString() ==
            QStringLiteral("winamp")) {
            // Tunda satu putaran event loop: hide() di dalam showEvent
            // dibatalkan oleh penyelesaian show() itu sendiri.
            QTimer::singleShot(0, this, &MainWindow::toggleWinampMode);
        }
    }
}

void MainWindow::hideEvent(QHideEvent* e) {
    QWidget::hideEvent(e);
    hideSongTip();
    updateTrayShowAction();
}

void MainWindow::rebuildTrayFavorites() {
    if (!m_trayFavMenu) return;
    m_trayFavMenu->clear();
    int count = 0;
    for (const RadioStation& s : m_radioView->allStations()) {
        if (!s.favorite) continue;
        // Ikon: logo stasiun bila sudah ter-cache (logoCached membangun ulang submenu), selain itu ikon radio tema.
        const QString logoPath = m_radioView->localLogoPath(s.logoUrl);
        QAction* a = m_trayFavMenu->addAction(logoPath.isEmpty() ? breezeIcon("radio") : QIcon(logoPath), s.name);
        a->setData(s.id);
        ++count;
        connect(a, &QAction::triggered, this, [this, s]() {
            startRadio(s);
            if (m_tray && QSystemTrayIcon::isSystemTrayAvailable())
                m_tray->showMessage(tr("Radio"), tr("Playing: %1").arg(s.name),
                                    QSystemTrayIcon::Information, 4000);
        });
    }
    if (count == 0) {
        QAction* empty = m_trayFavMenu->addAction(tr("(No favorites yet)"));
        empty->setEnabled(false);
    }
}

void MainWindow::clearRadioState() {
    m_radioTimeout.stop();
    m_radioElapsedTimer.stop();
    m_radioElapsedSec = 0;
    ++m_radioResolveGen;  // batalkan resolver playlist yang masih melayang
    m_radioNowUrl.clear();
    m_radioNowName.clear();
    m_radioNowSubtitle.clear();
    m_radioMetadata.clear();
    m_radioReconnectText.clear();
    m_radioNowLogoUrl.clear();
    m_radioQualityText.clear();
    m_radioBitrateText.clear();
    m_radioNowLogo = QImage();
    m_radioConnecting = false;
    m_radioFailed = false;
    m_radioView->setNowPlayingUrl(QString());
    m_radioView->setPlaying(false);
    m_radioView->setBuffering(false);
    if (m_winampFrame) m_winampFrame->setRadioInfo(QString(), QString());
}

void MainWindow::onDurationChanged(qint64 ms) {
    if (m_player->isLiveStream() || ms <= 0) return;
    m_lcd->setDuration(ms);
    const QString path = m_player->currentPath();
    const Track* t = m_library->findByPath(path);
    if (t && qAbs(t->durationMs - ms) > 1500) m_library->setDuration(path, ms);
}

void MainWindow::onPlayerPosition(qint64 ms) {
    if (m_player->isLiveStream()) return;  // stream live tidak dihitung sebagai reproduksi lagu
    // MPRIS perlu posisi terbaru agar applet/dock bisa menampilkan progres.
    if (m_mpris) m_mpris->setPositionUs(ms * 1000);
    // Mundur secara signifikan berarti putaran baru (mis. Repeat One atau seek ulang).
    if (ms < m_lastPosition - 2000) m_playCounted = false;
    m_lastPosition = ms;
    if (m_playCounted || ms <= 0) return;

    const QString path = m_player->currentPath();
    const Track* t = m_library->findByPath(path);
    if (!t || t->durationMs <= 0) return;
    if (ms >= t->durationMs / 2) {
        m_playCounted = true;
        m_library->notePlayed(path);
    }
}

void MainWindow::setShuffle(bool on) {
    {
        const QSignalBlocker b(m_shuffleBtn);
        m_shuffleBtn->setChecked(on);
    }
    m_actShuffle->setIcon(breezeIcon(on ? "media-playlist-shuffle" : "media-playlist-no-shuffle"));
    m_player->setShuffle(on);
    if (m_mpris) m_mpris->setShuffleState(on);
    // Simpan segera agar status tetap benar walau aplikasi ditutup tanpa closeEvent
    // (logout sesi, SIGTERM, atau keluar paksa).
    QSettings().setValue(QStringLiteral("shuffle"), on);
}

void MainWindow::setRepeat(PlayerController::Repeat mode) {
    m_player->setRepeat(mode);
    const int i = static_cast<int>(mode);
    const QString names[3] = {tr("Off"), tr("All"), tr("One")};
    const char* icons[3] = {"media-repeat-none", "media-repeat-all", "media-repeat-single"};
    if (m_repeatMenu) {
        m_repeatMenu->setTitle(tr("Repeat: %1").arg(names[i]));
        m_repeatMenu->setIcon(breezeIcon(icons[i]));
    }
    if (m_winampRepeatMenu) {
        m_winampRepeatMenu->setTitle(tr("Repeat: %1").arg(names[i]));
        m_winampRepeatMenu->setIcon(breezeIcon(icons[i]));
    }
    m_repeatBtn->setGlyph(mode == PlayerController::Repeat::One ? Glyph::RepeatOne : Glyph::Repeat);
    m_repeatBtn->setChecked(mode != PlayerController::Repeat::Off);
    if (m_mpris)
        m_mpris->setLoopStatusState(mode == PlayerController::Repeat::One    ? QStringLiteral("Track")
                                    : mode == PlayerController::Repeat::All  ? QStringLiteral("Playlist")
                                                                            : QStringLiteral("None"));
    QSettings().setValue(QStringLiteral("repeat"), static_cast<int>(mode));
}

void MainWindow::cycleRepeat() {
    const int next = (static_cast<int>(m_player->repeat()) + 1) % 3;
    setRepeat(static_cast<PlayerController::Repeat>(next));
}

void MainWindow::updateVolumeIcon(int value) {
    if (!m_volButton) return;
    const int v = qBound(0, value, 100);
    Glyph glyph = Glyph::SpeakerHigh;
    if (v == 0) glyph = Glyph::SpeakerMuted;
    else if (v <= 33) glyph = Glyph::SpeakerLow;
    else if (v <= 66) glyph = Glyph::SpeakerMedium;
    m_volButton->setGlyph(glyph);
    m_volButton->setToolTip(tr("Volume: %1%").arg(v));
}

// ====================================================================== sidebar & playlist

void MainWindow::applySource(const Source& source) {
    Source target = source;
    if (target.type == SourceType::UserPlaylist && !m_playlistManager->findById(target.playlistId)) {
        target = Source{};
    }
    m_currentSource = target;

    const QModelIndex idx = m_sidebarModel->indexForSource(target);
    if (idx.isValid()) {
        const QSignalBlocker blocker(m_sidebarView);
        m_sidebarView->setCurrentIndex(idx);
    }
    m_trackModel->setSource(target);
    updateContentPage();
    updateStatusBar();
    updateTransportState();
}

void MainWindow::onSourceChanged(const Source& source) {
    if (source == m_currentSource) {
        updateContentPage();  // klik "Albums" lagi dari halaman detail kembali ke grid
        updateStatusBar();
        return;
    }
    m_currentSource = source;
    QSettings s;
    s.setValue(QStringLiteral("sourceType"), int(source.type));
    s.setValue(QStringLiteral("sourcePlaylistId"), source.playlistId);
    updateContentPage();
    updateStatusBar();
    updateTransportState();
}

void MainWindow::onPlaylistsChanged() {
    if (m_currentSource.type == SourceType::UserPlaylist &&
        !m_playlistManager->findById(m_currentSource.playlistId)) {
        applySource(Source{});
        return;
    }
    m_trackModel->setSource(m_currentSource);
    updateStatusBar();
}

void MainWindow::createPlaylist() {
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("New Playlist"), tr("Playlist name:"),
                                               QLineEdit::Normal, QString(), &ok);
    if (!ok) return;
    const int index = m_playlistManager->addPlaylist(name.trimmed());
    applySource(Source{SourceType::UserPlaylist, m_playlistManager->idAt(index)});
    updateStatusBar();
}

void MainWindow::onSidebarContextMenu(const QPoint& pos) {
    const QModelIndex idx = m_sidebarView->indexAt(pos);
    if (!idx.isValid() || idx.data(SidebarModel::NodeTypeRole).toInt() != SidebarNode::UserPlaylist) return;
    m_sidebarView->setCurrentIndex(idx);
    const int pi = idx.data(SidebarModel::PlaylistIndexRole).toInt();
    const QString name = idx.data(Qt::DisplayRole).toString();

    QMenu menu(this);
    QAction* rename = menu.addAction(tr("Rename"));
    rename->setIcon(breezeIcon("edit-rename"));
    QAction* duplicate = menu.addAction(tr("Duplicate"));
    duplicate->setIcon(breezeIcon("edit-copy"));
    menu.addSeparator();
    QAction* remove = menu.addAction(tr("Delete"));
    remove->setIcon(breezeIcon("edit-delete"));

    connect(rename, &QAction::triggered, this, [this, idx]() { m_sidebarView->editPlaylistName(idx); });
    connect(duplicate, &QAction::triggered, this, [this, pi]() {
        const int newIndex = m_playlistManager->duplicatePlaylist(pi);
        if (newIndex >= 0) {
            applySource(Source{SourceType::UserPlaylist, m_playlistManager->idAt(newIndex)});
        }
    });
    connect(remove, &QAction::triggered, this, [this, pi, name]() {
        const int answer = QMessageBox::question(
            this, tr("Delete Playlist"), tr("Delete playlist \"%1\"?").arg(name),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer == QMessageBox::Yes) m_playlistManager->removePlaylist(pi);
    });
    menu.exec(m_sidebarView->viewport()->mapToGlobal(pos));
}

// ====================================================================== status

void MainWindow::updateStatusBar() {
    if (m_currentSource.type == SourceType::Artists) {
        const int artists = m_artistsView ? m_artistsView->visibleArtistCount() : 0;
        const int songs = m_artistsView ? m_artistsView->visibleSongCount() : 0;
        const qint64 ms = m_artistsView ? m_artistsView->visibleDurationMs() : 0;
        if (m_pendingScans > 0) m_status->setText(tr("Scanning… %1 files read").arg(m_scannedCount));
        else m_status->setText(artists > 0 ? Theme::formatArtistTotals(artists, songs, ms) : QString());
        if (m_artistsView) m_artistsView->ensureDefaultSelection();
        return;
    }
    if (m_currentSource.type == SourceType::Genres) {
        const int genres = m_genresView ? m_genresView->visibleGenreCount() : 0;
        const int songs = m_genresView ? m_genresView->visibleSongCount() : 0;
        const qint64 ms = m_genresView ? m_genresView->visibleDurationMs() : 0;
        if (m_pendingScans > 0) m_status->setText(tr("Scanning… %1 files read").arg(m_scannedCount));
        else m_status->setText(genres > 0 ? Theme::formatGenreTotals(genres, songs, ms) : QString());
        if (m_genresView) m_genresView->ensureDefaultSelection();
        return;
    }
    if (m_currentSource.type == SourceType::Radio) {
        const int n = m_radioView ? m_radioView->visibleStationCount() : 0;
        m_status->setText(tr("%1 %2").arg(n).arg(n == 1 ? tr("station") : tr("stations")));
        return;
    }
    if (m_currentSource.type == SourceType::Albums) {
        const int albums = m_albumModel->albumCount();
        if (m_pendingScans > 0) {
            m_status->setText(tr("Scanning… %1 files read").arg(m_scannedCount));
        } else {
            m_status->setText(albums > 0 ? Theme::formatAlbumTotals(albums, m_albumModel->totalSongs(),
                                                                    m_albumModel->totalDurationMs())
                                         : QString());
        }
        m_albumGrid->setEmptyText(m_library->isEmpty()
                                      ? tr("Library is empty.\n\nDrag MP3 files or folders here,\n"
                                           "or choose File > Add Files to Library…")
                                      : tr("No albums match the search."));
        return;
    }

    int count = 0;
    qint64 ms = 0;
    qint64 bytes = 0;
    for (int r = 0; r < m_trackModel->rowCount(); ++r) {
        if (!m_trackModel->isTrackRow(r)) continue;  // header grup tidak dihitung
        const int ti = m_trackModel->trackIndexAt(r);
        if (ti < 0 || ti >= m_library->size()) continue;
        const Track& t = m_library->at(ti);
        ++count;
        ms += t.durationMs;
        bytes += t.sizeBytes;
    }

    if (m_pendingScans > 0) {
        m_status->setText(tr("Scanning… %1 files read").arg(m_scannedCount));
    } else {
        m_status->setText(count > 0 ? Theme::formatTotals(count, ms, bytes) : QString());
    }

    if (m_library->isEmpty()) {
        m_table->setEmptyText(m_pendingScans > 0 ? QString()
                                                 : tr("Library is empty.\n\nDrag MP3 files or folders here,\n"
                                                      "or choose File > Add Files to Library…"));
    } else if (m_trackModel->trackRowCount() == 0) {
        switch (m_currentSource.type) {
        case SourceType::RecentlyPlayed:
            m_table->setEmptyText(tr("No recently played songs yet.\n\nPlay a song past halfway to add it here."));
            break;
        case SourceType::TopPlayed:
            m_table->setEmptyText(tr("No plays recorded yet.\n\nPlay a song past halfway to build this list."));
            break;
        case SourceType::UserPlaylist:
            m_table->setEmptyText(tr("This playlist is empty.\n\nDrag songs here from the list."));
            break;
        default:
            m_table->setEmptyText(tr("No songs match the search."));
            break;
        }
    } else {
        m_table->setEmptyText(QString());
    }
}

void MainWindow::updateTransportState() {
    bool hasContent = m_trackModel->trackRowCount() > 0;
    if (m_currentSource.type == SourceType::Albums) hasContent = m_albumModel->albumCount() > 0;
    else if (m_currentSource.type == SourceType::Artists) hasContent = m_artistsView && m_artistsView->visibleSongCount() > 0;
    else if (m_currentSource.type == SourceType::Genres) hasContent = m_genresView && m_genresView->visibleSongCount() > 0;
    else if (m_currentSource.type == SourceType::Radio) hasContent = m_radioView && m_radioView->visibleStationCount() > 0;
    const bool any = hasContent || m_player->hasQueue() || m_player->isLiveStream();
    for (QWidget* w : {static_cast<QWidget*>(m_play), static_cast<QWidget*>(m_prev), static_cast<QWidget*>(m_next)}) {
        w->setEnabled(any);
    }
    m_actPlayPause->setEnabled(any);
    m_actNext->setEnabled(any);
    m_actPrev->setEnabled(any);
    m_actReveal->setEnabled(m_player->hasQueue());
}

// ====================================================================== aksi

void MainWindow::onTableContextMenu(const QPoint& pos) {
    const QModelIndex idx = m_table->indexAt(pos);
    const bool hasValidTrack = idx.isValid() && !m_trackModel->isGroupHeader(idx);
    if (hasValidTrack) {
        m_table->selectRow(idx.row());
    }
    const QString id = hasValidTrack ? m_trackModel->idAtRow(idx.row()) : QString();
    const QString path = hasValidTrack ? m_trackModel->pathAtRow(idx.row()) : QString();

    QMenu menu(this);
    if (hasValidTrack) {
        QAction* play = menu.addAction(tr("Play"));
        play->setIcon(breezeIcon("media-playback-start"));
        connect(play, &QAction::triggered, this, [this, row = idx.row()]() { playVisibleRow(row); });
        menu.addAction(m_actSongInfo);
    QAction* reveal = menu.addAction(tr("Show in Folder"));
    reveal->setIcon(breezeIcon("document-open"));
    connect(reveal, &QAction::triggered, this, [this, path]() { revealInFileManager(path); });
        menu.addSeparator();

        QMenu* addTo = menu.addMenu(tr("Add to Playlist"));
        addTo->setIcon(breezeIcon("list-add"));
        QAction* newPl = addTo->addAction(breezeIcon("list-add"), tr("New Playlist…"));
        connect(newPl, &QAction::triggered, this, [this, id]() {
            const int pi = m_playlistManager->addPlaylist(QString());
            m_playlistManager->addTrack(pi, id);
        });
        if (m_playlistManager->count() > 0) addTo->addSeparator();
        for (int i = 0; i < m_playlistManager->count(); ++i) {
            QAction* a = addTo->addAction(breezeIcon("media-playlist-append"),
                                           m_playlistManager->nameAt(i));
            connect(a, &QAction::triggered, this, [this, i, id]() { m_playlistManager->addTrack(i, id); });
        }

        if (m_currentSource.type == SourceType::UserPlaylist) {
            QAction* removeFrom = menu.addAction(tr("Remove from Playlist"));
            removeFrom->setIcon(breezeIcon("list-remove"));
            connect(removeFrom, &QAction::triggered, this, [this, id]() {
                const int pi = m_playlistManager->indexOfId(m_currentSource.playlistId);
                if (pi >= 0) m_playlistManager->removeTrack(pi, id);
            });
        }
        menu.addSeparator();
        menu.addAction(m_actRemove);
        menu.addSeparator();
    }

    // Add File/Folder actions (always available)
    QAction* addFiles = menu.addAction(tr("Add Files to Library…"));
    addFiles->setIcon(breezeIcon("list-add"));
    addFiles->setShortcut(QKeySequence::Open);
    connect(addFiles, &QAction::triggered, this, &MainWindow::addFilesDialog);

    QAction* addFolder = menu.addAction(tr("Add Folder to Library…"));
    addFolder->setIcon(breezeIcon("folder-add"));
    addFolder->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O));
    connect(addFolder, &QAction::triggered, this, &MainWindow::addFolderDialog);

    menu.exec(m_table->viewport()->mapToGlobal(pos));
}

// Buka file manager native dan pilih/sorot berkas yang diberikan.
void MainWindow::revealInFileManager(const QString& path) {
    const QFileInfo fi(path);
    if (!fi.exists()) {
        m_status->setText(tr("File not found: %1").arg(fi.fileName()));
        QTimer::singleShot(4000, this, [this]() { updateStatusBar(); });
        return;
    }

    const QString absPath = QDir::cleanPath(fi.absoluteFilePath());
    bool ok = false;

#if defined(Q_OS_WIN)
    // Windows: explorer /select,"path"
    QStringList args;
    args << QStringLiteral("/select,") << QDir::toNativeSeparators(absPath);
    ok = QProcess::startDetached(QStringLiteral("explorer.exe"), args);
#elif defined(Q_OS_MACOS)
    // macOS: open -R "path"
    QStringList args;
    args << QStringLiteral("-R") << absPath;
    ok = QProcess::startDetached(QStringLiteral("open"), args);
#else
    // Linux: coba beberapa file manager umum
    // 1. Nautilus (GNOME): nautilus --select "path"
    // 2. Dolphin (KDE): dolphin --select "path"
    // 3. Thunar (Xfce): thunar "path" (tidak support --select, buka folder saja)
    // 4. Fallback: xdg-open folder
    QStringList fmSelectArgs;
    fmSelectArgs << QStringLiteral("--select") << absPath;
    if (QProcess::startDetached(QStringLiteral("nautilus"), fmSelectArgs)) {
        ok = true;
    } else if (QProcess::startDetached(QStringLiteral("dolphin"), fmSelectArgs)) {
        ok = true;
    } else if (QProcess::startDetached(QStringLiteral("thunar"), QStringList{absPath})) {
        ok = true;
    } else {
        // Fallback: buka folder dengan xdg-open
        ok = QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absolutePath()));
    }
#endif

    if (!ok) {
        // Fallback terakhir: buka folder
        QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absolutePath()));
    }
}

void MainWindow::removeSelected() {
    const QModelIndexList sel = m_table->selectionModel()->selectedRows();
    if (sel.isEmpty()) return;
    QStringList paths;
    for (const QModelIndex& idx : sel) {
        if (m_trackModel->isTrackRow(idx.row())) paths.append(m_trackModel->pathAtRow(idx.row()));
    }
    m_library->removeTracks(paths);
}

QString MainWindow::selectedTrackPath() const {
    const QModelIndexList sel = m_table->selectionModel()->selectedRows();
    for (const QModelIndex& idx : sel) {
        if (m_trackModel->isTrackRow(idx.row())) return m_trackModel->pathAtRow(idx.row());
    }
    const QString current = m_player->currentPath();
    return m_library->findByPath(current) ? current : QString();
}

void MainWindow::updateTrackActions() {
    bool hasTrack = false;
    const QModelIndexList sel = m_table->selectionModel()->selectedRows();
    for (const QModelIndex& idx : sel) {
        if (m_trackModel->isTrackRow(idx.row())) {
            hasTrack = true;
            break;
        }
    }
    m_actRemove->setEnabled(hasTrack);
    m_actSongInfo->setEnabled(!selectedTrackPath().isEmpty());
}

QImage MainWindow::coverFor(const QString& path) const {
    return CoverArt::load(path);
}

void MainWindow::fetchCoverAsync(const QString& path, const Track& t) {
    if (path.isEmpty() || m_noCover.contains(path)) return;
    if (!m_net) return;

    QString term;
    if (!t.artist.isEmpty() && !t.title.isEmpty()) term = t.artist + QLatin1Char(' ') + t.title;
    else if (!t.title.isEmpty()) term = t.title;
    else if (!t.artist.isEmpty()) term = t.artist;
    else term = QFileInfo(path).completeBaseName();
    term = term.trimmed();
    if (term.isEmpty()) { m_noCover.insert(path); return; }

    QUrl url(QStringLiteral("https://itunes.apple.com/search"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("term"), term);
    query.addQueryItem(QStringLiteral("entity"), QStringLiteral("song"));
    query.addQueryItem(QStringLiteral("limit"), QStringLiteral("5"));
    url.setQuery(query);

    QNetworkReply* reply = m_net->get(QNetworkRequest(url));
    connect(reply, &QNetworkReply::finished, this, [this, path, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) { m_noCover.insert(path); return; }
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        if (!doc.isObject()) { m_noCover.insert(path); return; }
        QString artUrl;
        for (const QJsonValue& v : doc.object().value(QStringLiteral("results")).toArray()) {
            const QString u = v.toObject().value(QStringLiteral("artworkUrl100")).toString();
            if (!u.isEmpty()) { artUrl = u; break; }
        }
        if (artUrl.isEmpty()) { m_noCover.insert(path); return; }
        artUrl.replace(QStringLiteral("100x100bb"), QStringLiteral("600x600bb"));

        QNetworkReply* imgReply = m_net->get(QNetworkRequest(QUrl(artUrl)));
        connect(imgReply, &QNetworkReply::finished, this, [this, path, imgReply]() {
            imgReply->deleteLater();
            if (imgReply->error() != QNetworkReply::NoError) return;
            const QImage img = QImage::fromData(imgReply->readAll());
            if (img.isNull()) { m_noCover.insert(path); return; }
            LibraryStore::saveCover(path, img);
            CoverArt::refresh(path);

            // Kartu grid memakai lagu pertama album sebagai coverPath: simpan sampul
            // yang baru diunduh untuk seluruh lagu dalam album yang sama supaya
            // kartu, LCD, dan halaman detail menampilkan gambar yang konsisten.
            const int ti = m_library->indexOfPath(path);
            for (int a = 0; a < m_albumModel->albumCount(); ++a) {
                const AlbumEntry& album = m_albumModel->albumAt(a);
                if (ti < 0 || !album.trackIndices.contains(ti)) continue;
                for (int sibling : album.trackIndices) {
                    if (sibling < 0 || sibling >= m_library->size()) continue;
                    const QString siblingPath = m_library->at(sibling).path;
                    if (siblingPath == path) continue;
                    LibraryStore::saveCover(siblingPath, img);
                    CoverArt::refresh(siblingPath);
                }
            }
            m_albumModel->refreshCovers();
            if (m_artistsView) m_artistsView->refreshCovers();
            if (m_albumModel->rowOfKey(m_openAlbum.key) >= 0) m_albumDetail->refreshCover();
            if (m_player->currentPath() != path) return;
            const Track* found = m_library->findByPath(path);
            if (!found) return;
            m_lastCover = img;
            m_lastCoverPath = path;
            m_lcd->showTrack(*found, m_lastCover);
            if (m_sidebarContainer) m_sidebarContainer->setCoverArt(m_lastCover);
            // Sampul daring baru tersedia sekarang: kirim ulang artUrl ke MPRIS.
            updateMpris();
        });
    });
}

void MainWindow::showSongTooltip(QHelpEvent* e, const QModelIndex& idx) {
    if (!idx.isValid() || m_trackModel->isGroupHeader(idx)) {
        hideSongTip();
        return;
    }
    const int ti = m_trackModel->trackIndexAt(idx.row());
    if (ti < 0) {
        hideSongTip();
        return;
    }
    const Track t = m_library->at(ti);
    if (!m_songTip) m_songTip = new SongTipPopup(this);
    m_songTip->setContent(Theme::coverTooltipHtml(t, coverFor(t.path)));
    m_songTip->showNear(mapFromGlobal(e->globalPos()));
    m_songTipRow = idx.row();
}

void MainWindow::hideSongTip() {
    if (m_songTip) m_songTip->hide();
    m_songTipRow = -1;
}

void MainWindow::editSongInfo(const QString& path) {
    if (!SongInfoDialog::edit(this, m_library, path)) return;
    if (m_player->currentPath() == path) {
        m_lastCoverPath.clear();
        onCurrentChanged(path);
    }
    scheduleSave();
    updateTrackActions();
}

void MainWindow::focusSearch() {
    m_search->setFocus();
    m_search->selectAll();
}

void MainWindow::revealCurrent() {
    const QString path = m_player->currentPath();
    int ti = m_library->indexOfPath(path);
    if (ti < 0) return;
    int row = rowOfTrackIndex(ti);
    if (row < 0 && (!m_search->text().isEmpty() || m_currentSource.type != SourceType::Music)) {
        m_search->clear();
        m_trackModel->setSearchText(QString());
        applySource(Source{});
        row = rowOfTrackIndex(ti);
    }
    if (row < 0) return;
    const QModelIndex idx = m_trackModel->index(row, TrackTableModel::ColTitle);
    m_table->selectRow(row);
    m_table->scrollTo(idx, QAbstractItemView::PositionAtCenter);
}

QString MainWindow::startDirectory() const {
    return QSettings().value(QStringLiteral("lastDir"), QStandardPaths::writableLocation(QStandardPaths::MusicLocation)).toString();
}

void MainWindow::addFilesDialog() {
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Add Files to Library"), startDirectory(),
                                                             AudioFormats::fileDialogFilter());
    if (files.isEmpty()) return;
    QSettings().setValue(QStringLiteral("lastDir"), QFileInfo(files.first()).absolutePath());
    addPaths(files);
}

void MainWindow::addFolderDialog() {
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Add Folder to Library"), startDirectory());
    if (dir.isEmpty()) return;
    QSettings().setValue(QStringLiteral("lastDir"), dir);
    addPaths({dir});
}

void MainWindow::about() {
    QMessageBox::about(this, tr("About bMusic"),
                       tr("<h3>bMusic %1</h3>"
                          "<p>A lightweight, fast audio player built with Qt.</p>"
                          "<p>&copy; PT Merdekasoft Teknologi Indonesia</p>")
                           .arg(QCoreApplication::applicationVersion()));
}

void MainWindow::toggleSidebar() {
    const bool visible = m_sidebarContainer->isVisible();
    if (visible) {
        m_lastSidebarWidth = qBound(140, m_splitter->sizes().value(0, 180), 320);
        m_sidebarContainer->setVisible(false);
        m_splitter->setSizes(QList<int>{0, m_splitter->width()});
    } else {
        m_sidebarContainer->setVisible(true);
        const int sidebarWidth = qBound(140, m_lastSidebarWidth, 320);
        m_splitter->setSizes(QList<int>{sidebarWidth,
                                        qMax(0, m_splitter->width() - sidebarWidth)});
    }
    if (m_actShowSidebar) m_actShowSidebar->setChecked(!visible);
}

// ---- Skin bergantian: jendela bMusic (iTunes) <-> jendela Winamp ----
// Kedua tampilan memakai PlayerController yang sama, jadi lagu dan antrean
// tetap berjalan saat tampilan berganti. Mode Winamp adalah satu jendela
// host berisi pemutar+playlist+equalizer (pola DockHost libaudqt Audacious);
// WinampFrame pemilik dan pengatur gesernya.
void MainWindow::layoutWinampWindows() {
    if (!m_winampFrame) return;
    // Posisi diatur WinampFrame sendiri (showWinamp memakai jangkar ini
    // hanya bila belum ada posisi tersimpan).
    const QPoint anchor(geometry().right() - 24, geometry().bottom() - 40);
    m_winampFrame->showWinamp(anchor);
}

// Daftar lagu untuk Playlist Editor Winamp: antrean putar kalau ada, kalau
// belum ada pakai daftar lagu yang sedang tampil di jendela bMusic.
QStringList MainWindow::winampDisplayList() const {
    if (m_player && m_player->hasQueue()) return m_player->order();
    if (m_library && m_trackModel && m_table && m_contentStack &&
        m_contentStack->currentWidget() == m_table) {
        QStringList list;
        const auto indices = m_trackModel->visibleTrackIndices();
        list.reserve(int(indices.size()));
        for (int ti : indices) {
            if (ti >= 0 && ti < m_library->size()) list.append(m_library->at(ti).path);
        }
        return list;
    }
    return m_library ? m_library->paths() : QStringList();
}

void MainWindow::showInitialView() {
    // Mode terakhir dipakai lagi saat aplikasi dibuka. Bila terakhir mode
    // Winamp, jendela bMusic tidak pernah ditampilkan sama sekali sehingga
    // tidak ada kedipan mode iTunes sebelum jendela Winamp muncul.
    m_viewModeRestored = true;
    if (QSettings().value(QStringLiteral("winamp/lastMode")).toString() ==
        QStringLiteral("winamp")) {
        toggleWinampMode();
        return;
    }
    show();
}

void MainWindow::toggleWinampMode() {
    // Menu global Plasma bisa mengirim pintasan yang sama dua kali; abaikan
    // pemicu kedua dalam waktu sangat singkat supaya mode tidak langsung balik.
    if (m_winampToggle.isValid() && m_winampToggle.elapsed() < 350) return;
    m_winampToggle.restart();
    if (!m_winampFrame) {
        m_winampFrame = new WinampFrame(m_player, m_library);
        buildWinampMenus();
        m_winampFrame->setQueueProvider([this] { return winampDisplayList(); });
        m_winampFrame->setRadioProvider([this] { return m_radioView ? m_radioView->allStations() : QVector<RadioStation>(); });
        m_winampFrame->setRadioPlayHandler([this](const RadioStation& s) { startRadio(s); });
        m_winampFrame->setRadioBrowseHandler([this] { if (m_radioView) m_radioView->openBrowserDialog(); });
        // Info radio terakhir langsung tampil bila radio sudah berjalan sebelum Winamp dibuka.
        if (m_player->isLiveStream()) updateRadioLcd();
        connect(m_winampFrame, &WinampFrame::switchToMain, this, &MainWindow::showMainFromWinamp);
    }
    if (m_winampFrame->isWinampVisible()) {
        showMainFromWinamp();
        return;
    }
    layoutWinampWindows();  // tampilkan ketiga jendela Winamp pada posisi terakhir
    hide();  // satu skin tampil pada satu waktu
    // Mode Winamp dipakai terakhir: buka mode ini lagi saat aplikasi dibuka.
    QSettings().setValue(QStringLiteral("winamp/lastMode"), QStringLiteral("winamp"));
    updateTrayShowAction();
}

void MainWindow::showMainFromWinamp() {
    // WinampFrame menyimpan posisi host sebelum menyembunyikannya.
    if (m_winampFrame) m_winampFrame->hideWinamp();
    // Jendela bMusic dipakai terakhir.
    QSettings().setValue(QStringLiteral("winamp/lastMode"), QStringLiteral("bmusic"));
    show();
    raise();
    activateWindow();
    updateTrayShowAction();
}

// ---- Skin Winamp klasik (.wsz/.zip atau folder) ----
// Warna diambil dari pledit.txt/viscolor.txt/main.bmp/pled.bmp/background;
// tampilannya sama seperti pemuat skin pada Audacious (libaudqt skin) tanpa
// cara menggambar sprite Winamp asli. Tersimpan di QSettings winampSkin/path.
void MainWindow::selectWinampSkin() {
    const QString start = Theme::skinPath().isEmpty() ? startDirectory() : Theme::skinPath();
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Select Skin (.wsz)"), start,
        tr("Skin (*.wsz *.zip)"));
    if (path.isEmpty()) return;
    QString err;
    if (!Theme::applySkin(path, &err)) {
        QMessageBox::warning(this, tr("Skin"), err);
        return;
    }
    refreshThemeFromSkin();
}

void MainWindow::applyItunesSkinAction() {
    // Skin 1: iTunes (bawaan).
    Theme::applyItunesSkin();
    refreshThemeFromSkin();
}

void MainWindow::applyBuiltinWinampSkinAction() {
    // Skin 2 (bawaan): Winamp Classic.
    Theme::applyBuiltinWinampSkin();
    refreshThemeFromSkin();
}

void MainWindow::clearWinampSkin() {
    Theme::applyItunesSkin();
    refreshThemeFromSkin();
}

void MainWindow::refreshSkinChecks() {
    if (m_actItunesSkin) m_actItunesSkin->setChecked(Theme::isItunesSkin());
    if (m_actWinampBuiltinSkin) {
        m_actWinampBuiltinSkin->setChecked(Theme::skinKind() == QStringLiteral("winamp-builtin"));
    }
}

void MainWindow::refreshThemeFromSkin() {
    qApp->setPalette(Theme::palette());
    qApp->setStyleSheet(Theme::styleSheet());
    if (m_winampSkinMenu) {
        for (QAction* a : m_winampSkinMenu->actions()) {
            if (a->data().toString() == QStringLiteral("skinInfo")) {
                a->setText(tr("Active: %1").arg(Theme::skinName()));
            }
        }
    }
    // Warna tombol statusbar dibuat sekali di buildUi(); perbarui agar ikut aksen skin.
    const QColor accent = Theme::accentColor();
    if (m_shuffleBtn) m_shuffleBtn->setColors(QColor(0x9C, 0xA3, 0xAF), accent, accent.darker(120));
    if (m_repeatBtn) m_repeatBtn->setColors(QColor(0x9C, 0xA3, 0xAF), accent, accent.darker(120));
    if (m_addPlaylist) m_addPlaylist->setColors(QColor(0x9C, 0xA3, 0xAF), accent, accent.darker(120));
    if (m_sidebarContainer) m_sidebarContainer->applyStyle();
    refreshSkinChecks();
    update();
}

// ====================================================================== drag & drop

void MainWindow::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls()) e->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent* e) {
    QStringList paths;
    for (const QUrl& u : e->mimeData()->urls()) {
        if (u.isLocalFile()) paths.append(u.toLocalFile());
    }
    if (paths.isEmpty()) return;
    addPaths(paths);
    e->acceptProposedAction();
}

// ====================================================================== pengaturan & penutupan

void MainWindow::changeEvent(QEvent* e) {
    if (e->type() == QEvent::ActivationChange && !isActiveWindow()) hideSongTip();
    if (e->type() == QEvent::WindowStateChange) {
        const bool maximized = isMaximized();
        m_actMaximize->setText(maximized ? tr("Restore") : tr("Maximize"));
        m_actMaximize->setIcon(breezeIcon(maximized ? "window-restore" : "window-maximize"));
        updateMaximizedChrome();
    }
    QWidget::changeEvent(e);
    if (e->type() == QEvent::WindowStateChange)
        QTimer::singleShot(0, this, &MainWindow::applyColumnWidths);
}

// Pola bnote (mainwindow.cpp paintEvent): jendela transparan menggambar sendiri
// sudut membulatnya langsung. Tepi 1px antardua path memberi border yang rata
// di sisi lurus maupun busur (pen stroke pada busur jadi setengah transparan).
// Di dalamnya gradien toolbar/statusbar mengacu pada posisi panel anak,
// seperti yang sebelumnya digambar AppFrame. Saat maximized/fullscreen,
// persegi penuh tanpa sudut membulat (bnote fillRect polos).
void MainWindow::paintEvent(QPaintEvent*) {
    // Pola pdf: sudut dan latar digambar stylesheet #root (holder/root di
    // buildUi), bukan paintEvent jendela. Jendela tidak menggambar apa pun;
    // gradien toolbar/statusbar kini dari stylesheet QFrame#toolbar dan
    // QFrame#statusbar (Theme.cpp), mengikuti radius sudut #root.
    // Saat maximized/fullscreen holder margin 0 dan #root radius 0
    // (updateMaximizedChrome), sehingga isi persegi penuh.
}

// Pola pdf: saat maximized/fullscreen margin holder EDGE -> 0 sehingga isi
// mengisi penuh; paintEvent menggambar persegi polos tanpa sudut membulat.
void MainWindow::updateMaximizedChrome() {
    const bool maximized = isMaximized() || isFullScreen();
    // Saat maximize tombol jendela di toolbar disembunyikan; kontrolnya
    // diambil alih widget tombol jendela di panel atas. Fullscreen tidak
    // ikut disembunyikan agar jendela tetap bisa ditutup/dikecilkan.
    if (m_winControls)
        m_winControls->setVisible(!isMaximized());
    const int m = maximized ? 0 : kWindowEdge;
    if (m_holderLayout) m_holderLayout->setContentsMargins(m, m, m, m);
    if (m_rootWidget) {
        m_rootWidget->setStyleSheet(maximized
            ? QStringLiteral("#root { background: %1; border: none; border-radius: 0px; }").arg(Theme::surfaceColor().name())
            : QStringLiteral("#root { background: %1; border: 1px solid %2; border-radius: %3px; }")
                  .arg(Theme::surfaceColor().name(), Theme::borderColor().name())
                  .arg(int(kWindowRadius)));
    }
    update();
}

void MainWindow::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    applyColumnWidths();
}

// Tanpa bingkai native: tepi dipakai untuk resize, area kosong toolbar untuk menggeser jendela.
bool MainWindow::eventFilter(QObject* obj, QEvent* e) {
    if (m_table && obj == m_table->viewport()) {
        switch (e->type()) {
        case QEvent::ToolTip: {
            auto* he = static_cast<QHelpEvent*>(e);
            const QModelIndex idx = m_table->indexAt(he->pos());
            showSongTooltip(he, idx);
            break;
        }
        case QEvent::Leave:
            hideSongTip();
            break;
        default:
            break;
        }
    }

    if (e->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(e);
        if (me->button() == Qt::LeftButton) {
            const QPoint gp = me->globalPosition().toPoint();
            const QPoint lp = mapFromGlobal(gp);
            const int m = kResizeMargin;
            int edges = 0;
            if (lp.x() < m) edges |= Qt::LeftEdge;
            if (lp.x() >= width() - m) edges |= Qt::RightEdge;
            if (lp.y() < m) edges |= Qt::TopEdge;
            if (lp.y() >= height() - m) edges |= Qt::BottomEdge;
            if (edges != 0 && !isMaximized() && !isFullScreen()) {
                // Pola bnote/pdf: serahkan resize ke compositor lewat
                // startSystemResize. Di Wayland native setGeometry manual
                // ditolak compositor, jadi resize harus lewat jalur ini.
                if (QWindow* wh = windowHandle())
                    wh->startSystemResize(Qt::Edges(edges));
                return true;
            }
            // Geser jendela lewat area kosong toolbar (bukan tombol/menu/LCD/search).
            // Pola pdf TitleBar: startSystemMove agar KWin yang menggerakkan.
            if (m_toolbar && obj == m_toolbar) {
                if (QWindow* wh = windowHandle())
                    wh->startSystemMove();
                return true;
            }
        }
    }
    if (e->type() == QEvent::MouseMove) {
        auto* me = static_cast<QMouseEvent*>(e);
        const QPoint gp = me->globalPosition().toPoint();
        if (false && m_resizeEdges != 0) {  // nonaktif: resize kini via startSystemResize (pola bnote/pdf)
            QRect g = m_resizeGeometry;
            const int dx = gp.x() - m_resizeStart.x();
            const int dy = gp.y() - m_resizeStart.y();
            if (m_resizeEdges & Qt::LeftEdge) g.setLeft(g.left() + dx);
            if (m_resizeEdges & Qt::RightEdge) g.setRight(g.right() + dx);
            if (m_resizeEdges & Qt::TopEdge) g.setTop(g.top() + dy);
            if (m_resizeEdges & Qt::BottomEdge) g.setBottom(g.bottom() + dy);
            if (g.width() >= minimumWidth() && g.height() >= minimumHeight())
                setGeometry(g);
            return true;
        }
        if (false && m_moving) {  // nonaktif: geser kini via startSystemMove (pola bnote/pdf)
            move(m_moveWindowStart + (gp - m_moveStart));
            return true;
        }
        if (obj == this && !isMaximized() && !isFullScreen()) {
            const QPoint lp = mapFromGlobal(gp);
            const bool l = lp.x() < kResizeMargin;
            const bool r = lp.x() >= width() - kResizeMargin;
            const bool t = lp.y() < kResizeMargin;
            const bool b = lp.y() >= height() - kResizeMargin;
            if ((l || r) && (t || b))
                setCursor((l == t) ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor);
            else if (l || r)
                setCursor(Qt::SizeHorCursor);
            else if (t || b)
                setCursor(Qt::SizeVerCursor);
            else
                unsetCursor();
        }
    }
    if (e->type() == QEvent::MouseButtonRelease) {
        auto* me = static_cast<QMouseEvent*>(e);
        if (me->button() == Qt::LeftButton && (m_moving || m_resizeEdges != 0)) {
            m_moving = false;
            m_resizeEdges = 0;
            unsetCursor();
            return true;
        }
    }
    return QWidget::eventFilter(obj, e);
}

void MainWindow::closeEvent(QCloseEvent* e) {
    saveSettings();
    QWidget::closeEvent(e);
}

void MainWindow::restoreSettings() {
    QSettings s;
    const QByteArray geom = s.value(QStringLiteral("geometry")).toByteArray();
    if (!geom.isEmpty()) restoreGeometry(geom);
    const int vol = s.value(QStringLiteral("volume"), 80).toInt();
    if (m_volume) m_volume->setValue(qBound(0, vol, 100));
    if (m_player) m_player->setVolume(qBound(0, vol, 100));
    const int sidebarW = s.value(QStringLiteral("sidebarWidth"), 180).toInt();
    if (m_splitter) {
        const int w = qBound(140, sidebarW, 320);
        m_lastSidebarWidth = w;
        m_splitter->setSizes(QList<int>{w, qMax(0, m_splitter->width() - w)});
    }
    const bool showSidebar = s.value(QStringLiteral("showSidebar"), true).toBool();
    if (m_actShowSidebar) {
        QSignalBlocker blocker(m_actShowSidebar);
        m_actShowSidebar->setChecked(showSidebar);
    }
    if (!showSidebar && m_sidebarContainer) m_sidebarContainer->setVisible(false);
    if (m_player) {
        if (s.value(QStringLiteral("shuffle"), false).toBool()) m_player->setShuffle(true);
        const int rep = s.value(QStringLiteral("repeat"), 0).toInt();
        m_player->setRepeat(static_cast<PlayerController::Repeat>(qBound(0, rep, 2)));
    }
    refreshSkinChecks();
}

void MainWindow::saveSettings() {
    QSettings s;
    s.setValue(QStringLiteral("geometry"), saveGeometry());
    if (m_volume) s.setValue(QStringLiteral("volume"), m_volume->value());
    if (m_splitter && m_splitter->sizes().size() > 0)
        s.setValue(QStringLiteral("sidebarWidth"), m_splitter->sizes().first());
    if (m_actShowSidebar) s.setValue(QStringLiteral("showSidebar"), m_actShowSidebar->isChecked());
    if (m_player) {
        s.setValue(QStringLiteral("shuffle"), m_player->shuffle());
        s.setValue(QStringLiteral("repeat"), static_cast<int>(m_player->repeat()));
    }
    s.sync();
}
