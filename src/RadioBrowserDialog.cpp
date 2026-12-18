#include "RadioBrowserDialog.h"

#include "Glyphs.h"
#include "RadioLogoCache.h"
#include "Theme.h"
#include "Widgets.h"
#include "bos_window_controls.h"

#include <QAbstractButton>
#include <QCursor>
#include <QEnterEvent>
#include <QFile>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QHash>
#include <QIcon>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPolygonF>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

namespace {
constexpr int kRequestTimeoutMs = 15000;
constexpr int kCountryTimeoutMs = 10000;
constexpr int kPageSize = 10;
constexpr int kRowHeight = 54;
constexpr int kLogoSize = 36;

struct CountrySeed {
    const char* code;
    const char* name;
};

// Daftar cadangan lengkap: dipakai instan saat dialog dibuka dan tetap tersedia
// bila endpoint /json/countries tidak dapat dihubungi. Indonesia disematkan
// terpisah di bawah All Countries, jadi dilewati saat daftar A-Z dibangun.
const CountrySeed kCountrySeeds[] = {
    {"AF", "Afghanistan"}, {"AL", "Albania"}, {"DZ", "Algeria"}, {"AD", "Andorra"},
    {"AO", "Angola"}, {"AG", "Antigua and Barbuda"}, {"AR", "Argentina"}, {"AM", "Armenia"},
    {"AU", "Australia"}, {"AT", "Austria"}, {"AZ", "Azerbaijan"}, {"BS", "Bahamas"},
    {"BH", "Bahrain"}, {"BD", "Bangladesh"}, {"BB", "Barbados"}, {"BY", "Belarus"},
    {"BE", "Belgium"}, {"BZ", "Belize"}, {"BJ", "Benin"}, {"BT", "Bhutan"},
    {"BO", "Bolivia"}, {"BA", "Bosnia and Herzegovina"}, {"BW", "Botswana"}, {"BR", "Brazil"},
    {"BN", "Brunei"}, {"BG", "Bulgaria"}, {"BF", "Burkina Faso"}, {"BI", "Burundi"},
    {"CV", "Cabo Verde"}, {"KH", "Cambodia"}, {"CM", "Cameroon"}, {"CA", "Canada"},
    {"CF", "Central African Republic"}, {"TD", "Chad"}, {"CL", "Chile"}, {"CN", "China"},
    {"CO", "Colombia"}, {"KM", "Comoros"}, {"CG", "Congo"}, {"CD", "Congo (DRC)"},
    {"CR", "Costa Rica"}, {"CI", "Cote d'Ivoire"}, {"HR", "Croatia"}, {"CU", "Cuba"},
    {"CY", "Cyprus"}, {"CZ", "Czechia"}, {"DK", "Denmark"}, {"DJ", "Djibouti"},
    {"DM", "Dominica"}, {"DO", "Dominican Republic"}, {"EC", "Ecuador"}, {"EG", "Egypt"},
    {"SV", "El Salvador"}, {"GQ", "Equatorial Guinea"}, {"ER", "Eritrea"}, {"EE", "Estonia"},
    {"SZ", "Eswatini"}, {"ET", "Ethiopia"}, {"FJ", "Fiji"}, {"FI", "Finland"},
    {"FR", "France"}, {"GA", "Gabon"}, {"GM", "Gambia"}, {"GE", "Georgia"},
    {"DE", "Germany"}, {"GH", "Ghana"}, {"GR", "Greece"}, {"GD", "Grenada"},
    {"GT", "Guatemala"}, {"GN", "Guinea"}, {"GW", "Guinea-Bissau"}, {"GY", "Guyana"},
    {"HT", "Haiti"}, {"HN", "Honduras"}, {"HU", "Hungary"}, {"IS", "Iceland"},
    {"IN", "India"}, {"ID", "Indonesia"}, {"IR", "Iran"}, {"IQ", "Iraq"},
    {"IE", "Ireland"}, {"IL", "Israel"}, {"IT", "Italy"}, {"JM", "Jamaica"},
    {"JP", "Japan"}, {"JO", "Jordan"}, {"KZ", "Kazakhstan"}, {"KE", "Kenya"},
    {"KI", "Kiribati"}, {"XK", "Kosovo"}, {"KW", "Kuwait"}, {"KG", "Kyrgyzstan"},
    {"LA", "Laos"}, {"LV", "Latvia"}, {"LB", "Lebanon"}, {"LS", "Lesotho"},
    {"LR", "Liberia"}, {"LY", "Libya"}, {"LI", "Liechtenstein"}, {"LT", "Lithuania"},
    {"LU", "Luxembourg"}, {"MG", "Madagascar"}, {"MW", "Malawi"}, {"MY", "Malaysia"},
    {"MV", "Maldives"}, {"ML", "Mali"}, {"MT", "Malta"}, {"MH", "Marshall Islands"},
    {"MR", "Mauritania"}, {"MU", "Mauritius"}, {"MX", "Mexico"}, {"FM", "Micronesia"},
    {"MD", "Moldova"}, {"MC", "Monaco"}, {"MN", "Mongolia"}, {"ME", "Montenegro"},
    {"MA", "Morocco"}, {"MZ", "Mozambique"}, {"MM", "Myanmar"}, {"NA", "Namibia"},
    {"NR", "Nauru"}, {"NP", "Nepal"}, {"NL", "Netherlands"}, {"NZ", "New Zealand"},
    {"NI", "Nicaragua"}, {"NE", "Niger"}, {"NG", "Nigeria"}, {"KP", "North Korea"},
    {"MK", "North Macedonia"}, {"NO", "Norway"}, {"OM", "Oman"}, {"PK", "Pakistan"},
    {"PW", "Palau"}, {"PS", "Palestine"}, {"PA", "Panama"}, {"PG", "Papua New Guinea"},
    {"PY", "Paraguay"}, {"PE", "Peru"}, {"PH", "Philippines"}, {"PL", "Poland"},
    {"PT", "Portugal"}, {"QA", "Qatar"}, {"RO", "Romania"}, {"RU", "Russia"},
    {"RW", "Rwanda"}, {"KN", "Saint Kitts and Nevis"}, {"LC", "Saint Lucia"},
    {"VC", "Saint Vincent and the Grenadines"}, {"WS", "Samoa"}, {"SM", "San Marino"},
    {"ST", "Sao Tome and Principe"}, {"SA", "Saudi Arabia"}, {"SN", "Senegal"},
    {"RS", "Serbia"}, {"SC", "Seychelles"}, {"SL", "Sierra Leone"}, {"SG", "Singapore"},
    {"SK", "Slovakia"}, {"SI", "Slovenia"}, {"SB", "Solomon Islands"}, {"SO", "Somalia"},
    {"ZA", "South Africa"}, {"KR", "South Korea"}, {"SS", "South Sudan"}, {"ES", "Spain"},
    {"LK", "Sri Lanka"}, {"SD", "Sudan"}, {"SR", "Suriname"}, {"SE", "Sweden"},
    {"CH", "Switzerland"}, {"SY", "Syria"}, {"TW", "Taiwan"}, {"TJ", "Tajikistan"},
    {"TZ", "Tanzania"}, {"TH", "Thailand"}, {"TL", "Timor-Leste"}, {"TG", "Togo"},
    {"TO", "Tonga"}, {"TT", "Trinidad and Tobago"}, {"TN", "Tunisia"}, {"TR", "Turkey"},
    {"TM", "Turkmenistan"}, {"TV", "Tuvalu"}, {"UG", "Uganda"}, {"UA", "Ukraine"},
    {"AE", "United Arab Emirates"}, {"GB", "United Kingdom"}, {"US", "United States"},
    {"UY", "Uruguay"}, {"UZ", "Uzbekistan"}, {"VU", "Vanuatu"}, {"VA", "Vatican City"},
    {"VE", "Venezuela"}, {"VN", "Vietnam"}, {"YE", "Yemen"}, {"ZM", "Zambia"},
    {"ZW", "Zimbabwe"},
};

const QColor kTextMuted(0x6b, 0x72, 0x80);
const QColor kIconColor(0x3b, 0x40, 0x48);
const QColor kButtonFill(0xf7, 0xf8, 0xfa);
const QColor kButtonBorder(0xc6, 0xcc, 0xd4);

// Bendera asli 18x12 dari aset PNG di qrc (:/flags): dipotong center-crop agar
// rasio seragam, dengan sudut membulat. Kode tanpa aset memakai badge ISO.
QIcon countryFlagIcon(const QString& code) {
    constexpr int w = 18;
    constexpr int h = 12;
    constexpr qreal dpr = 2.0;
    const QString key = code.trimmed().toUpper();

    // Cache QImage (bukan QPixmap) supaya aman terhadap urutan penghancuran
    // objek statis saat aplikasi keluar.
    static QHash<QString, QImage> images;
    auto it = images.find(key);
    if (it == images.end()) {
        QImage img;
        if (key.size() == 2)
            img = QImage(QStringLiteral(":/flags/%1.png").arg(key.toLower()));
        it = images.insert(key, img);
    }
    const QImage flag = it.value();

    QPixmap pm(int(w * dpr), int(h * dpr));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(0, 0, w, h), 2.0, 2.0);
    p.setClipPath(clip);

