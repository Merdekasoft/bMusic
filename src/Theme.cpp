#include "Theme.h"

#include <QApplication>
#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QHash>
#include <QImageReader>
#include <QLinearGradient>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QStringList>
#include <QUrl>

#include <cstring>
#include <zlib.h>

namespace Theme {

namespace {

constexpr int kIconDpr = 2;
constexpr const char* kSkinSettingsKey = "winampSkin/path";
constexpr const char* kSkinKindKey = "skin/kind";  // itunes | winamp-builtin | winamp-file

struct PaletteState {
    QColor surface = QColor(0xee, 0xf0, 0xf1);
    QColor base = QColor(Qt::white);
    QColor text = QColor(0x26, 0x26, 0x26);
    QColor muted = QColor(0x7a, 0x83, 0x8e);
    QColor border = QColor(0xdf, 0xe5, 0xea);
    QColor hover = QColor(0xee, 0xf0, 0xf1);
    QColor disabled = QColor(0xa0, 0xa0, 0xa0);
    QColor accent = QColor(0x3d, 0x8b, 0xfd);
    QColor toolbarTop = QColor(0xee, 0xf0, 0xf1);
    QColor toolbarBottom = QColor(0xee, 0xf0, 0xf1);
    QColor statusTop = QColor(0xee, 0xf0, 0xf1);
    QColor statusBottom = QColor(0xee, 0xf0, 0xf1);
    bool hasSkin = false;  // true hanya untuk skin Winamp
    QString kind = QStringLiteral("itunes");
    QString path;
    QString name;
    QPixmap backgroundPixmap;
    WinampArt art;  // sprite Winamp klasik, terisi bila hasSkin
};

PaletteState& paletteState() {
    static PaletteState s;
    return s;
}

QString hexColor(const QColor& c) {
    return c.name(QColor::HexRgb);
}

bool isDarkColor(const QColor& c) {
    return (c.red() * 299 + c.green() * 587 + c.blue() * 114) / 1000 < 128;
}

void resetPaletteState() {
    paletteState() = PaletteState();
}

void computeDerivedColors() {
    PaletteState& s = paletteState();
    if (!s.hasSkin) return;
    s.toolbarTop = s.surface.lighter(104);
    s.toolbarBottom = s.surface.darker(113);
    s.statusTop = s.surface.lighter(102);
    s.statusBottom = s.surface.darker(110);
    s.hover = s.surface.lighter(105);
    if (isDarkColor(s.base)) {
        s.border = s.surface.lighter(150);
        s.muted = s.text.lighter(150);
    } else {
        s.border = s.surface.darker(115);
        s.muted = s.text.lighter(140);
    }
    s.disabled = s.text.lighter(180);
}

QColor contrastingTextFromBase(const QColor& bg) {
    return isDarkColor(bg) ? QColor(0xf2, 0xf2, 0xf2) : QColor(0x26, 0x26, 0x26);
}

// Pembaca ZIP kecil berbasis zlib untuk berkas .wsz/.zip skin Winamp.
// QZipReader di Qt 6.x hanya header privat, jadi tidak dipakai di sini.
// Mendukung entri store (0) dan deflate (8) dari central directory.
struct ZipEntry {
    QString name;
    quint16 method = 0;
    quint32 compressedSize = 0;
    quint32 uncompressedSize = 0;
    quint32 localHeaderOffset = 0;
};

QList<ZipEntry> readZipCentralDirectory(const QByteArray& data) {
    QList<ZipEntry> entries;
    auto u16 = [&data](qint64 off) -> quint16 {
        if (off < 0 || off + 2 > data.size()) return 0;
        const auto* p = reinterpret_cast<const uchar*>(data.constData() + off);
        return quint16(p[0] | (p[1] << 8));
    };
    auto u32 = [&data](qint64 off) -> quint32 {
        if (off < 0 || off + 4 > data.size()) return 0;
        const auto* p = reinterpret_cast<const uchar*>(data.constData() + off);
        return quint32(p[0]) | (quint32(p[1]) << 8) | (quint32(p[2]) << 16) | (quint32(p[3]) << 24);
    };
    // Cari End Of Central Directory (signature 0x06054b50) dari belakang.
    qint64 eocd = -1;
    const qint64 minPos = qMax<qint64>(0, data.size() - 65557);
    for (qint64 i = data.size() - 22; i >= minPos; --i) {
        if (u32(i) == 0x06054b50u) { eocd = i; break; }
    }
    if (eocd < 0) return entries;
    const quint32 cdOffset = u32(eocd + 16);
    const quint16 count = u16(eocd + 10);
    qint64 off = cdOffset;
    for (int i = 0; i < count; ++i) {
        if (u32(off) != 0x02014b50u) break;  // central directory signature
        ZipEntry e;
        e.method = u16(off + 10);
        e.compressedSize = u32(off + 20);
        e.uncompressedSize = u32(off + 24);
        const quint16 nameLen = u16(off + 28);
        const quint16 extraLen = u16(off + 30);
        const quint16 commentLen = u16(off + 32);
        e.localHeaderOffset = u32(off + 42);
        if (nameLen > 0 && off + 46 + nameLen <= data.size())
            e.name = QString::fromUtf8(data.constData() + off + 46, nameLen);
        entries.append(e);
        off += 46 + nameLen + extraLen + commentLen;
    }
    return entries;
}

QByteArray inflateZipEntry(const QByteArray& data, const ZipEntry& e) {
    auto u16 = [&data](qint64 off) -> quint16 {
        if (off < 0 || off + 2 > data.size()) return 0;
        const auto* p = reinterpret_cast<const uchar*>(data.constData() + off);
        return quint16(p[0] | (p[1] << 8));
    };
    auto u32 = [&data](qint64 off) -> quint32 {
        if (off < 0 || off + 4 > data.size()) return 0;
        const auto* p = reinterpret_cast<const uchar*>(data.constData() + off);
        return quint32(p[0]) | (quint32(p[1]) << 8) | (quint32(p[2]) << 16) | (quint32(p[3]) << 24);
    };
    const qint64 lh = e.localHeaderOffset;
    if (u32(lh) != 0x04034b50u) return {};
    const quint16 nameLen = u16(lh + 26);
    const quint16 extraLen = u16(lh + 28);
    const qint64 dataOff = lh + 30 + nameLen + extraLen;
    if (dataOff < 0 || dataOff + e.compressedSize > data.size()) return {};
    QByteArray out;
    if (e.method == 0) {
        out = QByteArray(data.constData() + dataOff, int(e.compressedSize));
    } else if (e.method == 8) {
        out.resize(int(e.uncompressedSize));
        z_stream zs{};
        zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.constData() + dataOff));
        zs.avail_in = uInt(e.compressedSize);
        zs.next_out = reinterpret_cast<Bytef*>(out.data());
        zs.avail_out = uInt(out.size());
        if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) return {};
        const int rc = inflate(&zs, Z_FINISH);
        inflateEnd(&zs);
        if (rc != Z_STREAM_END && rc != Z_OK) return {};
        out.resize(qint64(zs.total_out));
    }
    return out;
}

