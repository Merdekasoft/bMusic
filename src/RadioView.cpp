#include "RadioView.h"

#include "RadioBrowserDialog.h"
#include "RadioLogoCache.h"
#include "Theme.h"
#include "Widgets.h"

#include <QAbstractItemModel>
#include <QAction>
#include <QActionGroup>
#include <QClipboard>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QCryptographicHash>
#include <QCursor>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QDir>
#include <QEvent>
#include <QShowEvent>
#include <QHideEvent>
#include <QImage>
#include <QFile>
#include <QFileDialog>
#include <QFont>
#include <QFontMetrics>
#include <QFormLayout>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSaveFile>
#include <QScrollArea>
#include <QSet>
#include <QThreadPool>
#include <QtConcurrent/QtConcurrent>
#include <QPixmapCache>
#include <QElapsedTimer>
#include <QStandardPaths>
#include <QSettings>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QStackedLayout>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QtMath>

namespace {

constexpr int kCardPadding = 8;
constexpr int kTextGap = 8;
constexpr int kStarSize = 20;

QString thumbCachePath(const QString& url, QSize size, qreal dpr) {
    const QString dir = QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation))
                            .filePath(QStringLiteral("radio_thumbs"));
    QDir().mkpath(dir);
    const QByteArray seed = url.toUtf8() + '@' + QByteArray::number(size.width()) + 'x'
                            + QByteArray::number(size.height()) + '@' + QByteArray::number(dpr, 'f', 2);
    const QByteArray hash = QCryptographicHash::hash(seed, QCryptographicHash::Md5).toHex();
    return QDir(dir).filePath(QString::fromLatin1(hash) + QStringLiteral(".png"));
}

// Bangun thumbnail final (sudah rounded) di background thread. Mengembalikan QImage.
QImage buildThumb(const QString& url, QSize size, qreal dpr) {
    const QString cp = thumbCachePath(url, size, dpr);
    QImage cached(cp);
    if (!cached.isNull()) return cached;
    const QImage img(RadioLogoCache::cachedPath(url));
    if (img.isNull()) return QImage();
    const int pxW = qCeil(size.width() * dpr);
    const int pxH = qCeil(size.height() * dpr);
    QImage scaled = img.scaled(pxW, pxH, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QImage out(pxW, pxH, QImage::Format_ARGB32);
    out.fill(Qt::transparent);
    {
        QPainter p(&out);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        QPainterPath path;
        path.addRoundedRect(QRectF(0, 0, pxW, pxH), RadioUi::kCardRadius * dpr, RadioUi::kCardRadius * dpr);
        p.setClipPath(path);
        const QRect crop((scaled.width() - pxW) / 2, (scaled.height() - pxH) / 2, pxW, pxH);
        p.drawImage(QRect(0, 0, pxW, pxH), scaled, crop);
        p.setClipping(false);
        p.setPen(QPen(QColor(0, 0, 0, 22), qMax(1.0, dpr)));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(0.5 * dpr, 0.5 * dpr, pxW - dpr, pxH - dpr),
                          RadioUi::kCardRadius * dpr, RadioUi::kCardRadius * dpr);
    }
    QSaveFile sf(cp);
    if (sf.open(QIODevice::WriteOnly)) {
        out.save(&sf, "PNG");
        sf.commit();
    }
    return out;
}

QPixmap radioFallback(int size) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(QColor(0xE7, 0xEC, 0xF3));
    p.setPen(QPen(QColor(0xD0, 0xD7, 0xDE), 1));
    p.drawRoundedRect(QRectF(0.5, 0.5, size - 1, size - 1), RadioUi::kCardRadius, RadioUi::kCardRadius);
    p.setPen(QPen(QColor(0x6B, 0x7C, 0x93), size * 0.045, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    const QPointF c(size * 0.5, size * 0.58);
    p.drawEllipse(c, size * 0.07, size * 0.07);
    p.drawArc(QRectF(c.x() - size * 0.16, c.y() - size * 0.16, size * 0.32, size * 0.32), 35 * 16, 110 * 16);
    p.drawArc(QRectF(c.x() - size * 0.27, c.y() - size * 0.27, size * 0.54, size * 0.54), 35 * 16, 110 * 16);
    p.drawLine(QPointF(c.x(), c.y() - size * 0.07), QPointF(c.x() + size * 0.22, c.y() - size * 0.30));
    return pm;
}

QPainterPath starPath(const QRectF& r) {
    QPainterPath path;
    const QPointF c = r.center();
    const qreal outer = qMin(r.width(), r.height()) / 2.0;
    const qreal inner = outer * 0.46;
    for (int i = 0; i < 10; ++i) {
        const qreal angle = -M_PI_2 + i * M_PI / 5.0;
        const qreal radius = (i % 2 == 0) ? outer : inner;
        const QPointF pt(c.x() + radius * qCos(angle), c.y() + radius * qSin(angle));
        if (i == 0) path.moveTo(pt);
        else path.lineTo(pt);
    }
    path.closeSubpath();
    return path;
}

QPixmap clockIcon(int size) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(0x37, 0x41, 0x51), qMax(1.5, size * 0.09), Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QRectF(1.5, 1.5, size - 3.0, size - 3.0));
    const QPointF c(size / 2.0, size / 2.0);
    p.drawLine(c, QPointF(c.x(), c.y() - size * 0.22));
    p.drawLine(c, QPointF(c.x() + size * 0.16, c.y() + size * 0.06));
    return pm;
}

}  // namespace

QString radioStationId(const QString& name, const QString& streamUrl) {
    const QByteArray seed = (name + streamUrl).toUtf8();
    return QString::fromLatin1(QCryptographicHash::hash(seed, QCryptographicHash::Sha1).toHex().left(12));
}

// ============================================================== RadioListModel

RadioListModel::RadioListModel(QObject* parent) : QAbstractListModel(parent) {
    load();
}