    const QRectF full(0, 0, w, h);
    p.fillRect(full, Qt::white);

    if (!flag.isNull()) {
        const qreal targetAspect = qreal(w) / h;
        const qreal srcAspect = qreal(flag.width()) / flag.height();
        if (srcAspect < 1.0) {
            // Bendera potret (mis. Nepal) hancur bila dipotong: tampilkan utuh
            // tanpa memaksa rasionya, di tengah chip.
            const qreal scale = qMin(w / qreal(flag.width()), h / qreal(flag.height()));
            const QSizeF fit(flag.width() * scale, flag.height() * scale);
            p.drawImage(QRectF((w - fit.width()) / 2.0, (h - fit.height()) / 2.0,
                               fit.width(), fit.height()),
                        flag);
        } else {
            QRectF src(0, 0, flag.width(), flag.height());
            if (srcAspect > targetAspect) {
                const qreal cropped = flag.height() * targetAspect;
                src = QRectF((flag.width() - cropped) / 2.0, 0, cropped, flag.height());
            } else {
                const qreal cropped = flag.width() / targetAspect;
                src = QRectF(0, (flag.height() - cropped) / 2.0, flag.width(), cropped);
            }
            p.drawImage(full, flag, src);
        }
    } else if (key.isEmpty() || key == QStringLiteral("INT")) {
        p.fillRect(full, QColor(0xEE, 0xF0, 0xF1));
        p.setPen(QPen(QColor(0x7b, 0x84, 0x90), 1.1));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(w / 2.0, h / 2.0), 4.2, 4.2);
        p.drawLine(QPointF(w / 2.0, 1.8), QPointF(w / 2.0, h - 1.8));
        p.drawLine(QPointF(4.8, h / 2.0), QPointF(w - 4.8, h / 2.0));
        p.drawEllipse(QPointF(w / 2.0, h / 2.0), 1.9, 4.2);
    } else {
        // Aset tidak ditemukan: badge kode ISO 2 huruf, tidak pernah kosong.
        p.fillRect(full, QColor(0xEE, 0xF0, 0xF1));
        QFont badgeFont = p.font();
        badgeFont.setPixelSize(6);
        badgeFont.setBold(true);
        badgeFont.setLetterSpacing(QFont::AbsoluteSpacing, -0.2);
        p.setFont(badgeFont);
        p.setPen(QColor(0x4b, 0x55, 0x63));
        p.drawText(full, Qt::AlignCenter, key.left(2));
    }

    p.setClipping(false);
    p.setPen(QPen(QColor(0, 0, 0, 38), 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(0.5, 0.5, w - 1.0, h - 1.0), 2.0, 2.0);
    p.end();
    return QIcon(pm);
}
// Tombol preview bulat 28x28: ikon play, berubah menjadi stop saat stasiun diputar.
class PreviewButton : public QAbstractButton {
public:
    explicit PreviewButton(QWidget* parent = nullptr) : QAbstractButton(parent) {
        setFixedSize(28, 28);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
    }

