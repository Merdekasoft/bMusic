#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QHash>
#include <QImage>
#include <QJsonArray>
#include <QLabel>
#include <QListView>
#include <QPersistentModelIndex>
#include <QPushButton>
#include <QSet>
#include <QStyledItemDelegate>
#include <QVector>
#include <QWidget>

class QContextMenuEvent;
class QDialog;
class QLineEdit;
class QComboBox;
class QMenu;
class QMouseEvent;
class QPainter;
class QPoint;
class QRect;
class QTimer;
class QThreadPool;
class QShowEvent;
class QHideEvent;
class RadioLogoCache;

struct RadioStation {
    QString id;
    QString name;
    QString city;      // kota / kategori (subteks kartu)
    QString region;    // Indonesia / Luar Negeri
    QString streamUrl;
    QString logoUrl;
    QString country;   // kode negara ISO (ID, US, ...)
    QString genre;
    QString codec;
    int bitrate = 0;
    bool builtin = false;
    bool favorite = false;
};

// Id stabil untuk stasiun bawaan, kustom, dan hasil direktori online.
QString radioStationId(const QString& name, const QString& streamUrl);

Q_DECLARE_METATYPE(RadioStation)

// Satu entri riwayat judul siaran (ICY) selama sesi pemutaran radio.
struct RadioHistoryEntry {
    QDateTime time;    // waktu judul mulai tampil
    QString title;     // judul lagu / acara
    QString station;   // nama stasiun saat itu
};

Q_DECLARE_METATYPE(RadioHistoryEntry)

namespace RadioUi {
constexpr int kCoverSize = 120;
constexpr int kCardWidth = 150;
constexpr int kCardHeight = 184;
constexpr int kGridSpacing = 20;
constexpr qreal kCardRadius = 6.0;
}

class RadioListModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Role {
        NameRole = Qt::UserRole + 1,
        CityRole,
        RegionRole,
        StreamUrlRole,
        LogoUrlRole,
        SubtitleRole,
        FavoriteRole
    };

    enum class Filter { All, Indonesia, Foreign, Favorites };

    explicit RadioListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

    const RadioStation& stationAt(int row) const { return m_filtered.at(row); }
    bool hasStation(int row) const { return row >= 0 && row < m_filtered.size(); }
    QStringList builtinIds() const;
    bool isCustom(int row) const;
    QStringList logoUrls() const;
    QVector<RadioStation> allStations() const { return m_all; }
    bool stationById(const QString& id, RadioStation* out = nullptr) const;

    void setFilter(Filter filter);
    void setSearchText(const QString& text);
    void addCustomStation(const RadioStation& station);
    // Gabungkan stasiun dari file ekspor/impor; lewati yang URL stream-nya sudah ada.
    // Mengembalikan jumlah stasiun baru yang benar-benar ditambahkan.
    int importStations(const QVector<RadioStation>& incoming, const QSet<QString>& favoriteIds = {});
    void updateCustomStation(int row, const RadioStation& station);
    void removeStation(int row);
    void toggleFavorite(int row);
    void load();
    void save() const;
    int visibleCount() const { return m_filtered.size(); }

signals:
    void changed();

private:
    void rebuild();
    bool matches(const RadioStation& s) const;
    int allIndexForRow(int row) const;
    QString storagePath() const;
    static QString legacyStoragePath();
    static QVector<RadioStation> defaultStations();

    QVector<RadioStation> m_all;
    QVector<RadioStation> m_filtered;
    Filter m_filter = Filter::All;
    QString m_searchText;
};

class RadioCardDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    explicit RadioCardDelegate(QObject* parent = nullptr);
    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    void setHovered(const QModelIndex& index);
    void setActive(const QString& streamUrl, bool playing, bool buffering);
    void setLogos(const QHash<QString, QImage>* logos);
    void setThumbs(const QHash<QString, QImage>* thumbs) { m_thumbs = thumbs; }
    void advanceAnimation();
    static QRect coverRect(const QRect& cell);
    static QRect playButtonRect(const QRect& cover);
    static QRect favoriteRect(const QRect& cover);
private:
    QPersistentModelIndex m_hovered;
    QString m_activeUrl;
    bool m_playing = false;
    bool m_buffering = false;
    double m_phase = 0.0;
    const QHash<QString, QImage>* m_logos = nullptr;
    const QHash<QString, QImage>* m_thumbs = nullptr;
};

class RadioCardView : public QListView {
    Q_OBJECT
public:
signals:
    void playClicked(const QModelIndex& index);
    void favoriteClicked(const QModelIndex& index);
    void contextMenuRequested(const QModelIndex& index, const QPoint& globalPos);
protected:
    void mousePressEvent(QMouseEvent* e) override;
    void contextMenuEvent(QContextMenuEvent* e) override;
};

class RadioView : public QWidget {
    Q_OBJECT
public:
    explicit RadioView(QWidget* parent = nullptr);
    ~RadioView() override;