struct SkinSource {
    QString dir;
    QByteArray zipData;
    QList<ZipEntry> zipEntries;
    bool isZip() const { return !zipData.isEmpty(); }
    bool hasFile(const QString& name) const {
        if (isZip()) {
            for (const ZipEntry& e : zipEntries) {
                if (e.name.compare(name, Qt::CaseInsensitive) == 0) return true;
                if (e.name.endsWith(QLatin1Char('/') + name, Qt::CaseInsensitive)) return true;
            }
            return false;
        }
        return QFileInfo::exists(QDir(dir).filePath(name));
    }
    QByteArray readFile(const QString& name) const {
        if (isZip()) {
            for (const ZipEntry& e : zipEntries) {
                if (e.name.compare(name, Qt::CaseInsensitive) == 0 || e.name.endsWith(QLatin1Char('/') + name, Qt::CaseInsensitive))
                    return inflateZipEntry(zipData, e);
            }
            return {};
        }
        QFile f(QDir(dir).filePath(name));
        if (!f.open(QIODevice::ReadOnly)) return {};
        return f.readAll();
    }
};

QHash<QString, QColor> parseColorFile(const QByteArray& data) {
    QHash<QString, QColor> out;
    const QString text = QString::fromUtf8(data);
    for (const QString& raw : text.split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')) || line.startsWith(QStringLiteral("//")) || line.startsWith(QLatin1Char(';')))
            continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq < 0) continue;
        const QString key = line.left(eq).trimmed().toLower();
        const QStringList tokens = line.mid(eq + 1).split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (tokens.size() < 3) continue;
        bool ok1 = false, ok2 = false, ok3 = false;
        const int r = tokens.at(0).toInt(&ok1);
        const int g = tokens.at(1).toInt(&ok2);
        const int b = tokens.at(2).toInt(&ok3);
        if (ok1 && ok2 && ok3)
            out.insert(key, QColor(qBound(0, r, 255), qBound(0, g, 255), qBound(0, b, 255)));
    }
    return out;
}

QColor dominantColor(const QImage& img) {
    if (img.isNull()) return {};
    const QImage small = img.scaled(48, 48, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB888);
    QHash<int, int> hist;
    for (int y = 0; y < small.height(); ++y) {
        const uchar* row = small.constScanLine(y);
        for (int x = 0; x < small.width(); ++x) {
            const int idx = x * 3;
            const int r = (row[idx] >> 3) << 3;
            const int g = (row[idx + 1] >> 3) << 3;
            const int b = (row[idx + 2] >> 3) << 3;
            const int key = r * 65536 + g * 256 + b;
            hist[key] = hist.value(key, 0) + 1;
        }
    }
    int bestKey = 0;
    int bestCount = -1;
    for (auto it = hist.constBegin(); it != hist.constEnd(); ++it) {
        if (it.value() > bestCount) { bestCount = it.value(); bestKey = it.key(); }
    }
    return QColor((bestKey >> 16) & 0xff, (bestKey >> 8) & 0xff, bestKey & 0xff);
}

QImage loadImageBytes(const QByteArray& data) {
    QImage img;
    QBuffer buf(const_cast<QByteArray*>(&data));
    if (buf.open(QIODevice::ReadOnly)) {
        QImageReader reader(&buf);
        img = reader.read();
    }
    if (img.isNull()) img.loadFromData(data);
    return img;
}

QString skinDisplayName(const QString& path) {
    const QFileInfo fi(path);
    if (fi.isDir()) return fi.fileName();
    return fi.completeBaseName();
}

QPixmap glyphPixmap(Glyph g, int logical, const QColor& color) {
    QPixmap pm(logical * kIconDpr, logical * kIconDpr);
    pm.setDevicePixelRatio(kIconDpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    paintGlyph(p, g, QRectF(0, 0, logical, logical), color);
    return pm;
}

}  // namespace

QColor surfaceColor() {
    return paletteState().surface;
}
QColor baseColor() {
    return paletteState().base;
}
QColor textColor() {
    return paletteState().text;
}
QColor mutedColor() {
    return paletteState().muted;
}
QColor borderColor() {
    return paletteState().border;
}
QColor hoverColor() {
    return paletteState().hover;
}
QColor disabledColor() {
    return paletteState().disabled;
}
QColor accentColor() {
    return paletteState().accent;
}
QColor toolbarTopColor() {
    return paletteState().toolbarTop;
}
QColor toolbarBottomColor() {
    return paletteState().toolbarBottom;
}
QColor statusTopColor() {
    return paletteState().statusTop;
}
QColor statusBottomColor() {
    return paletteState().statusBottom;
}

bool skinActive() {
    return paletteState().hasSkin;
}

QString skinPath() {
    return paletteState().path;
}

QString skinName() {
    const PaletteState& s = paletteState();
    if (s.kind == QStringLiteral("itunes")) return QStringLiteral("iTunes");
    if (s.kind == QStringLiteral("winamp-builtin")) return QStringLiteral("Classic");
    if (!s.hasSkin) return QStringLiteral("iTunes");
    return s.name.isEmpty() ? skinDisplayName(s.path) : s.name;
}

bool isItunesSkin() {
    return paletteState().kind == QStringLiteral("itunes");
}

QString skinKind() {
    return paletteState().kind;
}

QPixmap skinBackgroundPixmap() {
    return paletteState().backgroundPixmap;
}

WinampArt winampArt() {
    return paletteState().art;
}