QVector<RadioStation> RadioListModel::defaultStations() {
    QVector<RadioStation> s;
    auto add = [&](const QString& name, const QString& city, const QString& region, const QString& url, const QString& logo = QString()) {
        RadioStation r;
        r.id = radioStationId(name, url);
        r.name = name;
        r.city = city;
        r.region = region;
        r.streamUrl = url;
        r.logoUrl = logo;
        r.builtin = true;
        s.append(r);
    };
    add(QStringLiteral("Urban Radio"), QStringLiteral("Urban"), QStringLiteral("Indonesia"),
        QStringLiteral("https://a1.siar.us/listen/urbanradio/stream"),
        QStringLiteral("https://images-v2.noiceid.cc/catalog/300x300/content-1699345985897.webp"));
    add(QStringLiteral("Paramuda Radio Bandung"), QStringLiteral("Bandung • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://i.klikhost.com/8332/;"),
        QStringLiteral("https://images-v2.noiceid.cc/catalog/300x300/content-1718357183285.webp"));
    add(QStringLiteral("Jeje Radio 105.1 FM"), QStringLiteral("Jakarta • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://i.klikhost.com:8026/stream"),
        QStringLiteral("https://images-v2.noiceid.cc/catalog/300x300/content-1733725181452.webp"));
    add(QStringLiteral("Radio Gen 98.7 FM"), QStringLiteral("Jakarta • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://wz.mari.co.id:1936/noice_genfm/genfm/playlist.m3u8"),
        QStringLiteral("https://images.noiceid.cc/catalog/content-1614529848190.jpg"));
    add(QStringLiteral("UNISI Radio 104.5 FM"), QStringLiteral("Yogyakarta • Urban"), QStringLiteral("Indonesia"),
        QStringLiteral("https://studio1.indostreamers.com:8002/stream"),
        QStringLiteral("https://images.noiceid.cc/catalog/content-1657884368432"));
    add(QStringLiteral("Most Radio 105.8 FM"), QStringLiteral("Jakarta • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://wz.mari.co.id:1936/noice_mostfm/mostfm/playlist.m3u8"),
        QStringLiteral("https://images-v2.noiceid.cc/catalog/300x300/content-1725008389287.webp"));
    add(QStringLiteral("Radio Jiz 89.5 FM"), QStringLiteral("Jakarta • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://pu.klikhost.com/proxy/jizfm/stream"),
        QStringLiteral("https://images.noiceid.cc/catalog/content-1646376201322"));
    add(QStringLiteral("Telstar FM"), QStringLiteral("Surabaya • Hits"), QStringLiteral("Indonesia"),
        QStringLiteral("https://stream-eu-nc.arenastreaming.com:5101/stream"),
        QStringLiteral("https://images.noiceid.cc/catalog/content-1658291986798"));
    add(QStringLiteral("PRFM 107.5 FM"), QStringLiteral("Bandung • News"), QStringLiteral("Indonesia"),
        QStringLiteral("https://sx.alhastream.com:8280/prfm"),
        QStringLiteral("https://images-v2.noiceid.cc/catalog/300x300/content-1708941620840.webp"));
    add(QStringLiteral("Radio Suara Surabaya 100 FM"), QStringLiteral("Surabaya • Hits"), QStringLiteral("Indonesia"),
        QStringLiteral("https://c5.siar.us/proxy/ssfm/stream"),
        QStringLiteral("https://images.noiceid.cc/catalog/content-1628606424259.jpg"));
    add(QStringLiteral("Radio Mustang 88.0 FM (Jakarta)"), QStringLiteral("Jakarta • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://wz.mari.co.id:1936/noice_mustangfm/mustangfm/playlist.m3u8"),
        QStringLiteral("https://images.noiceid.cc/catalog/content-1614529793044.jpg"));
    add(QStringLiteral("MGTRadio"), QStringLiteral("Bandung • Hits"), QStringLiteral("Indonesia"),
        QStringLiteral("https://s1.gntr.net/listen/mgtradio/mgtradio"),
        QStringLiteral("https://images-v2.noiceid.cc/catalog/300x300/content-1758512401958.webp"));
    add(QStringLiteral("Noice Radio"), QStringLiteral("Jakarta • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://noice-radio-uat.noice.id/hls/premium/live.m3u8"),
        QStringLiteral("https://images-v2.noiceid.cc/catalog/300x300/content-1793778049966.webp"));
    add(QStringLiteral("Radio Kis 95.1 FM"), QStringLiteral("Jakarta • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://ic2.mari.co.id:8443/kisfm"),
        QStringLiteral("https://images-v2.noiceid.cc/catalog/300x300/content-1792465437510.webp"));
    add(QStringLiteral("Radio Cakra 90.5 FM Bandung"), QStringLiteral("Bandung • Hits"), QStringLiteral("Indonesia"),
        QStringLiteral("https://stream.rcs.revma.com/chuzgcqd6k3vv"),
        QStringLiteral("https://images.noiceid.cc/catalog/300x300/content-1636106414484.jpg"));
    add(QStringLiteral("Ardan Radio 105.9 FM"), QStringLiteral("Bandung • Hits"), QStringLiteral("Indonesia"),
        QStringLiteral("https://stream.rcs.revma.com/ugpyzu9n5k3vv"),
        QStringLiteral("https://images.noiceid.cc/catalog/300x300/content-1634888608805.png"));
    add(QStringLiteral("BBC World Service"), QStringLiteral("UK • News"), QStringLiteral("International"),
        QStringLiteral("https://open.live.bbc.co.uk/mediaselector/6/redir/version/2.0/mediaset/audio-syndication-low/transferformat/hls/proto/https/vpid/bbc_world_service_news_internet"),
        QStringLiteral("https://images-v2.noiceid.cc/catalog/300x300/content-1790833785951.webp"));
    add(QStringLiteral("Radio Jak 101 FM"), QStringLiteral("Jakarta • Hits"), QStringLiteral("Indonesia"),
        QStringLiteral("https://ic2.mari.co.id:8443/jakfm"),
        QStringLiteral("https://images.noiceid.cc/catalog/content-1614529857498.jpg"));
    add(QStringLiteral("KLCBS Bandung"), QStringLiteral("Bandung • Islamic"), QStringLiteral("Indonesia"),
        QStringLiteral("https://streaming.klcbsofficial.com/listen/klcbs/klcbs"),
        QStringLiteral("https://images-v2.noiceid.cc/catalog/300x300/content-1741595177171.webp"));
    add(QStringLiteral("Dahlia 101.5 FM"), QStringLiteral("Bandung • Dangdut"), QStringLiteral("Indonesia"),
        QStringLiteral("https://svara-stream.radioddns.net/bandung_dahliafm"),
        QStringLiteral("https://images.noiceid.cc/catalog/content-1665389798221"));
    add(QStringLiteral("Iswara Jakarta"), QStringLiteral("Jakarta • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://stream.radiojar.com/4ywdgup3bnzuv"),
        QStringLiteral("https://assets-static.iswaranetwork.com/2025/03/PLAYER-ISWARA-2025-COVER.jpg"));
    add(QStringLiteral("MQFM Bandung"), QStringLiteral("Bandung • Islamic"), QStringLiteral("Indonesia"),
        QStringLiteral("http://mqfmstreaming.kamil.web.id:8200/"),
        QStringLiteral("https://static.mytuner.mobi/media/tvos_radios/9nLgkFArUM.jpg"));
    add(QStringLiteral("Delta 99.1 FM"), QStringLiteral("Jakarta • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://stream.rcs.revma.com/shvxysh26mpwv"),
        QStringLiteral("https://images.noiceid.cc/catalog/content-1692789803987"));
    add(QStringLiteral("VOKS Radio Surabaya 87.7 FM"), QStringLiteral("Surabaya • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://svara-stream.radioddns.net/voks_surabaya"),
        QStringLiteral("https://images-v2.noiceid.cc/catalog/300x300/content-1732167702464.webp"));
    add(QStringLiteral("Prambors FM Indonesia"), QStringLiteral("Indonesia • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://stream.rcs.revma.com/h77wwp48kxcwv"),
        QStringLiteral("https://www.pramborsfm.com/logo.png"));
    add(QStringLiteral("Radio Hot 93.2 FM"), QStringLiteral("Jakarta • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://wz.mari.co.id:1936/noice_hotfm/hotfm/playlist.m3u8"),
        QStringLiteral("https://images.noiceid.cc/catalog/content-1614529815902.jpg"));
    add(QStringLiteral("B Radio 95.6 FM (Bandung)"), QStringLiteral("Bandung • Hits"), QStringLiteral("Indonesia"),
        QStringLiteral("https://stream.rcs.revma.com/9yp8b9pd6k3vv"),
        QStringLiteral("https://images.noiceid.cc/catalog/content-1636100876185.png"));
    add(QStringLiteral("Radio Venus Makassar 97.6 FM"), QStringLiteral("Makassar • Hits"), QStringLiteral("Indonesia"),
        QStringLiteral("https://stream.zeno.fm/3wiuocujuobtv?1727167026338"),
        QStringLiteral("https://images.noiceid.cc/catalog/content-1631162636026.png"));
    add(QStringLiteral("Radio IMI"), QStringLiteral("Jakarta • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://a4.asurahosting.com:7070/radio.mp3"),
        QStringLiteral("https://images.noiceid.cc/catalog/content-1692816022914"));
    add(QStringLiteral("Radio Geronimo 106.1 FM"), QStringLiteral("Bandung • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://ig.idstreamer.com:8090//live"),
        QStringLiteral("https://images.noiceid.cc/catalog/content-1625051342813.jpg"));
    add(QStringLiteral("Retjo Buntung 99.4 FM Yogya"), QStringLiteral("Yogyakarta • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://ssg.streamingmurah.com:9940/stream"),
        QStringLiteral("https://images.noiceid.cc/catalog/content-1662362754125"));
    add(QStringLiteral("Voks Radio Jogja 105.3 FM"), QStringLiteral("Yogyakarta • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://svara-stream.radioddns.net/yogyakarta_voksradio"),
        QStringLiteral("https://images.noiceid.cc/catalog/content-1665646151940"));
    add(QStringLiteral("Radio Gajahmada FM 102.4"), QStringLiteral("Bandung • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://server.radioimeldafm.co.id/listen/gajahmadafm/gajahmadafm"),
        QStringLiteral("https://images.noiceid.cc/catalog/content-1684294234431"));
    add(QStringLiteral("KUTA Radio 106FM"), QStringLiteral("Bali • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://a7.siar.us/listen/radiokutafm/stream"),
        QStringLiteral("https://images-v2.noiceid.cc/catalog/300x300/content-1729756078020.webp"));
    add(QStringLiteral("PTPN Radio Solo 99.60 FM"), QStringLiteral("Surakarta • Pop"), QStringLiteral("Indonesia"),
        QStringLiteral("https://ssg.streamingmurah.com:8040/stream"),
        QStringLiteral("https://images.noiceid.cc/catalog/content-1634014734056.png"));
    return s;
}