    void setPlaying(bool playing) {
        if (m_playing == playing) return;
        m_playing = playing;
        setToolTip(playing ? tr("Stop preview") : tr("Preview station"));
        update();
    }

protected:
    void enterEvent(QEnterEvent* e) override {
        m_hover = true;
        update();
        QAbstractButton::enterEvent(e);
    }
    void leaveEvent(QEvent* e) override {
        m_hover = false;
        update();
        QAbstractButton::leaveEvent(e);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        QColor bg = m_playing ? QColor(0xEE, 0xF0, 0xF1) : kButtonFill;
        QColor border = m_playing ? QColor(0x2b, 0x88, 0xd8) : kButtonBorder;
        if (isDown()) bg = m_playing ? QColor(0xd5, 0xe7, 0xf7) : QColor(0xe2, 0xe6, 0xea);
        else if (m_hover) bg = m_playing ? QColor(0xEE, 0xF0, 0xF1) : QColor(0xEE, 0xF0, 0xF1);
        p.setPen(QPen(border, 1.0));
        p.setBrush(bg);
        p.drawEllipse(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));

        if (m_playing) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0x2b, 0x88, 0xd8));
            p.drawRoundedRect(QRectF(10.0, 10.0, 8.0, 8.0), 1.5, 1.5);
        } else {
            paintGlyph(p, Glyph::Play, QRectF(9.6, 9.0, 10.0, 10.0), kIconColor);
        }
    }

private:
    bool m_playing = false;
    bool m_hover = false;
};
}  // namespace

// Satu baris hasil pencarian: logo, judul + badge negara + metadata, lalu aksi preview/save.
class RadioResultRow : public QWidget {
public:
    using Callback = std::function<void()>;

    RadioResultRow(const RadioStation& station, bool saved, QWidget* parent = nullptr)
        : QWidget(parent), m_station(station) {
        setFixedHeight(kRowHeight);
        setAttribute(Qt::WA_Hover, false);

        auto* h = new QHBoxLayout(this);
        h->setContentsMargins(14, 0, 14, 0);
        h->setSpacing(12);

        m_logo = new QLabel(this);
        m_logo->setFixedSize(kLogoSize, kLogoSize);
        m_logo->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        refreshLogoPixmap();
        h->addWidget(m_logo, 0, Qt::AlignVCenter);

        auto* info = new QVBoxLayout;
        info->setSpacing(3);
        info->setContentsMargins(0, 0, 0, 0);

        m_title = new ElidedLabel(this);
        m_title->setObjectName(QStringLiteral("radioRowTitle"));
        m_title->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        m_title->setFullText(station.name);
        info->addWidget(m_title);

        auto* metaRow = new QHBoxLayout;
        metaRow->setSpacing(6);
        metaRow->setContentsMargins(0, 0, 0, 0);

        m_badge = new QLabel(station.country.toUpper(), this);
        m_badge->setObjectName(QStringLiteral("radioCountryBadge"));
        m_badge->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        m_badge->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        m_badge->setAlignment(Qt::AlignCenter);
        m_badge->setVisible(!station.country.isEmpty());
        metaRow->addWidget(m_badge, 0, Qt::AlignVCenter);

        QStringList meta;
        if (!station.codec.isEmpty()) meta << station.codec;
        if (station.bitrate > 0) meta << tr("%1 kbps").arg(station.bitrate);
        if (!station.genre.isEmpty()) meta << station.genre;
        m_meta = new ElidedLabel(this);
        m_meta->setObjectName(QStringLiteral("radioRowMeta"));
        m_meta->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        m_meta->setFullText(meta.join(QStringLiteral(" • ")));
        m_meta->setVisible(!meta.isEmpty());
        metaRow->addWidget(m_meta, 1);
        info->addLayout(metaRow);

        h->addLayout(info, 1);

        m_preview = new PreviewButton(this);
        m_preview->setToolTip(tr("Preview station"));
        m_preview->installEventFilter(this);
        connect(m_preview, &QAbstractButton::clicked, this, [this]() {
            if (onPreview) onPreview();
        });
        h->addWidget(m_preview, 0, Qt::AlignVCenter);

        m_save = new QPushButton(tr("+ Save"), this);
        m_save->setObjectName(QStringLiteral("radioSave"));
        m_save->setFixedHeight(28);
        m_save->setCursor(Qt::PointingHandCursor);
        m_save->setFocusPolicy(Qt::NoFocus);
        m_save->installEventFilter(this);
        connect(m_save, &QPushButton::clicked, this, [this]() {
            if (onSave) onSave();
        });
        h->addWidget(m_save, 0, Qt::AlignVCenter);

        if (saved) setSaved(true);
    }