namespace {
// Memuat sprite Winamp klasik dari sumber skin (berkas/folder atau qrc bawaan).
// Nama berkas mengikuti format Winamp 2.x seperti di Audacious skins-qt/skin.cc:
// main, titlebar, cbuttons, shufrep, pledit (bmp atau png).
WinampArt loadWinampArt(const SkinSource* src) {
    WinampArt art;
    auto loadOne = [src](const char* base) -> QPixmap {
        const QStringList exts = {QStringLiteral("png"), QStringLiteral("bmp")};
        for (const QString& ext : exts) {
            const QString file = QString::fromLatin1(base) + QLatin1Char('.') + ext;
            QByteArray data;
            if (src) {
                if (!src->hasFile(file)) continue;
                data = src->readFile(file);
            } else {
                QFile f(QStringLiteral(":/winamp-classic/") + file);
                if (!f.open(QIODevice::ReadOnly)) continue;
                data = f.readAll();
            }
            const QImage img = loadImageBytes(data);
            if (!img.isNull()) return QPixmap::fromImage(img);
        }
        return {};
    };
    art.main = loadOne("main");
    art.titlebar = loadOne("titlebar");
    art.cbuttons = loadOne("cbuttons");
    art.shufrep = loadOne("shufrep");
    art.pledit = loadOne("pledit");
    return art;
}
}  // namespace

bool applySkin(const QString& path, QString* error) {
    const QFileInfo fi(path);
    if (!fi.exists()) {
        if (error) *error = QStringLiteral("Skin file or folder not found.");
        return false;
    }
    SkinSource src;
    if (fi.isDir()) {
        src.dir = fi.absoluteFilePath();
    } else {
        QFile zf(fi.absoluteFilePath());
        if (!zf.open(QIODevice::ReadOnly)) {
            if (error) *error = QStringLiteral("The file is not a valid skin archive (.wsz/.zip).");
            return false;
        }
        src.zipData = zf.readAll();
        src.zipEntries = readZipCentralDirectory(src.zipData);
        if (src.zipEntries.isEmpty()) {
            if (error) *error = QStringLiteral("The file is not a valid skin archive (.wsz/.zip).");
            return false;
        }
    }
    const bool hasPledit = src.hasFile(QStringLiteral("pledit.txt"));
    const bool hasVis = src.hasFile(QStringLiteral("viscolor.txt"));
    const bool hasMain = src.hasFile(QStringLiteral("main.bmp"));
    const bool hasPled = src.hasFile(QStringLiteral("pled.bmp")) || src.hasFile(QStringLiteral("pledg.bmp"));
    const bool hasBg = src.hasFile(QStringLiteral("background.png")) || src.hasFile(QStringLiteral("background.bmp")) || src.hasFile(QStringLiteral("background.jpg"));
    if (!hasPledit && !hasVis && !hasMain && !hasPled && !hasBg) {
        if (error) *error = QStringLiteral("This is not a classic skin (no pledit.txt/viscolor.txt/main.bmp/background). ");
        return false;
    }
    PaletteState next;
    next.hasSkin = true;
    next.kind = QStringLiteral("winamp-file");
    next.path = fi.absoluteFilePath();
    next.name = skinDisplayName(next.path);
    if (hasPledit) {
        const QHash<QString, QColor> c = parseColorFile(src.readFile(QStringLiteral("pledit.txt")));
        auto get = [&c](const QString& k) -> QColor { return c.value(k, QColor()); };
        if (c.contains(QStringLiteral("normalbg"))) next.base = get(QStringLiteral("normalbg"));
        if (c.contains(QStringLiteral("currentbg"))) next.surface = get(QStringLiteral("currentbg"));
        if (c.contains(QStringLiteral("normalfg"))) next.text = get(QStringLiteral("normalfg"));
        if (c.contains(QStringLiteral("currentfg"))) next.accent = get(QStringLiteral("currentfg"));
        if (c.contains(QStringLiteral("textboxbg"))) next.hover = get(QStringLiteral("textboxbg"));
        if (c.contains(QStringLiteral("textboxfg")) && !next.text.isValid()) next.text = get(QStringLiteral("textboxfg"));
    }
    if (hasVis) {
        const QHash<QString, QColor> c = parseColorFile(src.readFile(QStringLiteral("viscolor.txt")));
        if (c.contains(QStringLiteral("peak"))) next.accent = c.value(QStringLiteral("peak"));
        else if (c.contains(QStringLiteral("dot1"))) next.accent = c.value(QStringLiteral("dot1"));
        if (c.contains(QStringLiteral("spectrum1")) && !next.accent.isValid()) next.accent = c.value(QStringLiteral("spectrum1"));
    }
    if (hasMain) {
        const QImage img = loadImageBytes(src.readFile(QStringLiteral("main.bmp")));
        const QColor dom = dominantColor(img);
        if (dom.isValid()) next.surface = dom;
    }
    if (hasPled) {
        const QString name = src.hasFile(QStringLiteral("pled.bmp")) ? QStringLiteral("pled.bmp") : QStringLiteral("pledg.bmp");
        const QImage img = loadImageBytes(src.readFile(name));
        const QColor dom = dominantColor(img);
        if (dom.isValid()) next.base = dom;
    }
    if (hasBg) {
        const QString name = src.hasFile(QStringLiteral("background.png")) ? QStringLiteral("background.png")
            : src.hasFile(QStringLiteral("background.bmp")) ? QStringLiteral("background.bmp") : QStringLiteral("background.jpg");
        const QImage img = loadImageBytes(src.readFile(name));
        if (!img.isNull()) {
            next.backgroundPixmap = QPixmap::fromImage(img);
            const QColor dom = dominantColor(img);
            if (dom.isValid() && !next.surface.isValid()) next.surface = dom;
        }
    }
    if (!next.text.isValid()) next.text = contrastingTextFromBase(next.base);
    if (!next.surface.isValid()) next.surface = QColor(0xee, 0xf0, 0xf1);
    if (!next.base.isValid()) next.base = Qt::white;
    if (!next.accent.isValid()) next.accent = QColor(0x3d, 0x8b, 0xfd);
    next.art = loadWinampArt(&src);
    paletteState() = next;
    computeDerivedColors();
    QSettings().setValue(QLatin1String(kSkinSettingsKey), next.path);
    QSettings().setValue(QLatin1String(kSkinKindKey), QStringLiteral("winamp-file"));
    return true;
}

void applyItunesSkin() {
    // Skin 1: iTunes. Palet bawaan PaletteState() sudah warna iTunes.
    resetPaletteState();
    paletteState().kind = QStringLiteral("itunes");
    QSettings().setValue(QLatin1String(kSkinKindKey), QStringLiteral("itunes"));
    QSettings().remove(QLatin1String(kSkinSettingsKey));
}