QString RadioListModel::legacyStoragePath() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return QDir(dir).filePath(QStringLiteral("radio-stations.json"));
}

QString RadioListModel::storagePath() const {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return QDir(dir).filePath(QStringLiteral("radio_stations.json"));
}

void RadioListModel::load() {
    m_all = defaultStations();

    QFile f(storagePath());
    if (!f.exists()) f.setFileName(legacyStoragePath());  // migrasi dari nama lama Tahap 1

    QSet<QString> favoriteIds;
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        const QJsonObject root = doc.object();
        for (const QJsonValue& v : root.value(QStringLiteral("favorites")).toArray()) {
            const QString id = v.toString().trimmed();
            if (!id.isEmpty()) favoriteIds.insert(id);
        }
        for (const QJsonValue& v : root.value(QStringLiteral("stations")).toArray()) {
            const QJsonObject o = v.toObject();
            RadioStation r;
            r.name = o.value(QStringLiteral("name")).toString().trimmed();
            r.city = o.value(QStringLiteral("city")).toString().trimmed();
            r.streamUrl = o.value(QStringLiteral("streamUrl")).toString().trimmed();
            r.logoUrl = o.value(QStringLiteral("logoUrl")).toString().trimmed();
            r.country = o.value(QStringLiteral("country")).toString().trimmed().toUpper();
            r.genre = o.value(QStringLiteral("genre")).toString().trimmed();
            r.codec = o.value(QStringLiteral("codec")).toString().trimmed().toUpper();
            r.bitrate = o.value(QStringLiteral("bitrate")).toInt();
            const QString savedRegion = o.value(QStringLiteral("region")).toString().trimmed();
            const bool isIndonesia = r.country.compare(QStringLiteral("ID"), Qt::CaseInsensitive) == 0;
            r.region = savedRegion.isEmpty() ? (r.country.isEmpty() || isIndonesia ? tr("Indonesia") : tr("International"))
                                            : savedRegion;
            r.builtin = false;
            if (r.name.isEmpty() || r.streamUrl.isEmpty()) continue;
            r.id = radioStationId(r.name, r.streamUrl);
            bool exists = false;
            for (const RadioStation& e : m_all) if (e.streamUrl == r.streamUrl || e.id == r.id) { exists = true; break; }
            if (!exists) m_all.append(r);
        }
    }
    for (RadioStation& s : m_all) s.favorite = favoriteIds.contains(s.id);
    rebuild();
}

void RadioListModel::save() const {
    QJsonArray arr;
    for (const RadioStation& s : m_all) {
        if (s.builtin) continue;
        QJsonObject o;
        o.insert(QStringLiteral("id"), s.id);
        o.insert(QStringLiteral("name"), s.name);
        o.insert(QStringLiteral("city"), s.city);
        o.insert(QStringLiteral("region"), s.region);
        o.insert(QStringLiteral("streamUrl"), s.streamUrl);
        o.insert(QStringLiteral("logoUrl"), s.logoUrl);
        o.insert(QStringLiteral("country"), s.country);
        o.insert(QStringLiteral("genre"), s.genre);
        o.insert(QStringLiteral("codec"), s.codec);
        o.insert(QStringLiteral("bitrate"), s.bitrate);
        arr.append(o);
    }
    QJsonArray favorites;
    for (const RadioStation& s : m_all) if (s.favorite) favorites.append(s.id);

    QSaveFile f(storagePath());
    if (f.open(QIODevice::WriteOnly)) {
        QJsonObject root;
        root.insert(QStringLiteral("stations"), arr);
        root.insert(QStringLiteral("favorites"), favorites);
        f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        f.commit();
    }
}

int RadioListModel::rowCount(const QModelIndex& parent) const { return parent.isValid() ? 0 : m_filtered.size(); }

QVariant RadioListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_filtered.size()) return {};
    const RadioStation& s = m_filtered.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole: return s.name;
    case CityRole: return s.city;
    case RegionRole: return s.region;
    case StreamUrlRole: return s.streamUrl;
    case LogoUrlRole: return s.logoUrl;
    case SubtitleRole: return s.city.isEmpty() ? s.region : s.city;
    case FavoriteRole: return s.favorite;
    default: return {};
    }
}

QStringList RadioListModel::builtinIds() const {
    QStringList ids;
    for (const RadioStation& s : m_all) if (s.builtin) ids.append(s.id);
    return ids;
}

bool RadioListModel::isCustom(int row) const {
    const int ai = allIndexForRow(row);
    return ai >= 0 && !m_all.at(ai).builtin;
}

QStringList RadioListModel::logoUrls() const {
    QStringList urls;
    for (const RadioStation& s : m_all) {
        if (!s.logoUrl.isEmpty() && !urls.contains(s.logoUrl)) urls.append(s.logoUrl);
    }
    return urls;
}

int RadioListModel::allIndexForRow(int row) const {
    if (row < 0 || row >= m_filtered.size()) return -1;
    const QString id = m_filtered.at(row).id;
    for (int i = 0; i < m_all.size(); ++i) if (m_all.at(i).id == id) return i;
    return -1;
}

bool RadioListModel::matches(const RadioStation& s) const {
    if (m_filter == Filter::Favorites && !s.favorite) return false;
    if (m_filter == Filter::Indonesia && s.region.compare(QStringLiteral("Indonesia"), Qt::CaseInsensitive) != 0)
        return false;
    if (m_filter == Filter::Foreign && s.region.compare(QStringLiteral("International"), Qt::CaseInsensitive) != 0)
        return false;
    if (m_searchText.isEmpty()) return true;
    return s.name.contains(m_searchText, Qt::CaseInsensitive) ||
           s.city.contains(m_searchText, Qt::CaseInsensitive) ||
           s.region.contains(m_searchText, Qt::CaseInsensitive);
}

void RadioListModel::rebuild() {
    beginResetModel();
    m_filtered.clear();
    for (const RadioStation& s : m_all) if (matches(s)) m_filtered.append(s);
    endResetModel();
    emit changed();
}

void RadioListModel::setFilter(Filter filter) {
    if (m_filter == filter) return;
    m_filter = filter;
    rebuild();
}

void RadioListModel::setSearchText(const QString& text) {
    if (m_searchText == text) return;
    m_searchText = text;
    rebuild();
}

void RadioListModel::addCustomStation(const RadioStation& station) {
    RadioStation s = station;
    s.builtin = false;
    s.id = radioStationId(s.name, s.streamUrl);
    for (const RadioStation& e : m_all) if (e.streamUrl == s.streamUrl) return;
    m_all.append(s);
    save();
    rebuild();
}

bool RadioListModel::stationById(const QString& id, RadioStation* out) const {
    if (id.isEmpty()) return false;
    for (const RadioStation& s : m_all) {
        if (s.id == id) {
            if (out) *out = s;
            return true;
        }
    }
    return false;
}

int RadioListModel::importStations(const QVector<RadioStation>& incoming, const QSet<QString>& favoriteIds) {
    QSet<QString> existingUrls;
    for (const RadioStation& s : m_all) existingUrls.insert(s.streamUrl);

    int added = 0;
    for (RadioStation s : incoming) {
        if (s.name.isEmpty() || s.streamUrl.isEmpty()) continue;
        if (existingUrls.contains(s.streamUrl)) continue;  // tanpa duplikasi URL stream
        s.builtin = false;
        s.id = radioStationId(s.name, s.streamUrl);
        if (s.region.isEmpty())
            s.region = (s.country.isEmpty() || s.country.compare(QStringLiteral("ID"), Qt::CaseInsensitive) == 0)
                           ? tr("Indonesia")
                           : tr("International");
        if (favoriteIds.contains(s.id)) s.favorite = true;
        m_all.append(s);
        existingUrls.insert(s.streamUrl);
        ++added;
    }
    if (added > 0) {
        save();
        rebuild();
    }
    return added;
}

void RadioListModel::updateCustomStation(int row, const RadioStation& station) {
    const int ai = allIndexForRow(row);
    if (ai < 0 || m_all.at(ai).builtin) return;
    RadioStation s = station;
    s.id = m_all.at(ai).id;  // id Dipertahankan agar status favorit tidak hilang
    s.builtin = false;
    s.favorite = m_all.at(ai).favorite;
    m_all[ai] = s;
    save();
    rebuild();
}