    const RadioStation& station() const { return m_station; }

    void setLogo(const QImage& image) {
        m_logoImage = image;
        refreshLogoPixmap();
    }

    void setSaved(bool saved) {
        if (m_saved == saved) return;
        m_saved = saved;
        m_save->setText(saved ? tr("Saved") : tr("+ Save"));
        m_save->setEnabled(!saved);
        m_save->setProperty("saved", saved);
        m_save->style()->unpolish(m_save);
        m_save->style()->polish(m_save);
        m_save->update();
    }

    void setPreviewing(bool playing) {
        m_preview->setPlaying(playing);
    }

    Callback onPreview;
    Callback onSave;

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), QColor(0xEE, 0xF0, 0xF1));
        p.setPen(QColor(0xDF, 0xE5, 0xEA));
        p.drawLine(0, height() - 1, width(), height() - 1);
    }

    void enterEvent(QEnterEvent* e) override {
        QWidget::enterEvent(e);
        updateHoverFromCursor();
    }
    void leaveEvent(QEvent* e) override {
        QWidget::leaveEvent(e);
        updateHoverFromCursor();
    }
    bool eventFilter(QObject* obj, QEvent* e) override {
        if ((obj == m_preview || obj == m_save) &&
            (e->type() == QEvent::Enter || e->type() == QEvent::Leave))
            updateHoverFromCursor();
        return QWidget::eventFilter(obj, e);
    }

private:
    void updateHoverFromCursor() {
        const bool inside = rect().contains(mapFromGlobal(QCursor::pos()));
        if (inside == m_hover) return;
        m_hover = inside;
        update();
    }

    void refreshLogoPixmap() {
        const qreal dpr = devicePixelRatioF() > 0.0 ? devicePixelRatioF() : 1.0;
        QPixmap pm;
        if (!m_logoImage.isNull()) {
            pm = createRoundedPixmap(QPixmap::fromImage(m_logoImage), QSize(kLogoSize, kLogoSize), 6.0, dpr);
        } else {
            const int px = qCeil(kLogoSize * dpr);
            pm = QPixmap(px, px);
            pm.setDevicePixelRatio(dpr);
            pm.fill(Qt::transparent);
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing, true);
            const QRectF r(0.5, 0.5, kLogoSize - 1.0, kLogoSize - 1.0);
            QPainterPath clip;
            clip.addRoundedRect(r, 6.0, 6.0);
            p.fillPath(clip, QColor(0xee, 0xf1, 0xf5));
            p.setPen(QPen(QColor(0, 0, 0, 22), 1.0));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(r, 6.0, 6.0);
            paintGlyph(p, Glyph::SpeakerHigh, QRectF(10.0, 10.0, 16.0, 16.0), QColor(0x9a, 0xa3, 0xad));
        }
        m_logo->setPixmap(pm);
    }

    RadioStation m_station;
    QLabel* m_logo = nullptr;
    ElidedLabel* m_title = nullptr;
    QLabel* m_badge = nullptr;
    ElidedLabel* m_meta = nullptr;
    PreviewButton* m_preview = nullptr;
    QPushButton* m_save = nullptr;
    QImage m_logoImage;
    bool m_saved = false;
    bool m_hover = false;
};