void applyBuiltinWinampSkin() {
    // Skin 2: Winamp Classic bawaan dari skins-data Audacious (sprite asli
    // main/titlebar/cbuttons/shufrep/pledit). Warna diambil dari pledit.txt
    // dan viscolor.txt pada skin yang sama (format teks Audacious):
    // Normal=#a6c1df, Current=#eeeeee, NormalBG=#000000, SelectedBG=#666666.
    PaletteState next;
    next.hasSkin = true;
    next.kind = QStringLiteral("winamp-builtin");
    next.name = QStringLiteral("Classic");
    next.surface = QColor(0x12, 0x12, 0x2a);
    next.base = QColor(0x00, 0x00, 0x00);
    next.text = QColor(0xa6, 0xc1, 0xdf);
    next.accent = QColor(0x82, 0x82, 0x83);  // viscolor peak Classic
    next.hover = QColor(0x66, 0x66, 0x66);   // pledit SelectedBG
    next.art = loadWinampArt(nullptr);
    paletteState() = next;
    computeDerivedColors();
    QSettings().setValue(QLatin1String(kSkinKindKey), QStringLiteral("winamp-builtin"));
    QSettings().remove(QLatin1String(kSkinSettingsKey));
}

void clearSkin() {
    applyItunesSkin();
}

void apply(QApplication& app) {
    if (QStyle* fusion = QStyleFactory::create(QStringLiteral("Fusion"))) app.setStyle(fusion);

    QFont font;
    font.setFamilies({QStringLiteral("Segoe UI"), QStringLiteral("Helvetica Neue"), QStringLiteral("Noto Sans"),
                      QStringLiteral("Cantarell"), QStringLiteral("DejaVu Sans")});
    font.setPixelSize(12);
    app.setFont(font);

    // Skin Winamp hanya dipakai jendela pemutar Winamp; jendela utama bMusic
    // selalu memakai skin iTunes.
    applyItunesSkin();

    app.setPalette(palette());
    app.setStyleSheet(styleSheet());
}

QPalette palette() {
    QPalette p;
    const PaletteState& s = paletteState();
    const QColor text = s.text;
    p.setColor(QPalette::Window, s.surface);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, s.base);
    p.setColor(QPalette::AlternateBase, s.hover);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, s.surface);
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::ToolTipBase, s.base);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::PlaceholderText, s.muted);
    p.setColor(QPalette::Highlight, s.accent);
    p.setColor(QPalette::HighlightedText, isDarkColor(s.accent) ? QColor(0xff, 0xff, 0xff) : QColor(0xff, 0xff, 0xff));
    p.setColor(QPalette::Link, s.accent);

    // Seleksi saat jendela tidak aktif: abu-abu muda seperti iTunes.
    // Inactive selection tetap biru aktif (fokus pindah ke panel kanan).
    p.setColor(QPalette::Inactive, QPalette::Highlight, s.accent);
    p.setColor(QPalette::Inactive, QPalette::HighlightedText, QColor(0xff, 0xff, 0xff));

    const QColor dim = s.disabled;
    p.setColor(QPalette::Disabled, QPalette::WindowText, dim);
    p.setColor(QPalette::Disabled, QPalette::Text, dim);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, dim);
    return p;
}

QString styleSheet() {
    const PaletteState& s = paletteState();
    const QString sur = hexColor(s.surface);
    const QString bas = hexColor(s.base);
    const QString txt = hexColor(s.text);
    const QString bor = hexColor(s.border);
    const QString acc = hexColor(s.accent);
    const QString accDark = hexColor(s.accent.darker(125));
    const QString hov = hexColor(s.hover);
    const QString mut = hexColor(s.muted);
    const QString dis = hexColor(s.disabled);
    const QString toolBaseBg = s.hasSkin && s.backgroundPixmap.isNull() ? sur : bas;
    QString qss = QStringLiteral(R"QSS(
QToolTip {
    background-color: %5; color: %3;
    border: 1px solid %4; padding: 3px 5px;
}

QMainWindow { background: transparent; }

QMenuBar {
    background: %1; border-bottom: 1px solid %4; padding: 1px 4px;
}
QMenuBar::item { background: transparent; padding: 4px 10px; border-radius: 3px; color: %3; }
QMenuBar::item:selected { background: %6; color: #ffffff; }
QMenuBar#globalMenu { background: transparent; border: none; padding: 0; }
)QSS").arg(sur, bas, txt, bor, toolBaseBg, acc);
    // Bagian lama dengan warna tetap diganti pemetaan dinamis di bawah bila skin aktif.
    const QString fixed = QStringLiteral(R"QSS(

/* Popup QMenu digambar sepenuhnya oleh MenuStyle (QProxyStyle), bukan stylesheet.
   Jangan menambahkan aturan QMenu/QMenu::* di sini: stylesheet akan memakai
   QStyleSheetStyle dan menimpa panel, hover, centang, serta panah submenu. */

/* Latar toolbar digambar oleh MainWindow::paintEvent di dalam bentuk jendela.
   Latar kotak di sini akan membuat busur kedua di sudut atas dan tampak
   semi-transparan (masalah sudut pada bnote: hanya jendela yang menggambar). */
QFrame#toolbar {
    background: transparent; border: none; border-bottom: 1px solid #dfe5ea;
}

QFrame#lcd {
    background: #ffffff;
    border: none; border-radius: 10px;
}
QLabel#lcdIdle { color: #7a838e; font-size: 15px; font-weight: 600; background: transparent; }
QLabel#lcdTitle { color: #1e242b; font-size: 11px; font-weight: 600; background: transparent; }
QLabel#lcdSub { color: #5b6470; font-size: 9px; background: transparent; }
QLabel#time { color: #6c757d; font-size: 8px; background: transparent; }
QLabel#lcdBuffer { color: #7a838e; font-size: 9px; background: transparent; }
QLabel#lcdMono {
    color: #6c757d; font-size: 9px; background: transparent;
    font-family: "DejaVu Sans Mono";
}
QLabel#art { background: transparent; border: none; }
/* Dialog tanpa bingkai (Song Info, Add Station, Radio History): header dan tombol
   jendela mengikuti jendela utama. */
QDialog#appDialog { background: transparent; }
QFrame#appDialogFrame { background: #eef0f1; }
QFrame#appDialogHeader {
    background: #eef0f1;
    border: none; border-bottom: 1px solid #dfe5ea;
}
QLabel#appDialogTitle {
    color: #1e242b; font-size: 10.5pt; font-weight: 600; background: transparent;
}
QWidget#appDialogBody { background: transparent; }

