#pragma once

#include <atomic>
#include <memory>

#include <QElapsedTimer>
#include <QImage>
#include <QHash>
#include <QMainWindow>
#include <QSet>
#include <QThread>
#include <QTimer>

#include "AlbumListModel.h"
#include "ArtistsView.h"
#include "GenresView.h"
#include "RadioView.h"
#include "PlayerController.h"
#include "Source.h"
#include "Track.h"

class QAction;
class AlbumDetailView;
class AlbumGridView;
class AlbumListModel;
class ArtistsView;
class GenresView;
class RadioView;
class SongTipPopup;
class WinampFrame;

namespace bos {
class WindowControls;
}
class QEvent;
class QFrame;
class QHelpEvent;
class QLabel;
class QLineEdit;
class QMenu;
class QMenuBar;
class QModelIndex;
class QNetworkAccessManager;
class QPainter;
class QPaintEvent;
class QResizeEvent;
class QShowEvent;
class QHideEvent;
class QSplitter;
class QStackedWidget;
class QVBoxLayout;
class QSystemTrayIcon;
class QTreeWidget;
class QTreeWidgetItem;
class QWidget;
class IconButton;
class ClickSlider;
class LcdDisplay;
class PlaylistManager;
class Scanner;
class SidebarModel;
class SidebarView;
class SidebarContainer;
class SongTable;
class TrackLibrary;
class TrackTableModel;
class Mpris2;

// Resolver playlist radio: ekstrak URL stream pertama dari berkas .pls / .m3u.
QString parsePlsUrl(const QString& text);
QString parseM3uUrl(const QString& text);

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    // Menambahkan file/folder MP3 ke perpustakaan. Bila `play` true, lagu pertama langsung diputar.
    void openPaths(const QStringList& paths, bool play);
    // Tampilan awal saat aplikasi dibuka: mode terakhir yang dipakai.
    void showInitialView();