RadioBrowserDialog::RadioBrowserDialog(QWidget* parent)
    : QDialog(parent), m_net(new QNetworkAccessManager(this)), m_logoCache(new RadioLogoCache(this)) {
    setObjectName(QStringLiteral("radioBrowserDialog"));
    setWindowTitle(tr("Browse Radio"));
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, true);
    // Tinggi 720 px menyisakan ruang tepat untuk 10 baris x 54 px tanpa scroll.
    setMinimumSize(760, 720);
    resize(900, 720);

    auto* shell = new QWidget(this);
    shell->setAttribute(Qt::WA_TranslucentBackground, true);
    m_shellLayout = new QVBoxLayout(shell);
    m_shellLayout->setContentsMargins(12, 12, 12, 12);
    m_shellLayout->setSpacing(0);

    auto* frame = new QFrame(shell);
    frame->setObjectName(QStringLiteral("radioBrowseFrame"));
    auto* root = new QVBoxLayout(frame);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // ---- header kustom (judul + kontrol jendela), bisa digeser
    m_header = new QFrame(frame);
    m_header->setObjectName(QStringLiteral("radioBrowseHeader"));
    m_header->setFixedHeight(44);
    m_header->installEventFilter(this);
    auto* hl = new QHBoxLayout(m_header);
    hl->setContentsMargins(16, 0, 10, 0);
    hl->setSpacing(6);
    m_headerTitle = new QLabel(tr("Browse Radio"), m_header);
    m_headerTitle->setObjectName(QStringLiteral("radioBrowseTitle"));
    m_headerTitle->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    hl->addWidget(m_headerTitle);
    hl->addStretch(1);

    // Tiga tombol jendela yang sama dengan jendela utama (bentuk, ukuran, warna).
    m_winControls = new bos::WindowControls(m_header);
    hl->addWidget(m_winControls);
    root->addWidget(m_header);

    // ---- isi: sidebar negara (kiri) + hasil stasiun (kanan)
    auto* body = new QWidget(frame);
    auto* bodyLayout = new QHBoxLayout(body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);

    auto* countryPanel = new QFrame(body);
    countryPanel->setObjectName(QStringLiteral("radioCountryPanel"));
    countryPanel->setFixedWidth(194);
    auto* countryLayout = new QVBoxLayout(countryPanel);
    countryLayout->setContentsMargins(14, 14, 10, 12);
    countryLayout->setSpacing(10);

    auto* countriesTitle = new QLabel(tr("Countries"), countryPanel);
    countriesTitle->setObjectName(QStringLiteral("radioCountryHeader"));
    countryLayout->addWidget(countriesTitle);

    m_countrySearch = new QLineEdit(countryPanel);
    m_countrySearch->setObjectName(QStringLiteral("radioCountrySearch"));
    m_countrySearch->setPlaceholderText(tr("Search country..."));
    m_countrySearch->setFixedHeight(28);
    m_countrySearch->setClearButtonEnabled(true);
    countryLayout->addWidget(m_countrySearch);

    m_countryList = new QListWidget(countryPanel);
    m_countryList->setObjectName(QStringLiteral("radioCountryList"));
    m_countryList->setFrameShape(QFrame::NoFrame);
    m_countryList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_countryList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_countryList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_countryList->setUniformItemSizes(true);
    m_countryList->setIconSize(QSize(18, 12));
    m_countryList->setSpacing(0);
    countryLayout->addWidget(m_countryList, 1);

    QVector<CountryOption> seeds;
    seeds.reserve(int(sizeof(kCountrySeeds) / sizeof(kCountrySeeds[0])));
    for (const CountrySeed& entry : kCountrySeeds)
        seeds.append(CountryOption{QString::fromUtf8(entry.name), QString::fromLatin1(entry.code)});
    rebuildCountryList(seeds);

    connect(m_countrySearch, &QLineEdit::textChanged, this, &RadioBrowserDialog::filterCountryList);
    connect(m_countryList, &QListWidget::currentRowChanged, this, [this](int row) {
        QListWidgetItem* item = m_countryList->item(row);
        if (!item) return;
        m_countryCode = item->data(Qt::UserRole).toString();
        search();
    });

    auto* right = new QWidget(body);
    auto* bl = new QVBoxLayout(right);
    bl->setContentsMargins(18, 14, 18, 10);
    bl->setSpacing(10);

    // ---- pencarian stasiun di bagian atas panel kanan, tinggi 32 px
    auto* top = new QHBoxLayout;
    top->setSpacing(8);
    m_search = new QLineEdit(right);
    m_search->setObjectName(QStringLiteral("radioSearch"));
    m_search->setPlaceholderText(tr("Search station name or genre..."));
    m_search->setFixedHeight(32);
    m_search->setClearButtonEnabled(true);
    m_search->addAction(Theme::sidebarIcon(Glyph::Search), QLineEdit::LeadingPosition);

    m_searchBtn = new QPushButton(tr("Search"), right);
    m_searchBtn->setObjectName(QStringLiteral("radioSearchButton"));
    m_searchBtn->setFixedHeight(32);
    m_searchBtn->setCursor(Qt::PointingHandCursor);
    m_searchBtn->setFocusPolicy(Qt::NoFocus);

    top->addWidget(m_search, 1);
    top->addWidget(m_searchBtn);
    bl->addLayout(top);

    bodyLayout->addWidget(countryPanel);
    bodyLayout->addWidget(right, 1);

    m_results = new QListWidget(right);
    m_results->setObjectName(QStringLiteral("radioBrowseList"));
    m_results->setSelectionMode(QAbstractItemView::NoSelection);
    m_results->setFocusPolicy(Qt::NoFocus);
    m_results->setFrameShape(QFrame::NoFrame);
    m_results->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_results->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_results->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_results->setUniformItemSizes(true);
    m_results->setSpacing(0);
    bl->addWidget(m_results, 1);

    // ---- footer: status halaman di kiri, navigasi Prev/Next di kanan
    auto* footer = new QHBoxLayout;
    footer->setSpacing(10);
    m_status = new QLabel(right);
    m_status->setObjectName(QStringLiteral("radioBrowseStatus"));
    m_progress = new QProgressBar(right);
    m_progress->setObjectName(QStringLiteral("radioBrowseProgress"));
    m_progress->setRange(0, 0);
    m_progress->setTextVisible(false);
    m_progress->setFixedSize(96, 4);
    m_progress->hide();
    footer->addWidget(m_status);
    footer->addStretch(1);
    footer->addWidget(m_progress, 0, Qt::AlignVCenter);

    auto* pageNav = new QHBoxLayout;
    pageNav->setSpacing(6);
    m_prevBtn = new QPushButton(tr("< Prev"), right);
    m_prevBtn->setObjectName(QStringLiteral("radioPagePrev"));
    m_prevBtn->setFixedHeight(28);
    m_prevBtn->setCursor(Qt::PointingHandCursor);
    m_prevBtn->setFocusPolicy(Qt::NoFocus);
    m_nextBtn = new QPushButton(tr("Next >"), right);
    m_nextBtn->setObjectName(QStringLiteral("radioPageNext"));
    m_nextBtn->setFixedHeight(28);
    m_nextBtn->setCursor(Qt::PointingHandCursor);
    m_nextBtn->setFocusPolicy(Qt::NoFocus);
    pageNav->addWidget(m_prevBtn);
    pageNav->addWidget(m_nextBtn);
    footer->addLayout(pageNav);
    bl->addLayout(footer);

    root->addWidget(body, 1);
    m_shellLayout->addWidget(frame);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(shell);

    m_shadow = new RoundedShadowEffect(shell);
    m_shadow->setInsets(QMargins(12, 12, 12, 12));
    m_shadow->setShadow(QColor(0, 0, 0, 0), QPoint(0, 0));
    m_shadow->setRadius(10.0);
    shell->setGraphicsEffect(m_shadow);

    connect(m_logoCache, &RadioLogoCache::logoReady, this, [this](const QString& url, const QImage& image) {
        auto it = m_logoRows.find(url);
        if (it == m_logoRows.end()) return;
        if (!image.isNull()) it.value()->setLogo(image);
        m_logoRows.erase(it);
    });

    connect(m_searchBtn, &QPushButton::clicked, this, &RadioBrowserDialog::search);
    connect(m_search, &QLineEdit::returnPressed, this, &RadioBrowserDialog::search);
    connect(m_prevBtn, &QPushButton::clicked, this, [this]() {
        if (m_currentPage <= 1 || m_loading) return;
        --m_currentPage;
        fetchPage();
    });
    connect(m_nextBtn, &QPushButton::clicked, this, [this]() {
        if (!m_hasNextPage || m_loading) return;
        ++m_currentPage;
        fetchPage();
    });

    loadCountries();
    search();
}