/* Dialog Browse Radio: jendela tanpa bingkai, header sendiri, kontrol modern */
QDialog#radioBrowserDialog { background: transparent; }
QFrame#radioBrowseFrame { background: #eef0f1; }
QFrame#radioBrowseHeader {
    background: #eef0f1;
    border: none; border-bottom: 1px solid #dfe5ea;
}
QLabel#radioBrowseTitle {
    color: #1e242b; font-size: 10.5pt; font-weight: 600; background: transparent;
}

/* Panel kiri: sidebar daftar negara */
QFrame#radioCountryPanel {
    background: #eef0f1; border: none; border-right: 1px solid #dfe5ea;
}
QLabel#radioCountryHeader {
    color: #1e242b; font-size: 9.5pt; font-weight: 700; background: transparent;
}
QLineEdit#radioCountrySearch {
    background: #ffffff; border: 1px solid #dfe5ea; border-radius: 6px;
    padding: 0 8px; color: #1e242b; font-size: 9pt;
    selection-background-color: #3d8bfd;
}
QLineEdit#radioCountrySearch:focus { border-color: #8ab8f8; }
/* Latar opak: track scrollbar transparan butuh permukaan ter-paint di belakangnya. */
QListWidget#radioCountryList {
    background: #eef0f1; border: none; outline: 0;
    color: #2c3e50; font-size: 9pt;
}
QListWidget#radioCountryList::item {
    padding: 0 4px 0 8px; border-radius: 5px;
}
QListWidget#radioCountryList::item:hover { background: #e2e6ea; }
QListWidget#radioCountryList::item:selected {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #5b9bd5, stop:1 #3474b8);
    color: #ffffff;
}
QLineEdit#radioSearch {
    background: #ffffff; border: 1px solid #dfe5ea; border-radius: 16px;
    padding: 0 12px; color: #1e242b; font-size: 9pt;
    selection-background-color: #3d8bfd;
}
QLineEdit#radioSearch:focus { border-color: #8ab8f8; }

QPushButton#radioSearchButton {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #5b9bd5, stop:1 #3474b8);
    border: none; border-radius: 8px; color: #ffffff;
    font-weight: 700; font-size: 9pt; padding: 0 18px;
}
QPushButton#radioSearchButton:hover {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #6aa8e0, stop:1 #3d80c6);
}
QPushButton#radioSearchButton:pressed {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #4f8fc9, stop:1 #2f6cae);
}

QListWidget#radioBrowseList {
    background: #ffffff; border: 1px solid #dfe5ea; border-radius: 8px;
    outline: 0; padding: 0px;
}
QListWidget#radioBrowseList::item { border: none; }

/* Scrollbar ramping 8px untuk kedua daftar di dialog Browse Radio.
   Aturan lengkap di level dialog agar sidebar negara dan daftar stasiun seragam. */
QDialog#radioBrowserDialog QScrollBar:vertical {
    background: transparent;
    width: 8px;
    margin: 4px 2px 4px 0px;
    border: none;
}
QDialog#radioBrowserDialog QScrollBar::handle:vertical {
    background: rgba(60, 68, 78, 0.25);
    min-height: 28px;
    border-radius: 3px;
}
QDialog#radioBrowserDialog QScrollBar::handle:vertical:hover {
    background: rgba(60, 68, 78, 0.45);
}
QDialog#radioBrowserDialog QScrollBar::handle:vertical:pressed { background: #2b88d8; }
QDialog#radioBrowserDialog QScrollBar::add-page:vertical,
QDialog#radioBrowserDialog QScrollBar::sub-page:vertical {
    background: transparent;
}
QDialog#radioBrowserDialog QScrollBar::add-line:vertical,
QDialog#radioBrowserDialog QScrollBar::sub-line:vertical {
    width: 0px;
    height: 0px;
    background: none;
    border: none;
}
QDialog#radioBrowserDialog QAbstractScrollArea::corner { background: transparent; }

QLabel#radioRowTitle { color: #1e242b; font-size: 10pt; font-weight: 600; background: transparent; }
QLabel#radioRowMeta { color: #6b7280; font-size: 8.5pt; background: transparent; }
QLabel#radioCountryBadge {
    background: #eef0f1; color: #4b5563; border-radius: 4px;
    padding: 1px 4px; font-size: 7.5pt; font-weight: 700;
}

QPushButton#radioSave {
    background: #eef0f1; border: 1px solid #dfe5ea; border-radius: 14px;
    padding: 0 12px; color: #1e242b; font-size: 8.5pt; font-weight: 600;
}
QPushButton#radioSave:hover { background: #e2e6ea; border-color: #a9c4ef; }
QPushButton#radioSave:pressed { background: #d6dae0; }
QPushButton#radioSave[saved="true"], QPushButton#radioSave[saved="true"]:disabled {
    background: #eef0f1; border: 1px solid transparent; color: #3474b8; font-weight: 700;
}

QLabel#radioBrowseStatus { color: #6b7280; font-size: 8.5pt; background: transparent; }
QProgressBar#radioBrowseProgress { border: none; background: #dfe5ea; border-radius: 2px; }

QPushButton#radioPagePrev, QPushButton#radioPageNext {
    background: #eef0f1; border: 1px solid #dfe5ea; border-radius: 8px;
    color: #1e242b; font-size: 8.5pt; font-weight: 600; padding: 0 12px;
}
QPushButton#radioPagePrev:hover, QPushButton#radioPageNext:hover { background: #e2e6ea; }
QPushButton#radioPagePrev:pressed, QPushButton#radioPageNext:pressed { background: #d6dae0; }
QPushButton#radioPagePrev:disabled, QPushButton#radioPageNext:disabled {
    background: #e4e8ec; border-color: #dfe5ea; color: #a3aab3;
}
QProgressBar#radioBrowseProgress::chunk { background: #3d8bfd; border-radius: 2px; }

QSlider#seek::groove:horizontal { height: 3px; background: #dfe5ea; border-radius: 1px; }
QSlider#seek::sub-page:horizontal { background: #2b88d8; border-radius: 1px; }
QSlider#seek::add-page:horizontal { background: transparent; }
QSlider#seek::handle:horizontal {
    width: 7px; height: 7px; margin: -2px 0; border-radius: 3px; background: #2b88d8;
}
QSlider#seek:disabled::handle:horizontal { background: transparent; }

QSlider#volume::groove:horizontal { height: 3px; background: #dfe5ea; border-radius: 1px; }
QSlider#volume::sub-page:horizontal { background: #6f6f6f; border-radius: 1px; }
QSlider#volume::add-page:horizontal { background: transparent; }
QSlider#volume::handle:horizontal {
    width: 11px; height: 11px; margin: -5px 0; border-radius: 6px;
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #ffffff, stop:1 #dcdcdc);
    border: 1px solid #c2c2c2;
}