void RadioListModel::removeStation(int row) {
    const int ai = allIndexForRow(row);
    if (ai < 0 || m_all.at(ai).builtin) return;
    m_all.removeAt(ai);
    save();
    rebuild();
}

void RadioListModel::toggleFavorite(int row) {
    const int ai = allIndexForRow(row);
    if (ai < 0) return;
    m_all[ai].favorite = !m_all.at(ai).favorite;
    save();
    rebuild();
}

// ============================================================== RadioCardDelegate

RadioCardDelegate::RadioCardDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

QRect RadioCardDelegate::coverRect(const QRect& cell) {
    const int x = cell.x() + (cell.width() - RadioUi::kCoverSize) / 2;
    return QRect(x, cell.y() + kCardPadding, RadioUi::kCoverSize, RadioUi::kCoverSize);
}

QRect RadioCardDelegate::playButtonRect(const QRect& cover) {
    QRect b(0, 0, 28, 28);
    b.moveCenter(QPoint(cover.right() - 10, cover.bottom() - 10));
    return b;
}

QRect RadioCardDelegate::favoriteRect(const QRect& cover) {
    return QRect(cover.right() - kStarSize - 3, cover.top() + 3, kStarSize, kStarSize);
}

QSize RadioCardDelegate::sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const {
    return QSize(RadioUi::kCardWidth, RadioUi::kCardHeight);
}

void RadioCardDelegate::setHovered(const QModelIndex& index) { m_hovered = index; }

void RadioCardDelegate::setActive(const QString& streamUrl, bool playing, bool buffering) {
    m_activeUrl = streamUrl;
    m_playing = playing;
    m_buffering = buffering;
}

void RadioCardDelegate::setLogos(const QHash<QString, QImage>* logos) { m_logos = logos; }

void RadioCardDelegate::advanceAnimation() { m_phase += 0.35; }

void RadioCardDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const {
    if (!index.isValid()) return;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    const bool hovered = QModelIndex(m_hovered) == index;
    const bool selected = option.state & QStyle::State_Selected;
    if (hovered || selected) {
        QRect bg = option.rect.adjusted(2, 2, -2, -2);
        painter->setPen(QPen(QColor(0xC8, 0xD9, 0xF5), 1));
        painter->setBrush(hovered ? QColor(0xEA, 0xF2, 0xFD) : QColor(0xDE, 0xEA, 0xFA));
        painter->drawRoundedRect(bg, 8.0, 8.0);
    }

    const QRect cover = coverRect(option.rect);
    const QString logoUrl = index.data(RadioListModel::LogoUrlRole).toString();
    QPixmap pm;
    if (!logoUrl.isEmpty() && m_thumbs) {
        auto it = m_thumbs->constFind(logoUrl);
        if (it != m_thumbs->constEnd() && !it->isNull()) {
            const QString key = QStringLiteral("radio_thumb_") + logoUrl;
            QPixmap cachedPm;
            if (QPixmapCache::find(key, &cachedPm)) {
                pm = cachedPm;
            } else {
                pm = QPixmap::fromImage(it.value());
                QPixmapCache::insert(key, pm);
            }
        }
    }
    if (pm.isNull()) {
        // Placeholder ringan: kotak rounded abu lembut + ikon radio sederhana.
        painter->setPen(QPen(QColor(0xD0, 0xD7, 0xDE), 1));
        painter->setBrush(QColor(0xE7, 0xEC, 0xF3));
        painter->drawRoundedRect(QRectF(cover), RadioUi::kCardRadius, RadioUi::kCardRadius);
        const QPointF c = cover.center();
        painter->setPen(QPen(QColor(0x6B, 0x7C, 0x93), 1.4, Qt::SolidLine, Qt::RoundCap));
        painter->setBrush(Qt::NoBrush);
        painter->drawEllipse(c, 2.0, 2.0);
        painter->drawArc(QRectF(c.x() - 9, c.y() - 9, 18, 18), 35 * 16, 110 * 16);
        painter->drawArc(QRectF(c.x() - 14, c.y() - 14, 28, 28), 35 * 16, 110 * 16);
    } else {
        painter->drawPixmap(cover, pm);
    }

    const bool active = !m_activeUrl.isEmpty() && m_activeUrl == index.data(RadioListModel::StreamUrlRole).toString();
    if (active) {
        painter->setPen(QPen(Theme::kAccent, 2));
        painter->setBrush(Qt::NoBrush);
        painter->drawRoundedRect(QRectF(cover).adjusted(1, 1, -1, -1), RadioUi::kCardRadius, RadioUi::kCardRadius);

        const QRect pill(cover.left() + 6, cover.bottom() - 32, 26, 26);
        painter->setPen(QPen(QColor(255, 255, 255, 35), 0.75));
        painter->setBrush(QColor(25, 25, 25, 175));
        painter->drawRoundedRect(pill, 7, 7);
        {
            // Identik dengan equalizer LCD: 4 batang, lebar 2.5, jarak 2.0, state bersama.
            const qreal barW = 2.5, gap = 2.0;
            const qreal total = 4 * barW + 3 * gap;
            const qreal baseY = pill.bottom() - 5.0;      // padding bawah 5px, rata bawah
            const qreal maxH = qMax<qreal>(6.0, pill.height() - 10.0);
            const qreal* levels = eqLevels();
            painter->setBrush(QColor(0xFF, 0xFF, 0xFF));
            for (int i = 0; i < 4; ++i) {
                const qreal lv = m_playing ? levels[i] : 0.2;
                const qreal h = 3.0 + (maxH - 3.0) * lv;
                const qreal x = pill.left() + (pill.width() - total) / 2.0 + i * (barW + gap);
                painter->drawRoundedRect(QRectF(x, baseY - h, barW, h), 1.25, 1.25);
            }
        }
    }

    const bool favorite = index.data(RadioListModel::FavoriteRole).toBool();
    if (favorite || hovered) {
        const QRect star = favoriteRect(cover);
        const QRectF starInner = QRectF(star).adjusted(2, 2, -2, -2);
        if (favorite) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(0xF5, 0xB4, 0x1E));
        } else {
            // Belum favorit: hanya muncul transparan saat kartu di-hover.
            painter->setPen(QPen(QColor(0x55, 0x55, 0x55, 150), 1));
            painter->setBrush(QColor(0xFF, 0xFF, 0xFF, 150));
        }
        painter->drawPath(starPath(starInner));
    }

    QFont font = option.font;
    font.setPixelSize(13); font.setBold(true); painter->setFont(font); painter->setPen(QColor(0x26, 0x26, 0x26));
    const QRect title(cover.left(), cover.bottom() + kTextGap, cover.width(), 18);
    painter->drawText(title, Qt::AlignLeft | Qt::AlignVCenter,
                      QFontMetrics(font).elidedText(index.data(RadioListModel::NameRole).toString(), Qt::ElideRight, title.width()));
    font.setPixelSize(11); font.setBold(false); painter->setFont(font); painter->setPen(QColor(0x70, 0x78, 0x84));
    const QRect sub(title.left(), title.bottom() + 2, title.width(), 16);
    painter->drawText(sub, Qt::AlignLeft | Qt::AlignVCenter,
                      QFontMetrics(font).elidedText(index.data(RadioListModel::SubtitleRole).toString(), Qt::ElideRight, sub.width()));

    if (hovered) {
        const QRect button = playButtonRect(cover);
        painter->setPen(QPen(QColor(0xD0, 0xD7, 0xDE), 1));
        painter->setBrush(QColor(0xFF, 0xFF, 0xFF));
        painter->drawEllipse(button);
        QPainterPath triangle;
        const QPointF c = QRectF(button).center();
        triangle.moveTo(c.x() - 3.5, c.y() - 5.0); triangle.lineTo(c.x() + 5.0, c.y()); triangle.lineTo(c.x() - 3.5, c.y() + 5.0); triangle.closeSubpath();
        painter->setPen(Qt::NoPen); painter->setBrush(Theme::kAccent); painter->drawPath(triangle);
    }
    painter->restore();
}

// ============================================================== RadioCardView