void RadioBrowserDialog::setSavedStationUrls(const QSet<QString>& urls) {
    m_savedUrls = urls;
    for (RadioResultRow* row : m_rows) row->setSaved(m_savedUrls.contains(row->station().streamUrl));
}

void RadioBrowserDialog::setPlayingStationUrl(const QString& url) {
    m_playingUrl = url;
    updatePreviewButtons();
}

void RadioBrowserDialog::toggleMaximized() {
    if (isMaximized()) showNormal();
    else showMaximized();
}

void RadioBrowserDialog::changeEvent(QEvent* e) {
    QDialog::changeEvent(e);
    if (e->type() != QEvent::WindowStateChange) return;
    const bool maximized = isMaximized();
    if (m_winControls)
        m_winControls->setVisible(!maximized);
    // Sama seperti jendela utama: saat maximize, bayangan dan sudut membulat dilepas
    // agar dialog menempel penuh ke tepi layar.
    const int margin = maximized ? 0 : 12;
    if (m_shellLayout) m_shellLayout->setContentsMargins(margin, margin, margin, margin);
    if (m_shadow) {
        m_shadow->setInsets(QMargins(margin, margin, margin, margin));
        m_shadow->setRadius(maximized ? 0.0 : 10.0);
    }
}

bool RadioBrowserDialog::eventFilter(QObject* obj, QEvent* e) {
    if (obj == m_header) {
        switch (e->type()) {
        case QEvent::MouseButtonPress: {
            auto* me = static_cast<QMouseEvent*>(e);
            if (me->button() == Qt::LeftButton && !isMaximized()) {
                m_dragOffset = me->globalPosition().toPoint() - frameGeometry().topLeft();
                m_dragging = true;
                return true;
            }
            break;
        }
        case QEvent::MouseMove: {
            auto* me = static_cast<QMouseEvent*>(e);
            if (m_dragging && (me->buttons() & Qt::LeftButton)) {
                move(me->globalPosition().toPoint() - m_dragOffset);
                return true;
            }
            break;
        }
        case QEvent::MouseButtonRelease:
            m_dragging = false;
            break;
        case QEvent::MouseButtonDblClick:
            toggleMaximized();
            return true;
        default:
            break;
        }
    }
    return QDialog::eventFilter(obj, e);
}

void RadioBrowserDialog::search() {
    // Pencarian baru (tombol Search, Enter, atau pilih negara) selalu mulai dari halaman 1.
    m_currentPage = 1;
    fetchPage();
}

void RadioBrowserDialog::fetchPage() {
    ++m_generation;
    m_buffer.clear();
    m_resultsData.clear();
    m_seen.clear();
    m_failed = false;
    m_loading = true;
    m_hasNextPage = false;
    m_results->clear();
    m_rows.clear();
    m_logoRows.clear();
    m_status->setText(tr("Connecting to Radio Browser..."));
    m_progress->show();
    m_prevBtn->setEnabled(false);
    m_nextBtn->setEnabled(false);

    const QUrl endpoint(QStringLiteral("https://de1.api.radio-browser.info/json/stations/search"));
    QUrlQuery base;
    // Satu item ekstra dipakai hanya untuk mendeteksi availability halaman Next.
    base.addQueryItem(QStringLiteral("limit"), QString::number(kPageSize + 1));
    base.addQueryItem(QStringLiteral("offset"), QString::number((m_currentPage - 1) * kPageSize));
    base.addQueryItem(QStringLiteral("hidebroken"), QStringLiteral("true"));
    base.addQueryItem(QStringLiteral("order"), QStringLiteral("clickcount"));
    base.addQueryItem(QStringLiteral("reverse"), QStringLiteral("true"));
    if (!m_countryCode.isEmpty()) base.addQueryItem(QStringLiteral("countrycode"), m_countryCode);

    const QString text = m_search->text().trimmed();
    if (text.isEmpty()) {
        startRequest(endpoint, base);
        return;
    }
    // Cari nama stasiun dan genre (tag) secara paralel, lalu gabungkan hasil unik.
    QUrlQuery byName = base;
    byName.addQueryItem(QStringLiteral("name"), text);
    QUrlQuery byTag = base;
    byTag.addQueryItem(QStringLiteral("tag"), text);
    startRequest(endpoint, byName);
    startRequest(endpoint, byTag);
}