    void setSearchText(const QString& text);
    int visibleStationCount() const;
    void setNowPlayingUrl(const QString& url);
    void setPlaying(bool playing);
    void setBuffering(bool buffering);
    // Pindah ke stasiun tetangga dalam daftar yang sedang tampil (delta +1/-1, wrap-around).
    void playAdjacentStation(int delta);
    // Putar stasiun berdasarkan id tersimpan (stasiun terakhir / restore sesi).
    bool playStationById(const QString& id);
    // Semua stasiun (tak terfilter) — untuk restore stasiun terakhir.
    QVector<RadioStation> allStations() const { return m_model->allStations(); }
    // Path file lokal hasil cache logo (kosong bila belum ada).
    QString localLogoPath(const QString& logoUrl) const;
    // Thumbnail final (rounded) bila sudah siap di background.
    QImage thumbForUrl(const QString& logoUrl) const { return m_thumbs.value(logoUrl); }
    // Ekspor/impor tanpa dialog (dipakai dialog Qt dan pengujian). Mengembalikan pesan hasil.
    QString exportToPath(const QString& path) const;
    int importFromPath(const QString& path);  // jumlah stasiun baru; <0 bila file tak terbaca

    // ---- Riwayat lagu siaran (ICY) — maksimal 50 entri terbaru, hanya sesi berjalan.
    // Mengembalikan true bila entri benar-benar ditambahkan (judul baru / stasiun berganti).
    bool recordRadioHistory(const QString& title, const QString& station);
    QVector<RadioHistoryEntry> radioHistory() const { return m_history; }
    void clearRadioHistory() { m_history.clear(); }
    void openHistoryDialog();  // dialog daftar riwayat + tombol "Salin Judul"

    // Atur Sleep Timer (menit); 0 = matikan. Dipanggil menu Sleep dan pengujian.
    void setSleepMinutes(int minutes);
    int sleepRemaining() const { return m_sleepRemaining; }

    // Minta logo stasiun dari cache (untuk LCD display)
    void requestLogoForStation(const QString& logoUrl);

    // Mulai memuat logo seluruh stasiun (dipanggil lazy saat halaman Radio pertama tampil).
    void ensureLogos();
    void ensureThumbs();
    void enqueueThumb(const QString& url);
    // Buka dialog Browse Radio (dipakai tombol di halaman Radio dan menu Winamp).
    void openBrowserDialog();

    // ---- Mode buffer (Normal / Koneksi Lambat) — tersimpan di QSettings.
    bool slowBufferMode() const { return m_slowBuffer; }
    void setSlowBufferMode(bool slow);  // menyimpan ke QSettings + memancarkan bufferModeChanged
    void openBufferModeMenu();          // submenu "Mode Buffer" (dipanggil dari menu ⋮)

protected:
    void showEvent(QShowEvent* e) override;
    void hideEvent(QHideEvent* e) override;

signals:
    void stationActivated(const RadioStation& station);
    void stationPlayRequested(const RadioStation& station);
    void stationsChanged();
    void sleepExpired();
    void logoCached(const QString& logoUrl);  // logo stasiun selesai diunduh
    void thumbReady(const QString& logoUrl);  // thumbnail final selesai dibangun di background
    void bufferModeChanged(bool slow);        // pilihan Mode Buffer berubah

private:
    void buildUi();
    void updateEmptyState();
    void syncActiveIndex();
    void updateEqTimer();  // jalankan/hentikan animasi equalizer sesuai status & visibilitas
    bool eventFilter(QObject* obj, QEvent* e) override;
    void openStationDialog(int row);  // row < 0: stasiun baru
    void openSleepMenu();
    void updateSleepButton();
    void openDataMenu();
    void exportStations();
    void importStations();
    void showContextMenu(const QModelIndex& index, const QPoint& globalPos);

    RadioListModel* m_model = nullptr;
    RadioCardView* m_view = nullptr;
    RadioCardDelegate* m_delegate = nullptr;
    RadioLogoCache* m_logoCache = nullptr;
    QHash<QString, QImage> m_logos;
    QHash<QString, QImage> m_thumbs;
    QSet<QString> m_thumbPending;
    QThreadPool* m_thumbPool = nullptr;
    QSet<QString> m_logoFailed;
    QLabel* m_empty = nullptr;
    QPushButton* m_allBtn = nullptr;
    QPushButton* m_idBtn = nullptr;
    QPushButton* m_foreignBtn = nullptr;
    QPushButton* m_favBtn = nullptr;
    QPushButton* m_addBtn = nullptr;
    QPushButton* m_browseBtn = nullptr;
    QPushButton* m_sleepBtn = nullptr;
    QPushButton* m_menuBtn = nullptr;
    QTimer* m_sleepTimer = nullptr;
    int m_sleepRemaining = 0;
    QPersistentModelIndex m_hovered;
    QPersistentModelIndex m_nowIndex;
    QString m_nowUrl;
    bool m_playing = false;
    bool m_buffering = false;
    QVector<RadioHistoryEntry> m_history;  // riwayat ICY sesi berjalan (maks 50)
    bool m_slowBuffer = false;
};