protected:
    void changeEvent(QEvent* e) override;
    void paintEvent(QPaintEvent* e) override;
    void closeEvent(QCloseEvent* e) override;
    void showEvent(QShowEvent* e) override;
    void hideEvent(QHideEvent* e) override;
    void dragEnterEvent(QDragEnterEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;
    void dropEvent(QDropEvent* e) override;
    bool eventFilter(QObject* obj, QEvent* e) override;

private slots:
    void onPlayPause();
    void openAlbum(const QModelIndex& index);
    void backToAlbumGrid();
    void playAlbum(const AlbumEntry& album, bool shuffle);
    void playAlbumTrack(int row);
    void onCurrentChanged(const QString& path);
    void onPlayingChanged(bool playing);
    void onRadioMetadataChanged(const QString& title);
    void onRadioBuffering(bool buffering);
    void onRadioFailed();
    void onRadioTimeout();
    void onRadioQuality(const QString& codec, int bitrate);  // codec/bitrate di sebelah LIVE
    void onDurationChanged(qint64 ms);
    void onPlayerPosition(qint64 ms);
    void onBatchReady(const TrackList& tracks);
    void onScanFinished();
    void onSourceChanged(const Source& source);
    void onPlaylistsChanged();
    void onTableContextMenu(const QPoint& pos);
    void onSidebarContextMenu(const QPoint& pos);
    void createPlaylist();
    void addFilesDialog();
    void addFolderDialog();
    void removeSelected();
    void editSongInfo(const QString& path);
    void focusSearch();
    void revealCurrent();
    void revealInFileManager(const QString& path);
    void about();
    void toggleSidebar();
    void selectWinampSkin();
    void applyItunesSkinAction();
    void applyBuiltinWinampSkinAction();
    void clearWinampSkin();
    void refreshThemeFromSkin();
    void toggleWinampMode();     // skin bergantian: bMusic (iTunes) <-> jendela Winamp
    void layoutWinampWindows();  // posisi jendela Winamp (pemutar + playlist + EQ)
    QStringList winampDisplayList() const;  // isi playlist Winamp saat antrean kosong
    void showMainFromWinamp();   // kembali ke jendela bMusic

private:
    void createActions();
    void buildUi();
    void buildMenus();
    void buildWinampMenus();  // menu global yang sama untuk jendela Winamp
    void configureTable();
    void wireSignals();
    void startScanner();
    void loadLibrary();
    void restoreSettings();
    void saveSettings();
    void scheduleSave();
    void saveLibrary();

    void addPaths(const QStringList& paths);
    void playVisibleRow(int row);
    int rowOfTrackIndex(int trackIndex) const;
    void tryPendingPlay(bool final);
    void updateStatusBar();
    void updateTransportState();
    void updateRadioLcd();
    void loadRadioLogoForLcd(const QString& logoUrl);  // ambil logo dari cache/thumb untuk LCD
    QString radioElapsedText() const;  // "HH:MM:SS" durasi dengar radio
    void clearRadioState();
    void startRadio(const RadioStation& station);
    void resolveAndPlayRadio(const QString& playlistUrl, int generation);
    void skipBy(int delta);  // Next/Previous: radio -> stasiun tetangga, biasa -> antrean
    void restoreLastRadio(); // putar stasiun terakhir dari QSettings (tombol Play di halaman Radio)
    void updateMpris();      // sinkronkan metadata/status ke D-Bus MPRIS2
    void buildTray();        // system tray: kontrol cepat + submenu Radio Favorit
    // Teks/ikon Hide/Show mengikuti mode terakhir (bMusic atau Winamp).
    void updateTrayShowAction();
    bool winampModeActive() const;
    void toggleWindowFromTray();  // tampilkan bila tersembunyi, sembunyikan bila tampil
    void rebuildTrayFavorites();  // isi ulang submenu Radio Favorit dari model
    void setShuffle(bool on);
    void setRepeat(PlayerController::Repeat mode);
    void cycleRepeat();
    void applySource(const Source& source);
    void updateContentPage();
    void updateColumnRatios();
    void applyColumnWidths();
    void updateMaximizedChrome();
    void updateVolumeIcon(int value);
    void updateTrackActions();
    void showSongTooltip(QHelpEvent* e, const QModelIndex& idx);
    void hideSongTip();
    QImage coverFor(const QString& path) const;
    void fetchCoverAsync(const QString& path, const Track& t);
    QString selectedTrackPath() const;
    QString startDirectory() const;

    // pemutar
    TrackLibrary* m_library = nullptr;
    TrackTableModel* m_trackModel = nullptr;
    PlayerController* m_player = nullptr;
    WinampFrame* m_winampFrame = nullptr;  // satu jendela: pemutar + playlist + EQ
    bool m_viewModeRestored = false;  // mode terakhir sudah dipulihkan saat aplikasi dibuka
    QNetworkAccessManager* m_net = nullptr;
    Mpris2* m_mpris = nullptr;
    QSystemTrayIcon* m_tray = nullptr;
    SongTipPopup* m_songTip = nullptr;  // popup tooltip lagu bersudut membulat
    int m_songTipRow = -1;
    QMenu* m_trayMenu = nullptr;
    QMenu* m_trayFavMenu = nullptr;
    QAction* m_trayPlayPause = nullptr;
    QAction* m_trayStop = nullptr;
    QAction* m_trayShowAct = nullptr;
    QSet<QString> m_noCover;  // path yang sudah pasti tidak punya cover (hindari query berulang)

    // UI
    QVBoxLayout* m_rootLayout = nullptr;  // pola pdf: layout di dalam root
    QVBoxLayout* m_holderLayout = nullptr;  // pola pdf: holder margin EDGE di jendela
    QWidget* m_rootWidget = nullptr;   // pola pdf: #root border-radius di dalam holder
    QStackedWidget* m_contentStack = nullptr;
    AlbumListModel* m_albumModel = nullptr;
    AlbumGridView* m_albumGrid = nullptr;
    AlbumDetailView* m_albumDetail = nullptr;
    ArtistsView* m_artistsView = nullptr;
    GenresView* m_genresView = nullptr;
    RadioView* m_radioView = nullptr;
    AlbumEntry m_openAlbum;  // album yang sedang ditampilkan di halaman detail
    QFrame* m_toolbar = nullptr;
    bos::WindowControls* m_winControls = nullptr;  // disembunyikan saat jendela maximize
    QFrame* m_statusbar = nullptr;
    SongTable* m_table = nullptr;
    SidebarContainer* m_sidebarContainer = nullptr;
    SidebarView* m_sidebarView = nullptr;
    PlaylistManager* m_playlistManager = nullptr;
    SidebarModel* m_sidebarModel = nullptr;
    QSplitter* m_splitter = nullptr;
    int m_lastSidebarWidth = 180;
    LcdDisplay* m_lcd = nullptr;
    QLineEdit* m_search = nullptr;
    QLabel* m_status = nullptr;
    IconButton* m_prev = nullptr;
    IconButton* m_play = nullptr;
    IconButton* m_next = nullptr;
    IconButton* m_volButton = nullptr;
    IconButton* m_shuffleBtn = nullptr;
    IconButton* m_repeatBtn = nullptr;
    IconButton* m_addPlaylist = nullptr;
    ClickSlider* m_volume = nullptr;

    // aksi
    QAction* m_actAddFiles = nullptr;
    QAction* m_actAddFolder = nullptr;
    QAction* m_actRemove = nullptr;
    QAction* m_actSongInfo = nullptr;
    QAction* m_actQuit = nullptr;
    QAction* m_actMinimize = nullptr;
    QAction* m_actMaximize = nullptr;
    QAction* m_actClose = nullptr;
    QAction* m_actPlayPause = nullptr;
    QAction* m_actNext = nullptr;
    QAction* m_actPrev = nullptr;
    QAction* m_actShuffle = nullptr;
    QAction* m_actWinampPlayer = nullptr;
    QAction* m_actRepeat[3] = {nullptr, nullptr, nullptr};
    QMenu* m_repeatMenu = nullptr;
    QMenu* m_winampRepeatMenu = nullptr;  // submenu Repeat di menu global Winamp
    QAction* m_actVolUp = nullptr;
    QAction* m_actVolDown = nullptr;
    QAction* m_actFind = nullptr;
    QAction* m_actReveal = nullptr;
    QAction* m_actAbout = nullptr;
    QAction* m_actShowSidebar = nullptr;
    QAction* m_actItunesSkin = nullptr;
    QAction* m_actWinampBuiltinSkin = nullptr;
    QAction* m_actWinampSkin = nullptr;
    QAction* m_actWinampSkinClear = nullptr;
    QMenu* m_winampSkinMenu = nullptr;
    void refreshSkinChecks();

    // pemindaian
    QThread m_scanThread;
    std::shared_ptr<std::atomic_bool> m_scanCancel = std::make_shared<std::atomic_bool>(false);
    Scanner* m_scanner = nullptr;
    int m_pendingScans = 0;
    int m_scannedCount = 0;
    QString m_pendingPlayPath;  // file yang harus diputar begitu masuk perpustakaan
    QString m_pendingPlayDir;   // folder: putar lagu pertama di bawahnya
    // Path dari argumen baris perintah yang datang sebelum pemindai/library siap
    // (main.cpp memanggil openPaths() sebelum event loop berjalan).
    QStringList m_startupPaths;
    bool m_startupPlay = false;

    // lain-lain
    QTimer m_saveTimer;
    QTimer m_filterTimer;
    QTimer m_radioTimeout;
    QTimer m_radioElapsedTimer;  // detak 1 detik untuk timer LCD radio (hanya saat playing)
    int m_radioElapsedSec = 0;
    QList<double> m_columnRatios;
    bool m_applyingColumnWidths = false;
    QString m_lastCoverPath;
    QImage m_lastCover;
    Source m_currentSource;
    bool m_playCounted = false;   // sekali per putaran lagu
    qint64 m_lastPosition = 0;
    QString m_radioNowUrl;
    QString m_radioNowName;
    QString m_radioNowSubtitle;
    QString m_radioNowLogoUrl;
    QString m_radioMetadata;
    QString m_radioReconnectText;
    QString m_radioQualityText;  // "AAC 128 kbps" — detail kualitas di tooltip LCD
    QString m_radioBitrateText;  // "128 kbps" — ringkas untuk baris kedua LCD
    QImage m_radioNowLogo;
    bool m_radioConnecting = false;
    bool m_radioFailed = false;
    int m_radioResolveGen = 0;
    QElapsedTimer m_winampToggle;  // debounce pintasan Winamp Player

    // jendela tanpa bingkai native: resize di tepi, geser lewat toolbar
    int m_resizeEdges = 0;
    QPoint m_resizeStart;
    QRect m_resizeGeometry;
    bool m_moving = false;
    QPoint m_moveStart;
    QPoint m_moveWindowStart;
    double m_moveRatioX = 0.0;
    double m_moveRatioY = 0.0;
};