QLineEdit#search {
    background: #ffffff; border: 1px solid #dfe5ea; border-radius: 11px;
    padding: 2px 6px 2px 2px; min-height: 18px; selection-background-color: #3d8bfd;
}
QLineEdit#search:focus { border: 1px solid #8ab8f8; }

QSplitter::handle { background: #dfe5ea; }

QTreeWidget#sidebar {
    background: #eef0f1; border: none; border-right: 1px solid #dfe5ea; outline: 0;
    selection-background-color: #3d78c4;
    selection-color: #ffffff;
}
QTreeWidget#sidebar::item:selected, QTreeWidget#sidebar::item:selected:active, QTreeWidget#sidebar::item:selected:!active {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #5b9bd5, stop:1 #3474b8);
    color: #ffffff;
}
QTreeWidget#sidebar::item:hover:!selected {
    background: #e2e6ea;
}

QTableView#songs { border: none; outline: 0; }
QTableView#songs::item { outline: none; }
QTableView#songs::item:selected:active {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #5b9bd5, stop:1 #3474b8);
    color: #ffffff;
}
QTableView#songs::item:selected:!active {
    background: #e2e6ea;
    color: #1e242b;
}

/* Halaman grid & detail album */
QStackedWidget#contentStack { border: none; background: transparent; }
/* Latar opak: track QScrollBar transparan butuh permukaan ter-paint di belakangnya. */
QListView#albumGrid { border: none; outline: 0; background: #ffffff; }
QLabel#albumEmpty { color: #8a8f98; font-size: 13px; background: transparent; }

QLabel#albumDetailCover { border: none; background: transparent; }
QLabel#albumDetailTitle { color: #1f1f1f; font-size: 22px; font-weight: 600; background: transparent; }
QLabel#albumDetailArtist { color: #5c6370; font-size: 13px; background: transparent; }
QLabel#albumDetailSub { color: #8a8f98; font-size: 11px; background: transparent; }

/* Halaman Artists master-detail */
QListView#artistList { border: none; border-right: 1px solid #dfe5ea; outline: 0; background: #eef0f1; }
QWidget#artistDetailHost { background: #eef0f1; }
QLabel#artistDetailTitle { color: #1f1f1f; font-size: 20px; font-weight: 600; background: transparent; }
QLabel#artistDetailSub { color: #6b7280; font-size: 12px; background: transparent; }
/* Latar opak: track QScrollBar sengaja transparan, jadi area scrollbar butuh
   permukaan yang ter-paint di belakangnya agar tidak tampil hitam. */
QScrollArea#artistScroll { border: none; background: #eef0f1; }
QWidget#artistBlocksHost { background: transparent; }
QLabel#artistGroupLabel { color: #344054; background: transparent; }

QPushButton#albumBack {
    background: transparent; border: none; color: #3d8bfd;
    font-size: 12px; padding: 2px 0; text-align: left;
}
QPushButton#albumBack:hover { color: #1f6fe8; text-decoration: underline; }

QPushButton#albumPlay, QPushButton#albumShuffle {
    background: #ffffff; border: 1px solid #cfd4da; border-radius: 4px;
    padding: 5px 12px; color: #2b2b2b; font-size: 12px;
}
QPushButton#albumPlay:hover, QPushButton#albumShuffle:hover { background: #f2f6fd; border-color: #a9c4ef; }
QPushButton#albumPlay:pressed, QPushButton#albumShuffle:pressed { background: #e6eefb; }

QTableView#albumSongs { border: none; outline: 0; }

QFrame#statusbar {
    background: #eef0f1;
    border: none; border-top: 1px solid #dfe5ea;
    border-bottom-left-radius: 11px; border-bottom-right-radius: 11px;
}
QFrame#statusbar QLabel { color: #555555; background: transparent; }