void RadioBrowserDialog::startRequest(const QUrl& endpoint, const QUrlQuery& query) {
    QUrl url = endpoint;
    url.setQuery(query);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("bMusic/1.0 (Radio Browser directory)"));
    QNetworkReply* reply = m_net->get(req);
    ++m_pending;
    const int generation = m_generation;
    QTimer::singleShot(kRequestTimeoutMs, reply, [reply]() { reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation]() {
        if (generation != m_generation) {  // hasil lama dibuang bila pengguna mengubah pencarian
            reply->deleteLater();
            --m_pending;  // tetap dikurangi agar penjumlahan antar-generasi seimbang
            return;
        }
        if (reply->error() == QNetworkReply::NoError) parseReplies(reply->readAll());
        else m_failed = true;
        reply->deleteLater();
        if (--m_pending == 0) finishSearch();
    });
}

void RadioBrowserDialog::parseReplies(const QByteArray& data) {
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isArray()) return;
    for (const QJsonValue& v : doc.array()) {
        const QJsonObject o = v.toObject();
        RadioStation s;
        s.name = o.value(QStringLiteral("name")).toString().trimmed();
        QString url = o.value(QStringLiteral("url_resolved")).toString().trimmed();
        if (url.isEmpty()) url = o.value(QStringLiteral("url")).toString().trimmed();
        if (s.name.isEmpty() || url.isEmpty() || m_seen.contains(url)) continue;
        m_seen.insert(url);

        s.id = radioStationId(s.name, url);
        s.streamUrl = url;
        s.country = o.value(QStringLiteral("countrycode")).toString().trimmed().toUpper();
        const QString countryName = o.value(QStringLiteral("country")).toString().trimmed();
        const QStringList tags = o.value(QStringLiteral("tags")).toString().split(QLatin1Char(','), Qt::SkipEmptyParts);
        s.genre = tags.isEmpty() ? QString() : tags.first().trimmed();
        s.codec = o.value(QStringLiteral("codec")).toString().trimmed().toUpper();
        s.bitrate = o.value(QStringLiteral("bitrate")).toInt();
        s.logoUrl = o.value(QStringLiteral("favicon")).toString().trimmed();
        if (s.logoUrl.isEmpty()) s.logoUrl = o.value(QStringLiteral("image")).toString().trimmed();
        s.region = (s.country.compare(QStringLiteral("ID"), Qt::CaseInsensitive) == 0)
                       ? tr("Indonesia") : tr("International");
        s.city = countryName.isEmpty() ? s.region : countryName;
        if (!s.genre.isEmpty()) s.city += QStringLiteral(" • ") + s.genre;
        s.builtin = false;
        m_buffer.append(Result{s, o.value(QStringLiteral("clickcount")).toInt()});
    }
}

void RadioBrowserDialog::finishSearch() {
    m_progress->hide();
    m_loading = false;
    std::sort(m_buffer.begin(), m_buffer.end(), [](const Result& a, const Result& b) { return a.clicks > b.clicks; });
    m_hasNextPage = m_buffer.size() > kPageSize;
    if (m_buffer.size() > kPageSize) m_buffer.resize(kPageSize);
    m_resultsData = m_buffer;
    populate();

    if (m_resultsData.isEmpty())
        m_status->setText(m_failed ? tr("Connection lost. Check network and try again.")
                                   : tr("No stations found."));
    updatePagination();
}

void RadioBrowserDialog::updatePagination() {
    if (!m_resultsData.isEmpty()) {
        const int start = (m_currentPage - 1) * kPageSize + 1;
        const int end = start + m_resultsData.size() - 1;
        m_status->setText(tr("Showing %1–%2 • Page %3").arg(start).arg(end).arg(m_currentPage));
    }
    m_prevBtn->setEnabled(!m_loading && m_currentPage > 1);
    m_nextBtn->setEnabled(!m_loading && m_hasNextPage);
}

void RadioBrowserDialog::populate() {
    m_results->clear();
    m_rows.clear();
    m_logoRows.clear();
    for (const Result& r : m_resultsData) addResultRow(r.station);
}

void RadioBrowserDialog::addResultRow(const RadioStation& station) {
    auto* item = new QListWidgetItem(m_results);
    item->setSizeHint(QSize(0, kRowHeight));

    const bool saved = m_savedUrls.contains(station.streamUrl);
    auto* row = new RadioResultRow(station, saved);
    row->onPreview = [this, station]() {
        m_playingUrl = station.streamUrl;
        updatePreviewButtons();
        emit previewRequested(station);
    };
    row->onSave = [this, row, station]() {
        if (m_savedUrls.contains(station.streamUrl)) return;
        m_savedUrls.insert(station.streamUrl);
        row->setSaved(true);
        emit stationSaved(station);
    };
    row->setPreviewing(!m_playingUrl.isEmpty() && station.streamUrl == m_playingUrl);

    m_results->setItemWidget(item, row);
    m_rows.append(row);
    attachLogo(row, station.logoUrl);
}