void RadioCardView::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton) {
        const QModelIndex idx = indexAt(e->position().toPoint());
        if (idx.isValid()) {
            const QRect cover = RadioCardDelegate::coverRect(visualRect(idx));
            if (RadioCardDelegate::favoriteRect(cover).contains(e->position().toPoint())) {
                emit favoriteClicked(idx);
                e->accept();
                return;
            }
            if (RadioCardDelegate::playButtonRect(cover).contains(e->position().toPoint())) {
                emit playClicked(idx);
                e->accept();
                return;
            }
        }
    }
    QListView::mousePressEvent(e);
}

void RadioCardView::contextMenuEvent(QContextMenuEvent* e) {
    const QModelIndex idx = indexAt(e->pos());
    if (idx.isValid()) {
        setCurrentIndex(idx);
        emit contextMenuRequested(idx, viewport()->mapToGlobal(e->pos()));
        e->accept();
        return;
    }
    QListView::contextMenuEvent(e);
}

// ============================================================== RadioView

RadioView::~RadioView() {
    if (m_view) eqUnregisterWidget(m_view->viewport());
}

RadioView::RadioView(QWidget* parent) : QWidget(parent) {
    m_model = new RadioListModel(this);
    m_logoCache = new RadioLogoCache(this);
    m_delegate = nullptr;
    m_thumbPool = new QThreadPool(this);
    m_slowBuffer = QSettings().value(QStringLiteral("radioSlowBuffer"), false).toBool();
    buildUi();
    connect(m_model, &RadioListModel::changed, this, [this]() {
        syncActiveIndex();
        updateEmptyState();
        ensureLogos();
        emit stationsChanged();
    });
    updateEmptyState();
}

void RadioView::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 12, 16, 12);
    root->setSpacing(10);

    auto* top = new QHBoxLayout;
    top->setSpacing(8);
    m_allBtn = new QPushButton(tr("All"));
    m_idBtn = new QPushButton(tr("Indonesia"));
    m_foreignBtn = new QPushButton(tr("International"));
    m_favBtn = new QPushButton(tr("Favorites"));
    m_addBtn = new QPushButton(tr("+ Add Station"));
    m_browseBtn = new QPushButton(tr("Browse Radio"));
    m_sleepBtn = new QPushButton;
    for (QPushButton* b : {m_allBtn, m_idBtn, m_foreignBtn, m_favBtn}) {
        b->setCheckable(true);
        b->setObjectName(QStringLiteral("albumShuffle"));
        b->setMinimumWidth(72);
    }
    m_allBtn->setChecked(true);
    m_addBtn->setObjectName(QStringLiteral("albumPlay"));
    m_browseBtn->setObjectName(QStringLiteral("albumPlay"));
    m_sleepBtn->setObjectName(QStringLiteral("albumShuffle"));
    m_sleepBtn->setIcon(clockIcon(16));
    m_sleepBtn->setToolTip(tr("Sleep Timer"));
    m_sleepBtn->setFixedWidth(36);
    m_menuBtn = new QPushButton(QStringLiteral("⋮"));  // menu Export / Import stations
    m_menuBtn->setObjectName(QStringLiteral("albumShuffle"));
    m_menuBtn->setToolTip(tr("Export / Import Stations"));
    m_menuBtn->setFixedWidth(36);
    top->addWidget(m_allBtn);
    top->addWidget(m_idBtn);
    top->addWidget(m_foreignBtn);
    top->addWidget(m_favBtn);
    top->addStretch(1);
    top->addWidget(m_sleepBtn);
    top->addWidget(m_menuBtn);
    top->addWidget(m_browseBtn);
    top->addWidget(m_addBtn);
    root->addLayout(top);

    m_sleepTimer = new QTimer(this);
    m_sleepTimer->setInterval(1000);
    connect(m_sleepTimer, &QTimer::timeout, this, [this]() {
        --m_sleepRemaining;
        if (m_sleepRemaining <= 0) {
            m_sleepRemaining = 0;
            m_sleepTimer->stop();
            updateSleepButton();
            emit sleepExpired();  // hentikan pemutaran radio
            return;
        }
        updateSleepButton();
    });
    connect(m_sleepBtn, &QPushButton::clicked, this, &RadioView::openSleepMenu);
    connect(m_menuBtn, &QPushButton::clicked, this, &RadioView::openDataMenu);

    auto chooseFilter = [this](RadioListModel::Filter filter) {
        const QSignalBlocker b1(m_allBtn), b2(m_idBtn), b3(m_foreignBtn), b4(m_favBtn);
        m_allBtn->setChecked(filter == RadioListModel::Filter::All);
        m_idBtn->setChecked(filter == RadioListModel::Filter::Indonesia);
        m_foreignBtn->setChecked(filter == RadioListModel::Filter::Foreign);
        m_favBtn->setChecked(filter == RadioListModel::Filter::Favorites);
        m_model->setFilter(filter);
    };
    connect(m_allBtn, &QPushButton::clicked, this, [chooseFilter]() { chooseFilter(RadioListModel::Filter::All); });
    connect(m_idBtn, &QPushButton::clicked, this, [chooseFilter]() { chooseFilter(RadioListModel::Filter::Indonesia); });
    connect(m_foreignBtn, &QPushButton::clicked, this, [chooseFilter]() { chooseFilter(RadioListModel::Filter::Foreign); });
    connect(m_favBtn, &QPushButton::clicked, this, [chooseFilter]() { chooseFilter(RadioListModel::Filter::Favorites); });
    connect(m_addBtn, &QPushButton::clicked, this, [this]() { openStationDialog(-1); });
    connect(m_browseBtn, &QPushButton::clicked, this, &RadioView::openBrowserDialog);

    m_view = new RadioCardView;
    m_view->setObjectName(QStringLiteral("radioGrid"));
    m_view->setModel(m_model);
    m_delegate = new RadioCardDelegate(m_view);
    m_delegate->setLogos(&m_logos);
    m_delegate->setThumbs(&m_thumbs);
    m_view->setItemDelegate(m_delegate);
    m_view->setViewMode(QListView::IconMode);
    m_view->setResizeMode(QListView::Adjust);
    m_view->setWrapping(true);
    m_view->setUniformItemSizes(true);
    m_view->setMovement(QListView::Static);
    m_view->setFlow(QListView::LeftToRight);
    m_view->setSpacing(RadioUi::kGridSpacing);
    m_view->setGridSize(QSize(RadioUi::kCardWidth, RadioUi::kCardHeight));
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_view->setContextMenuPolicy(Qt::DefaultContextMenu);
    m_view->setFrameShape(QFrame::NoFrame);
    m_view->setMouseTracking(true);
    m_view->viewport()->setMouseTracking(true);
    m_view->viewport()->installEventFilter(this);

    connect(m_logoCache, &RadioLogoCache::logoReady, this, [this](const QString& url, const QImage& image) {
        if (image.isNull()) {
            m_logoFailed.insert(url);  // gagal: jangan unduh ulang tiap kali daftar berubah
            return;
        }
        m_logos.insert(url, image);
        emit logoCached(url);  // beri tahu MainWindow (artUrl MPRIS / kartu aktif)
        enqueueThumb(url);     // hasil unduhan tersimpan ke disk -> bangun thumbnail di background
        for (int r = 0; r < m_model->rowCount(); ++r) {
            const QModelIndex idx = m_model->index(r, 0);
            if (m_model->data(idx, RadioListModel::LogoUrlRole).toString() == url)
                m_view->update(m_view->visualRect(idx));
        }
    });

    m_empty = new QLabel(tr("No radio stations found."));
    m_empty->setObjectName(QStringLiteral("albumEmpty"));
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setWordWrap(true);

    auto* pages = new QStackedLayout;
    pages->addWidget(m_view);
    pages->addWidget(m_empty);
    root->addLayout(pages, 1);

    connect(m_view, &QListView::doubleClicked, this, [this](const QModelIndex& idx) {
        if (idx.isValid()) emit stationActivated(m_model->stationAt(idx.row()));
    });
    connect(m_view, &RadioCardView::playClicked, this, [this](const QModelIndex& idx) {
        if (idx.isValid()) emit stationPlayRequested(m_model->stationAt(idx.row()));
    });
    connect(m_view, &RadioCardView::favoriteClicked, this, [this](const QModelIndex& idx) {
        if (idx.isValid()) m_model->toggleFavorite(idx.row());
    });
    connect(m_view, &RadioCardView::contextMenuRequested, this, &RadioView::showContextMenu);
}