/* Scrollbar ramping yang menyatu dengan tema terang */
QScrollBar:vertical {
    background: transparent;
    width: 10px;
    margin: 4px 2px 4px 0px;
    border: none;
}
QScrollBar::handle:vertical {
    background: rgba(60, 68, 78, 0.25);
    min-height: 32px;
    border-radius: 3px;
}
QScrollBar::handle:vertical:hover { background: rgba(60, 68, 78, 0.45); }
QScrollBar::handle:vertical:pressed { background: #2b88d8; }

QScrollBar:horizontal {
    background: transparent;
    height: 10px;
    margin: 0px 4px 2px 4px;
    border: none;
}
QScrollBar::handle:horizontal {
    background: rgba(60, 68, 78, 0.25);
    min-width: 32px;
    border-radius: 3px;
}
QScrollBar::handle:horizontal:hover { background: rgba(60, 68, 78, 0.45); }
QScrollBar::handle:horizontal:pressed { background: #2b88d8; }

QScrollBar::add-line, QScrollBar::sub-line {
    width: 0px;
    height: 0px;
    background: none;
    border: none;
}

QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical,
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal,
QAbstractScrollArea::corner {
    background: transparent;
}
)QSS");
    QString mapped = fixed;
    if (s.hasSkin) {
        auto rep = [&mapped](const QString& from, const QString& to) {
            mapped.replace(from, to, Qt::CaseInsensitive);
        };
        const QString accLight = hexColor(s.accent.lighter(115));
        const QString accHover1 = hexColor(s.accent.lighter(108));
        const QString accHover2 = hexColor(s.accent.darker(115));
        const QString accPress1 = hexColor(s.accent.lighter(102));
        const QString accPress2 = hexColor(s.accent.darker(130));
        // Aksen & seleksi
        rep(QStringLiteral("#3d8bfd"), acc);
        rep(QStringLiteral("#5b9bd5"), accLight);
        rep(QStringLiteral("#3474b8"), accDark);
        rep(QStringLiteral("#6aa8e0"), accHover1);
        rep(QStringLiteral("#3d80c6"), accHover2);
        rep(QStringLiteral("#4f8fc9"), accPress1);
        rep(QStringLiteral("#2f6cae"), accPress2);
        rep(QStringLiteral("#2b88d8"), acc);
        rep(QStringLiteral("#3d78c4"), acc);
        rep(QStringLiteral("#8ab8f8"), accLight);
        rep(QStringLiteral("#a9c4ef"), accLight);
        rep(QStringLiteral("#1f6fe8"), accDark);
        // Permukaan & teks
        rep(QStringLiteral("#ffffff"), bas);
        rep(QStringLiteral("#fbfcfe"), bas);
        rep(QStringLiteral("#f3f4f6"), sur);
        rep(QStringLiteral("#e8ebef"), hov);
        rep(QStringLiteral("#eef1f5"), hov);
        rep(QStringLiteral("#e9ecf0"), hov);
        rep(QStringLiteral("#f7f8fa"), sur);
        rep(QStringLiteral("#f2f4f7"), hov);
        rep(QStringLiteral("#eef4fb"), hov);
        rep(QStringLiteral("#e2ecf8"), hov);
        rep(QStringLiteral("#f2f6fd"), hov);
        rep(QStringLiteral("#e6eefb"), hov);
        rep(QStringLiteral("#dce5f0"), hov);
        rep(QStringLiteral("#d9d9d9"), hexColor(s.toolbarBottom));
        rep(QStringLiteral("#d0d0d0"), bor);
        rep(QStringLiteral("#cfcfcf"), bor);
        rep(QStringLiteral("#c6ccd4"), bor);
        rep(QStringLiteral("#e6e9ee"), bor);
        rep(QStringLiteral("#e5e7eb"), bor);
        rep(QStringLiteral("#e8ebef"), bor);
        rep(QStringLiteral("#1e242b"), txt);
        rep(QStringLiteral("#262626"), txt);
        rep(QStringLiteral("#2b2b2b"), txt);
        rep(QStringLiteral("#2c3e50"), txt);
        rep(QStringLiteral("#1f1f1f"), txt);
        rep(QStringLiteral("#344054"), txt);
        rep(QStringLiteral("#555555"), txt);
        rep(QStringLiteral("#5b6470"), mut);
        rep(QStringLiteral("#6c757d"), mut);
        rep(QStringLiteral("#6b7280"), mut);
        rep(QStringLiteral("#7a838e"), mut);
        rep(QStringLiteral("#8a8f98"), mut);
        rep(QStringLiteral("#a3aab3"), dis);
        rep(QStringLiteral("#4b5563"), txt);
        rep(QStringLiteral("#d3d3d3"), bor);
        rep(QStringLiteral("#d5d8dd"), bor);
        rep(QStringLiteral("#d2d6dc"), bor);
        rep(QStringLiteral("#d4dae2"), bor);
        rep(QStringLiteral("#c2c2c2"), bor);
        rep(QStringLiteral("#dcdcdc"), bor);
        rep(QStringLiteral("#bcbcbc"), bor);
        rep(QStringLiteral("#6f6f6f"), txt);
        rep(QStringLiteral("#d8dde5"), hov);
        rep(QStringLiteral("#f8fafc"), bas);
        rep(QStringLiteral("#e4e4e4"), bor);
        // Skin Winamp: paksa latar isi dari palet skin (tabel tanpa aturan
        // background hanya mengandalkan QPalette, delegate dapat tetap terang).
        mapped += QStringLiteral("\nQTableView#songs { background: %1; color: %2; gridline-color: %3; }\n")
                      .arg(bas, txt, bor);
        mapped += QStringLiteral("QHeaderView::section { background: %1; color: %2; border: none; border-bottom: 1px solid %3; }\n")
                      .arg(sur, txt, bor);
        mapped += QStringLiteral("QTreeWidget#sidebar { background: %1; color: %2; }\n").arg(sur, txt);
        mapped += QStringLiteral("QListView#albumGrid, QScrollArea#artistScroll, QWidget#artistDetailHost { background: %1; color: %2; }\n").arg(bas, txt);
        mapped += QStringLiteral("QFrame#statusbar QLabel { color: %1; }\n").arg(txt);
    }
    // Gradien toolbar/statusbar mengikuti warna palet aktif (pola pdf:
    // panel menggambar latarnya sendiri di stylesheet).
    mapped.replace(QStringLiteral("%toolbarTop"), hexColor(s.toolbarTop));
    mapped.replace(QStringLiteral("%toolbarBottom"), hexColor(s.toolbarBottom));
    mapped.replace(QStringLiteral("%statusTop"), hexColor(s.statusTop));
    mapped.replace(QStringLiteral("%statusBottom"), hexColor(s.statusBottom));
    qss += mapped;
    return qss;
}

QIcon nowPlayingIcon(bool playing) {
    const Glyph g = playing ? Glyph::SpeakerHigh : Glyph::Pause;
    QIcon icon;
    icon.addPixmap(glyphPixmap(g, 14, QColor(0x2b, 0x88, 0xd8)), QIcon::Normal);
    icon.addPixmap(glyphPixmap(g, 14, Qt::white), QIcon::Selected);
    return icon;
}

QIcon nowPlayingIconDim(bool playing) {
    const Glyph g = playing ? Glyph::SpeakerHigh : Glyph::Pause;
    const QPixmap pm = glyphPixmap(g, 14, QColor(0x55, 0x55, 0x55));
    QIcon icon;
    icon.addPixmap(pm, QIcon::Normal);
    icon.addPixmap(pm, QIcon::Selected);
    return icon;
}

QIcon sidebarIcon(Glyph glyph) {
    QIcon icon;
    icon.addPixmap(glyphPixmap(glyph, 16, QColor(0x6e, 0x76, 0x82)), QIcon::Normal);
    icon.addPixmap(glyphPixmap(glyph, 16, kAccent), QIcon::Selected);
    return icon;
}