void RadioBrowserDialog::attachLogo(RadioResultRow* row, const QString& logoUrl) {
    if (logoUrl.isEmpty()) return;

    const QString path = RadioLogoCache::cachedPath(logoUrl);
    if (!path.isEmpty() && QFile::exists(path)) {
        const QImage image(path);
        if (!image.isNull()) {
            row->setLogo(image);
            return;
        }
    }

    m_logoRows.insert(logoUrl, row);
    m_logoCache->requestLogo(logoUrl);
}

void RadioBrowserDialog::updatePreviewButtons() {
    for (RadioResultRow* row : m_rows)
        row->setPreviewing(!m_playingUrl.isEmpty() && row->station().streamUrl == m_playingUrl);
}

void RadioBrowserDialog::filterCountryList(const QString& text) {
    const QString needle = text.trimmed();
    for (int i = 0; i < m_countryList->count(); ++i) {
        QListWidgetItem* item = m_countryList->item(i);
        item->setHidden(!needle.isEmpty() && !item->text().contains(needle, Qt::CaseInsensitive));
    }
}

void RadioBrowserDialog::rebuildCountryList(const QVector<CountryOption>& options) {
    // All Countries dan Indonesia selalu di atas; sisanya urut abjad A-Z.
    QVector<CountryOption> sorted = options;
    std::sort(sorted.begin(), sorted.end(), [](const CountryOption& a, const CountryOption& b) {
        return QString::localeAwareCompare(a.name.toLower(), b.name.toLower()) < 0;
    });

    QSet<QString> seenCodes;
    QVector<CountryOption> unique;
    unique.reserve(sorted.size());
    for (const CountryOption& option : sorted) {
        const QString code = option.code.trimmed().toUpper();
        const QString name = option.name.trimmed();
        if (name.isEmpty() || code.size() != 2 || code == QStringLiteral("INT")) continue;
        if (name.compare(QStringLiteral("International"), Qt::CaseInsensitive) == 0) continue;
        if (code == QStringLiteral("ID")) continue;  // sudah disematkan di posisi kedua
        if (seenCodes.contains(code)) continue;
        seenCodes.insert(code);
        unique.append(CountryOption{name, code});
    }

    const QString selectedCode = m_countryCode;
    bool selectionLost = false;
    {
        QSignalBlocker blocker(m_countryList);
        m_countryList->clear();

        auto* all = new QListWidgetItem(countryFlagIcon(QString()), tr("All Countries"), m_countryList);
        all->setData(Qt::UserRole, QString());
        all->setSizeHint(QSize(0, 30));

        auto* indonesia = new QListWidgetItem(countryFlagIcon(QStringLiteral("ID")), tr("Indonesia"), m_countryList);
        indonesia->setData(Qt::UserRole, QStringLiteral("ID"));
        indonesia->setSizeHint(QSize(0, 30));

        for (const CountryOption& option : unique) {
            auto* item = new QListWidgetItem(countryFlagIcon(option.code), option.name, m_countryList);
            item->setData(Qt::UserRole, option.code);
            item->setSizeHint(QSize(0, 30));
        }

        int row = 0;
        if (!selectedCode.isEmpty()) {
            for (int i = 0; i < m_countryList->count(); ++i) {
                if (m_countryList->item(i)->data(Qt::UserRole).toString() == selectedCode) {
                    row = i;
                    break;
                }
            }
        }
        m_countryList->setCurrentRow(row);
        if (row == 0 && !selectedCode.isEmpty()) {
            m_countryCode.clear();
            selectionLost = true;
        }
    }
    filterCountryList(m_countrySearch->text());
    if (selectionLost) search();
}

void RadioBrowserDialog::loadCountries() {
    const QUrl endpoint(QStringLiteral("https://de1.api.radio-browser.info/json/countries"));
    QNetworkRequest req(endpoint);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("bMusic/1.0 (Radio Browser directory)"));
    QNetworkReply* reply = m_net->get(req);
    QTimer::singleShot(kCountryTimeoutMs, reply, [reply]() { reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        if (reply->error() != QNetworkReply::NoError) {
            reply->deleteLater();
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        reply->deleteLater();
        if (!doc.isArray()) return;

        // Hanya kode negara yang dikenal; wilayah/dependensi seperti Ascension
        // atau Antarctica dari endpoint tidak dimasukkan sebagai negara.
        QSet<QString> recognizedCodes;
        for (const CountrySeed& seed : kCountrySeeds)
            recognizedCodes.insert(QString::fromLatin1(seed.code).toUpper());

        QHash<QString, QString> apiNames;
        for (const QJsonValue& value : doc.array()) {
            const QJsonObject o = value.toObject();
            const QString name = o.value(QStringLiteral("name")).toString().trimmed();
            const QString code = o.value(QStringLiteral("iso_3166_1")).toString().trimmed().toUpper();
            const int stations = o.value(QStringLiteral("stationcount")).toInt();
            if (stations <= 0 || name.isEmpty() || code.size() != 2) continue;
            if (!recognizedCodes.contains(code)) continue;
            if (name.compare(QStringLiteral("International"), Qt::CaseInsensitive) == 0) continue;
            apiNames.insert(code, name);
        }
        if (apiNames.isEmpty()) return;

        QVector<CountryOption> loaded;
        loaded.reserve(apiNames.size());
        for (auto it = apiNames.constBegin(); it != apiNames.constEnd(); ++it)
            loaded.append(CountryOption{it.value(), it.key()});

        rebuildCountryList(loaded);
    });
}