void RadioView::updateEmptyState() {
    const bool empty = m_model->visibleCount() <= 0;
    auto* pages = qobject_cast<QStackedLayout*>(layout()->itemAt(1)->layout());
    if (pages) pages->setCurrentIndex(empty ? 1 : 0);
}

void RadioView::syncActiveIndex() {
    m_nowIndex = QPersistentModelIndex();
    if (!m_nowUrl.isEmpty()) {
        for (int r = 0; r < m_model->rowCount(); ++r) {
            if (m_model->data(m_model->index(r, 0), RadioListModel::StreamUrlRole).toString() == m_nowUrl) {
                m_nowIndex = m_model->index(r, 0);
                break;
            }
        }
    }
    m_delegate->setActive(m_nowUrl, m_playing, m_buffering);
    updateEqTimer();
}

void RadioView::ensureLogos() {
    ensureThumbs();
}

void RadioView::ensureThumbs() {
    QElapsedTimer t;
    t.start();
    const QSize size(RadioUi::kCoverSize, RadioUi::kCoverSize);
    int queued = 0;
    for (const QString& url : m_model->logoUrls()) {
        if (m_thumbs.contains(url) || m_thumbPending.contains(url)) continue;
        if (RadioLogoCache::hasCached(url)) {
            enqueueThumb(url);
            ++queued;
        } else if (!m_logoFailed.contains(url) && m_logoCache) {
            m_logoCache->requestLogo(url);  // unduhan jaringan (async)
        }
    }
    qInfo("bMusic: Radio ensureThumbs queued=%d in %lld ms", queued, static_cast<long long>(t.elapsed()));
}

void RadioView::enqueueThumb(const QString& url) {
    if (m_thumbPending.contains(url) || m_thumbs.contains(url)) return;
    m_thumbPending.insert(url);
    const QSize size(RadioUi::kCoverSize, RadioUi::kCoverSize);
    const qreal dpr = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->devicePixelRatio() : 1.0;
    m_thumbPool->start([this, url, size, dpr]() {
        const QImage img = buildThumb(url, size, dpr);
        QMetaObject::invokeMethod(this, [this, url, img]() {
            m_thumbPending.remove(url);
            if (!img.isNull()) {
                m_thumbs.insert(url, img);
                const QPixmap pm = QPixmap::fromImage(img);
                QPixmapCache::insert(QStringLiteral("radio_thumb_") + url, pm);
                emit thumbReady(url);
            }
            if (m_view) m_view->viewport()->update();
        }, Qt::QueuedConnection);
    });
}

bool RadioView::eventFilter(QObject* obj, QEvent* e) {
    if (obj == m_view->viewport()) {
        if (e->type() == QEvent::MouseMove) {
            auto* me = static_cast<QMouseEvent*>(e);
            const QModelIndex idx = m_view->indexAt(me->position().toPoint());
            if (QModelIndex(m_hovered) != idx) {
                const QModelIndex old = QModelIndex(m_hovered);
                m_hovered = idx;
                m_delegate->setHovered(idx);
                if (old.isValid()) m_view->update(m_view->visualRect(old));
                if (idx.isValid()) m_view->update(m_view->visualRect(idx));
            }
        } else if (e->type() == QEvent::Leave) {
            const QModelIndex old = QModelIndex(m_hovered);
            m_hovered = QModelIndex();
            m_delegate->setHovered(QModelIndex());
            if (old.isValid()) m_view->update(m_view->visualRect(old));
        }
    }
    return QWidget::eventFilter(obj, e);
}

void RadioView::setSearchText(const QString& text) { m_model->setSearchText(text); }
int RadioView::visibleStationCount() const { return m_model->visibleCount(); }

void RadioView::setNowPlayingUrl(const QString& url) {
    if (m_nowUrl != url) {
        m_nowUrl = url;
        syncActiveIndex();
    }
    m_view->viewport()->update();
}

void RadioView::setPlaying(bool playing) {
    if (m_playing != playing) {
        m_playing = playing;
        syncActiveIndex();
    }
    updateEqTimer();
    m_view->viewport()->update();
}

void RadioView::updateEqTimer() {
    if (m_view) {
        if (m_playing && isVisible() && m_nowIndex.isValid())
            eqRegisterWidget(m_view->viewport());
        else
            eqUnregisterWidget(m_view->viewport());
        m_view->viewport()->update();
    }
}

void RadioView::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    updateEqTimer();
}

void RadioView::hideEvent(QHideEvent* e) {
    QWidget::hideEvent(e);
    if (m_view) eqUnregisterWidget(m_view->viewport());
}

void RadioView::setBuffering(bool buffering) {
    if (m_buffering != buffering) {
        m_buffering = buffering;
        syncActiveIndex();
    }
    m_view->viewport()->update();
}

void RadioView::playAdjacentStation(int delta) {
    const int n = m_model->visibleCount();
    if (n <= 0) return;
    int cur = -1;
    for (int i = 0; i < n; ++i) {
        if (m_model->stationAt(i).streamUrl == m_nowUrl) { cur = i; break; }
    }
    // Belum ada yang aktif (atau stasiun aktif terfilter keluar): mulai dari ujung.
    int next;
    if (cur < 0) next = delta > 0 ? 0 : n - 1;
    else next = (cur + delta + n) % n;  // wrap-around
    emit stationPlayRequested(m_model->stationAt(next));
}

bool RadioView::playStationById(const QString& id) {
    if (id.isEmpty()) return false;
    RadioStation s;
    if (!m_model->stationById(id, &s)) return false;
    emit stationPlayRequested(s);
    return true;
}

void RadioView::requestLogoForStation(const QString& logoUrl) {
    if (m_logoCache) m_logoCache->requestLogo(logoUrl);
}

QString RadioView::localLogoPath(const QString& logoUrl) const {
    if (logoUrl.isEmpty()) return {};
    const QString path = RadioLogoCache::cachedPath(logoUrl);
    return (!path.isEmpty() && QFile::exists(path)) ? path : QString();
}

void RadioView::openStationDialog(int row) {
    const bool editing = row >= 0 && m_model->hasStation(row) && m_model->isCustom(row);
    RadioStation station = editing ? m_model->stationAt(row) : RadioStation();

    AppDialog dlg(this);
    dlg.setWindowTitle(editing ? tr("Edit Station") : tr("Add Station"));
    dlg.setMinimumWidth(460);
    auto* form = new QFormLayout;
    form->setContentsMargins(0, 0, 0, 0);
    dlg.contentLayout()->addLayout(form);
    auto* name = new QLineEdit(&dlg);
    auto* city = new QLineEdit(&dlg);
    auto* region = new QComboBox(&dlg);
    region->addItems({tr("Indonesia"), tr("International")});
    auto* url = new QLineEdit(&dlg);
    auto* logo = new QLineEdit(&dlg);
    form->addRow(tr("Station Name"), name);
    form->addRow(tr("City/Category"), city);
    form->addRow(tr("Region"), region);
    form->addRow(tr("Stream URL"), url);
    form->addRow(tr("Logo URL"), logo);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(box);
    connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    name->setText(station.name);
    city->setText(station.city);
    url->setText(station.streamUrl);
    logo->setText(station.logoUrl);
    const int regionIndex = region->findText(station.region.isEmpty() ? tr("Indonesia") : station.region);
    if (regionIndex >= 0) region->setCurrentIndex(regionIndex);

    if (dlg.execNonModal() != QDialog::Accepted) return;
    const QString u = url->text().trimmed();
    if (name->text().trimmed().isEmpty() || u.isEmpty()) return;
    station.name = name->text().trimmed();
    station.city = city->text().trimmed();
    station.region = region->currentText().trimmed();
    station.streamUrl = u;
    station.logoUrl = logo->text().trimmed();
    if (station.region.compare(tr("Indonesia"), Qt::CaseInsensitive) == 0) {
        if (station.country.isEmpty()) station.country = QStringLiteral("ID");
    } else if (station.country.compare(QStringLiteral("ID"), Qt::CaseInsensitive) == 0) {
        station.country.clear();
    }
    if (editing) m_model->updateCustomStation(row, station);
    else m_model->addCustomStation(station);
}