QImage placeholderCover(int px) {
    QImage img(px, px, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient g(0, 0, 0, px);
    g.setColorAt(0, QColor(0xee, 0xee, 0xee));
    g.setColorAt(1, QColor(0xd2, 0xd2, 0xd4));
    p.fillRect(img.rect(), g);
    const qreal m = px * 0.24;
    paintGlyph(p, Glyph::Note, QRectF(m, m, px - 2 * m, px - 2 * m), QColor(0xa6, 0xa8, 0xad));
    return img;
}

QIcon breezeIcon(const char* name) {
    return QIcon::fromTheme(QString::fromLatin1(name));
}

QIcon appIcon() {
    QIcon icon;
    const QStringList candidates = {
        QStringLiteral("packaging/bmusic.png"),
        QStringLiteral("../packaging/bmusic.png"),
        QStringLiteral("/usr/share/icons/hicolor/512x512/apps/bmusic.png"),
    };
    for (const QString& c : candidates) {
        if (QFile::exists(c)) {
            QPixmap pm(c);
            if (!pm.isNull()) {
                for (int sz : {16, 24, 32, 48, 64, 128, 256, 512}) {
                    icon.addPixmap(pm.scaled(sz, sz, Qt::KeepAspectRatio, Qt::SmoothTransformation));
                }
                return icon;
            }
        }
    }
    for (int sz : {16, 24, 32, 48, 64, 128, 256}) {
        QPixmap pm(sz, sz);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        QLinearGradient g(0, 0, 0, sz);
        g.setColorAt(0, QColor(0x6f, 0xb1, 0xff));
        g.setColorAt(1, QColor(0x2a, 0x6b, 0xe0));
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawRoundedRect(QRectF(0, 0, sz, sz), sz * 0.22, sz * 0.22);
        const qreal m = sz * 0.16;
        paintGlyph(p, Glyph::Note, QRectF(m, m, sz - 2 * m, sz - 2 * m), Qt::white);
        icon.addPixmap(pm);
    }
    return icon;
}

QString coverTooltipHtml(const Track& t, const QImage& cover) {
    // QToolTip menerima rich text; sampul disimpan sementara di cache aplikasi.
    const QString dir = QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation))
                            .filePath(QStringLiteral("hover-covers"));
    QDir().mkpath(dir);
    const QByteArray key = QCryptographicHash::hash(t.path.toUtf8(), QCryptographicHash::Sha1).toHex();
    const QString imagePath = QDir(dir).filePath(QString::fromLatin1(key) + QStringLiteral(".png"));

    QImage img = cover.isNull() ? placeholderCover(96) : cover;
    img.scaled(96, 96, Qt::KeepAspectRatio, Qt::SmoothTransformation).save(imagePath, "PNG");

    QString sub;
    if (!t.artist.isEmpty() && !t.album.isEmpty()) sub = t.artist + QStringLiteral(" — ") + t.album;
    else sub = t.artist.isEmpty() ? t.album : t.artist;
    const QString time = t.durationMs > 0 ? formatDuration(t.durationMs) : QString();

    return QStringLiteral(
               "<div style='white-space:nowrap'><table><tr>"
               "<td><img src='%1' width='96' height='96'></td>"
               "<td valign='middle' style='padding-left:8px'><b>%2</b><br>%3<br><span style='color:#777'>%4</span></td>"
               "</tr></table></div>")
        .arg(QUrl::fromLocalFile(imagePath).toString(QUrl::FullyEncoded),
             t.title.toHtmlEscaped(), sub.toHtmlEscaped(), time.toHtmlEscaped());
}

QString formatDuration(qint64 ms) {
    if (ms < 0) ms = 0;
    const qint64 total = ms / 1000;
    const qint64 h = total / 3600;
    const qint64 m = (total / 60) % 60;
    const qint64 s = total % 60;
    if (h > 0) {
        return QStringLiteral("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2").arg(m).arg(s, 2, 10, QLatin1Char('0'));
}

QString formatTotals(int count, qint64 ms, qint64 bytes) {
    const QLocale loc;
    const double sec = double(ms) / 1000.0;
    QString dur;
    if (sec < 3600.0) {
        dur = QStringLiteral("%1 min").arg(qint64(sec / 60.0 + 0.5));
    } else if (sec < 86400.0) {
        dur = QStringLiteral("%1 hr").arg(loc.toString(sec / 3600.0, 'f', 1));
    } else {
        dur = QStringLiteral("%1 days").arg(loc.toString(sec / 86400.0, 'f', 1));
    }

    QString size;
    const double b = double(bytes);
    if (b >= 1024.0 * 1024.0 * 1024.0) {
        size = QStringLiteral("%1 GB").arg(loc.toString(b / (1024.0 * 1024.0 * 1024.0), 'f', 2));
    } else if (b >= 1024.0 * 1024.0) {
        size = QStringLiteral("%1 MB").arg(loc.toString(b / (1024.0 * 1024.0), 'f', 1));
    } else {
        size = QStringLiteral("%1 KB").arg(loc.toString(b / 1024.0, 'f', 0));
    }
    const QString songs = count == 1 ? QStringLiteral("song") : QStringLiteral("songs");
    return QStringLiteral("%1 %2, %3, %4").arg(loc.toString(count), songs, dur, size);
}

QString formatAlbumTotals(int albums, int songs, qint64 ms) {
    const QLocale loc;
    const double sec = qMax<qint64>(0, ms) / 1000.0;
    const QString dur = sec < 3600.0 ? QStringLiteral("%1 min").arg(qint64(sec / 60.0 + 0.5))
                                     : QStringLiteral("%1 hr").arg(loc.toString(sec / 3600.0, 'f', 1));
    const QString albumWord = albums == 1 ? QStringLiteral("album") : QStringLiteral("albums");
    const QString songWord = songs == 1 ? QStringLiteral("song") : QStringLiteral("songs");
    return QStringLiteral("%1 %2, %3 %4, %5")
        .arg(loc.toString(albums), albumWord, loc.toString(songs), songWord, dur);
}

QString formatArtistTotals(int artists, int songs, qint64 ms) {
    const QLocale loc;
    const double sec = qMax<qint64>(0, ms) / 1000.0;
    const QString dur = sec < 3600.0 ? QStringLiteral("%1 min").arg(qint64(sec / 60.0 + 0.5))
                                     : QStringLiteral("%1 hr").arg(loc.toString(sec / 3600.0, 'f', 1));
    const QString artistWord = artists == 1 ? QStringLiteral("artist") : QStringLiteral("artists");
    const QString songWord = songs == 1 ? QStringLiteral("song") : QStringLiteral("songs");
    return QStringLiteral("%1 %2, %3 %4, %5")
        .arg(loc.toString(artists), artistWord, loc.toString(songs), songWord, dur);
}

QString formatGenreTotals(int genres, int songs, qint64 ms) {
    const QLocale loc;
    const double sec = qMax<qint64>(0, ms) / 1000.0;
    const QString dur = sec < 3600.0 ? QStringLiteral("%1 min").arg(qint64(sec / 60.0 + 0.5))
                                     : QStringLiteral("%1 hr").arg(loc.toString(sec / 3600.0, 'f', 1));
    const QString genreWord = genres == 1 ? QStringLiteral("genre") : QStringLiteral("genres");
    const QString songWord = songs == 1 ? QStringLiteral("song") : QStringLiteral("songs");
    return QStringLiteral("%1 %2, %3 %4, %5")
        .arg(loc.toString(genres), genreWord, loc.toString(songs), songWord, dur);
}

}  // namespace Theme