void RadioView::openBrowserDialog() {
    RadioBrowserDialog dlg(this);
    QSet<QString> savedUrls;
    for (const RadioStation& s : m_model->allStations()) savedUrls.insert(s.streamUrl);
    dlg.setSavedStationUrls(savedUrls);
    dlg.setPlayingStationUrl(m_playing ? m_nowUrl : QString());
    connect(&dlg, &RadioBrowserDialog::previewRequested, this,
            [this](const RadioStation& s) { emit stationPlayRequested(s); });
    connect(&dlg, &RadioBrowserDialog::stationSaved, this, [this](const RadioStation& s) {
        m_model->addCustomStation(s);  // tersimpan permanen ke radio_stations.json
        ensureLogos();
    });
    dlg.setWindowModality(Qt::NonModal);
    dlg.setModal(false);
    dlg.show();
    QEventLoop loop(&dlg);
    connect(&dlg, &QDialog::finished, &loop, &QEventLoop::quit);
    loop.exec();
}

void RadioView::openSleepMenu() {
    QMenu menu(this);
    QActionGroup group(&menu);
    group.setExclusive(true);
    auto addOption = [&menu, &group](const QString& label, int minutes, const char* icon) {
        QAction* a = menu.addAction(Theme::breezeIcon(icon), label);
        a->setCheckable(true);
        a->setData(minutes);
        group.addAction(a);
        return a;
    };
    QAction* off = addOption(tr("Off"), 0, "media-playback-stop");
    QAction* m15 = addOption(tr("15 min"), 15, "chronometer");
    QAction* m30 = addOption(tr("30 min"), 30, "chronometer");
    QAction* m45 = addOption(tr("45 min"), 45, "chronometer");
    QAction* m60 = addOption(tr("60 min"), 60, "chronometer");
    Q_UNUSED(m15); Q_UNUSED(m30); Q_UNUSED(m45); Q_UNUSED(m60);

    if (m_sleepRemaining <= 0) off->setChecked(true);
    else {
        const int minutes = (m_sleepRemaining + 59) / 60;
        for (QAction* a : menu.actions())
            if (a->data().toInt() == minutes) { a->setChecked(true); break; }
    }

    QAction* chosen = menu.exec(m_sleepBtn->mapToGlobal(QPoint(0, m_sleepBtn->height())));
    if (!chosen) return;
    setSleepMinutes(chosen->data().toInt());
}

void RadioView::setSleepMinutes(int minutes) {
    if (minutes <= 0) {
        m_sleepRemaining = 0;
        m_sleepTimer->stop();
    } else {
        m_sleepRemaining = minutes * 60;
        m_sleepTimer->start();
    }
    updateSleepButton();
}

void RadioView::updateSleepButton() {
    if (m_sleepRemaining > 0) {
        const int mins = m_sleepRemaining / 60;
        const int secs = m_sleepRemaining % 60;
        m_sleepBtn->setText(QStringLiteral("%1:%2").arg(mins).arg(secs, 2, 10, QLatin1Char('0')));
        m_sleepBtn->setFixedWidth(72);
        m_sleepBtn->setToolTip(tr("Sleep Timer: radio stops in %1 min").arg((m_sleepRemaining + 59) / 60));
    } else {
        m_sleepBtn->setText(QString());
        m_sleepBtn->setFixedWidth(36);
        m_sleepBtn->setToolTip(tr("Sleep Timer"));
    }
}

void RadioView::openDataMenu() {
    QMenu menu(this);
    QAction* hist = menu.addAction(Theme::breezeIcon("view-history"), tr("Radio Song History..."));
    menu.addSeparator();
    QAction* exp = menu.addAction(Theme::breezeIcon("document-export"), tr("Export Station List..."));
    QAction* imp = menu.addAction(Theme::breezeIcon("document-import"), tr("Import Station List..."));
    menu.addSeparator();
    QMenu* bufMenu = menu.addMenu(Theme::breezeIcon("network-connect"), tr("Buffer Mode"));
    QActionGroup* bufGroup = new QActionGroup(&menu);
    bufGroup->setExclusive(true);
    QAction* bufNormal = bufMenu->addAction(Theme::breezeIcon("speedometer"), tr("Normal"));
    QAction* bufSlow = bufMenu->addAction(Theme::breezeIcon("speedometer"), tr("Slow Connection (Large Buffer)"));
    for (QAction* a : {bufNormal, bufSlow}) {
        a->setCheckable(true);
        bufGroup->addAction(a);
    }
    (m_slowBuffer ? bufSlow : bufNormal)->setChecked(true);

    QAction* chosen = menu.exec(m_menuBtn->mapToGlobal(QPoint(0, m_menuBtn->height())));
    if (chosen == hist) openHistoryDialog();
    else if (chosen == exp) exportStations();
    else if (chosen == imp) importStations();
    else if (chosen == bufNormal) setSlowBufferMode(false);
    else if (chosen == bufSlow) setSlowBufferMode(true);
}

// ---- Mode buffer ----------------------------------------------------------

void RadioView::setSlowBufferMode(bool slow) {
    if (m_slowBuffer == slow) return;
    m_slowBuffer = slow;
    QSettings().setValue(QStringLiteral("radioSlowBuffer"), slow);
    emit bufferModeChanged(slow);  // MainWindow menerapkan ke PlayerController
}

void RadioView::openBufferModeMenu() {
    QMenu menu(this);
    QActionGroup* group = new QActionGroup(&menu);
    group->setExclusive(true);
    QAction* normal = menu.addAction(Theme::breezeIcon("speedometer"), tr("Normal"));
    QAction* slow = menu.addAction(Theme::breezeIcon("speedometer"), tr("Slow Connection (Large Buffer)"));
    for (QAction* a : {normal, slow}) {
        a->setCheckable(true);
        group->addAction(a);
    }
    (m_slowBuffer ? slow : normal)->setChecked(true);
    QAction* chosen = menu.exec(QCursor::pos());
    if (chosen == normal) setSlowBufferMode(false);
    else if (chosen == slow) setSlowBufferMode(true);
}

// ---- Riwayat lagu siaran (ICY) -------------------------------------------

bool RadioView::recordRadioHistory(const QString& title, const QString& station) {
    const QString t = title.trimmed();
    if (t.isEmpty()) return false;
    // Abaikan judul identik yang masih sama dengan entri terakhir (spam metadata berulang).
    if (!m_history.isEmpty() && m_history.first().title == t && m_history.first().station == station)
        return false;
    m_history.prepend(RadioHistoryEntry{QDateTime::currentDateTime(), t, station});
    while (m_history.size() > 50) m_history.removeLast();  // maksimum 50 entri terbaru
    return true;
}

void RadioView::openHistoryDialog() {
    auto* dlg = new AppDialog(this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(tr("Radio Song History"));
    dlg->resize(520, 420);

    auto* lay = dlg->contentLayout();
    auto* hint = new QLabel(tr("Last 50 broadcast titles during this session."));
    hint->setStyleSheet(QStringLiteral("color: #6a737d;"));
    lay->addWidget(hint);

    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* host = new QWidget;
    auto* list = new QVBoxLayout(host);
    list->setContentsMargins(0, 0, 8, 0);
    list->setSpacing(6);

    if (m_history.isEmpty()) {
        list->addWidget(new QLabel(tr("No broadcast titles recorded yet.")));
    }
    for (const RadioHistoryEntry& e : m_history) {
        auto* row = new QFrame;
        row->setObjectName(QStringLiteral("historyRow"));
        row->setFrameShape(QFrame::StyledPanel);
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(10, 6, 10, 6);
        h->setSpacing(10);

        auto* timeLbl = new QLabel(e.time.toString(QStringLiteral("HH:mm")));
        timeLbl->setStyleSheet(QStringLiteral("color: #6a737d;"));
        timeLbl->setFixedWidth(44);

        auto* textCol = new QVBoxLayout;
        textCol->setSpacing(1);
        auto* titleLbl = new QLabel(e.title);
        titleLbl->setObjectName(QStringLiteral("historyTitle"));
        QFont f = titleLbl->font();
        f.setBold(true);
        titleLbl->setFont(f);
        auto* stationLbl = new QLabel(e.station);
        stationLbl->setStyleSheet(QStringLiteral("color: #6a737d;"));
        textCol->addWidget(titleLbl);
        textCol->addWidget(stationLbl);

        auto* copyBtn = new QPushButton(tr("Copy Title"));
        copyBtn->setObjectName(QStringLiteral("historyCopy"));
        copyBtn->setCursor(Qt::PointingHandCursor);
        QObject::connect(copyBtn, &QPushButton::clicked, copyBtn, [title = e.title, copyBtn]() {
            QGuiApplication::clipboard()->setText(title);
            copyBtn->setText(tr("Copied!"));
            QTimer::singleShot(1500, copyBtn, [copyBtn]() { copyBtn->setText(RadioView::tr("Copy Title")); });
        });

        h->addWidget(timeLbl);
        h->addLayout(textCol, 1);
        h->addWidget(copyBtn, 0, Qt::AlignVCenter);
        list->addWidget(row);
    }
    list->addStretch(1);
    scroll->setWidget(host);
    lay->addWidget(scroll, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, dlg, &QDialog::reject);
    lay->addWidget(buttons);
    dlg->show();
}

void RadioView::exportStations() {
    const QString filter = tr("JSON (*.json);;M3U Playlist (*.m3u)");
    const QString defDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString path = QFileDialog::getSaveFileName(this, tr("Export Station List"),
                                                      QDir(defDir).filePath(QStringLiteral("radio_stations.json")), filter);
    if (path.isEmpty()) return;
    const QString msg = exportToPath(path);
    QMessageBox::information(this, tr("Export Stations"), msg);
}

QString RadioView::exportToPath(const QString& path) const {
    const bool m3u = path.endsWith(QStringLiteral(".m3u"), Qt::CaseInsensitive);
    const QVector<RadioStation> all = m_model->allStations();

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return tr("Cannot write to file:\n%1").arg(path);
    if (m3u) {
        QByteArray out("#EXTM3U\n");
        for (const RadioStation& s : all) {
            if (s.streamUrl.isEmpty()) continue;
            out += "#EXTINF:-1," + s.name.toUtf8() + "\n" + s.streamUrl.toUtf8() + "\n";
        }
        f.write(out);
    } else {
        QJsonArray stations, favorites;
        for (const RadioStation& s : all) {
            if (s.builtin) continue;
            QJsonObject o;
            o.insert(QStringLiteral("id"), s.id);
            o.insert(QStringLiteral("name"), s.name);
            o.insert(QStringLiteral("city"), s.city);
            o.insert(QStringLiteral("region"), s.region);
            o.insert(QStringLiteral("streamUrl"), s.streamUrl);
            o.insert(QStringLiteral("logoUrl"), s.logoUrl);
            o.insert(QStringLiteral("country"), s.country);
            o.insert(QStringLiteral("genre"), s.genre);
            o.insert(QStringLiteral("codec"), s.codec);
            o.insert(QStringLiteral("bitrate"), s.bitrate);
            stations.append(o);
        }
        for (const RadioStation& s : all) if (s.favorite) favorites.append(s.id);
        QJsonObject root;
        root.insert(QStringLiteral("stations"), stations);
        root.insert(QStringLiteral("favorites"), favorites);
        f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    }
    f.close();
    return tr("Successfully exported %1 stations.").arg(all.size());
}

void RadioView::importStations() {
    const QString filter = tr("All files (*.json *.m3u);;JSON (*.json);;M3U Playlist (*.m3u)");
    const QString defDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString path = QFileDialog::getOpenFileName(this, tr("Import Station List"), defDir, filter);
    if (path.isEmpty()) return;
    const int added = importFromPath(path);
    if (added < 0) {
        QMessageBox::warning(this, tr("Import Stations"), tr("Cannot read file:\n%1").arg(path));
        return;
    }
    const QString msg = added > 0 ? tr("%1 new stations added.").arg(added)
                                  : tr("No new stations (all already in list).");
    QMessageBox::information(this, tr("Import Stations"), msg);
}

int RadioView::importFromPath(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return -1;
    const QByteArray data = f.readAll();
    f.close();

    QVector<RadioStation> incoming;
    QSet<QString> favoriteIds;
    const bool m3u = path.endsWith(QStringLiteral(".m3u"), Qt::CaseInsensitive) ||
                     data.startsWith("#EXTM3U");
    if (m3u) {
        QString pendingName;
        const QStringList lines = QString::fromUtf8(data).split(QLatin1Char('\n'));
        for (const QString& raw : lines) {
            const QString line = raw.trimmed();
            if (line.startsWith(QStringLiteral("#EXTINF"), Qt::CaseInsensitive)) {
                const int comma = line.lastIndexOf(QLatin1Char(','));
                pendingName = comma >= 0 ? line.mid(comma + 1).trimmed() : QString();
            } else if (line.startsWith(QStringLiteral("http://")) ||
                       line.startsWith(QStringLiteral("https://"))) {
                RadioStation s;
                s.name = pendingName.isEmpty() ? QUrl(line).host() : pendingName;
                s.streamUrl = line;
                s.region = tr("International");  // safe assumption: external playlist country-agnostic
                s.id = radioStationId(s.name, s.streamUrl);
                incoming.append(s);
                pendingName.clear();
            }
        }
    } else {
        const QJsonObject root = QJsonDocument::fromJson(data).object();
        for (const QJsonValue& v : root.value(QStringLiteral("favorites")).toArray()) {
            const QString id = v.toString().trimmed();
            if (!id.isEmpty()) favoriteIds.insert(id);
        }
        for (const QJsonValue& v : root.value(QStringLiteral("stations")).toArray()) {
            const QJsonObject o = v.toObject();
            RadioStation r;
            r.name = o.value(QStringLiteral("name")).toString().trimmed();
            r.city = o.value(QStringLiteral("city")).toString().trimmed();
            r.streamUrl = o.value(QStringLiteral("streamUrl")).toString().trimmed();
            r.logoUrl = o.value(QStringLiteral("logoUrl")).toString().trimmed();
            r.country = o.value(QStringLiteral("country")).toString().trimmed().toUpper();
            r.genre = o.value(QStringLiteral("genre")).toString().trimmed();
            r.codec = o.value(QStringLiteral("codec")).toString().trimmed().toUpper();
            r.bitrate = o.value(QStringLiteral("bitrate")).toInt();
            r.region = o.value(QStringLiteral("region")).toString().trimmed();
if (r.region.isEmpty())
                r.region = (r.country.isEmpty() || r.country == QStringLiteral("ID")) ? tr("Indonesia")
                                                                                      : tr("International");
            if (r.name.isEmpty() || r.streamUrl.isEmpty()) continue;
            r.id = radioStationId(r.name, r.streamUrl);
            if (favoriteIds.contains(r.id)) r.favorite = true;
            incoming.append(r);
        }
    }

    const int added = m_model->importStations(incoming, favoriteIds);
    ensureLogos();
    return added;
}

void RadioView::showContextMenu(const QModelIndex& index, const QPoint& globalPos) {
    if (!index.isValid() || !m_model->hasStation(index.row())) return;
    const RadioStation station = m_model->stationAt(index.row());
    const bool custom = !station.builtin;

    QMenu menu(this);
    QAction* play = menu.addAction(Theme::breezeIcon("media-playback-start"), tr("Play Station"));
    QAction* favorite = menu.addAction(
        Theme::breezeIcon(station.favorite ? "bookmark-remove" : "bookmark-new"),
        station.favorite ? tr("Remove from Favorites") : tr("Add to Favorites"));
    QAction* copy = menu.addAction(Theme::breezeIcon("edit-copy"), tr("Copy Stream URL"));
    QAction* edit = nullptr;
    QAction* remove = nullptr;
    if (custom) {
        menu.addSeparator();
        edit = menu.addAction(Theme::breezeIcon("document-edit"), tr("Edit Station"));
        remove = menu.addAction(Theme::breezeIcon("edit-delete"), tr("Remove Station"));
    }
    QAction* chosen = menu.exec(globalPos);
    if (!chosen) return;

    if (chosen == play) emit stationPlayRequested(station);
    else if (chosen == favorite) m_model->toggleFavorite(index.row());
    else if (chosen == copy) QGuiApplication::clipboard()->setText(station.streamUrl);
    else if (chosen == edit) openStationDialog(index.row());
    else if (chosen == remove) {
        const int answer = QMessageBox::question(this, tr("Remove Station"),
                                                 tr("Remove station \"%1\"?").arg(station.name),
                                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer == QMessageBox::Yes) m_model->removeStation(index.row());
    }
}
