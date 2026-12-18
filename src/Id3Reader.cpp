#include "Id3Reader.h"

#include <QFile>
#include <QFileInfo>

#include <cstring>

namespace {

// ---------------------------------------------------------------- tabel genre ID3v1
constexpr const char* kGenres[] = {
    "Blues", "Classic Rock", "Country", "Dance", "Disco", "Funk", "Grunge", "Hip-Hop", "Jazz", "Metal",
    "New Age", "Oldies", "Other", "Pop", "R&B", "Rap", "Reggae", "Rock", "Techno", "Industrial",
    "Alternative", "Ska", "Death Metal", "Pranks", "Soundtrack", "Euro-Techno", "Ambient", "Trip-Hop", "Vocal", "Jazz+Funk",
    "Fusion", "Trance", "Classical", "Instrumental", "Acid", "House", "Game", "Sound Clip", "Gospel", "Noise",
    "Alternative Rock", "Bass", "Soul", "Punk", "Space", "Meditative", "Instrumental Pop", "Instrumental Rock", "Ethnic", "Gothic",
    "Darkwave", "Techno-Industrial", "Electronic", "Pop-Folk", "Eurodance", "Dream", "Southern Rock", "Comedy", "Cult", "Gangsta",
    "Top 40", "Christian Rap", "Pop/Funk", "Jungle", "Native American", "Cabaret", "New Wave", "Psychedelic", "Rave", "Showtunes",
    "Trailer", "Lo-Fi", "Tribal", "Acid Punk", "Acid Jazz", "Polka", "Retro", "Musical", "Rock & Roll", "Hard Rock"};
constexpr int kGenreCount = int(sizeof(kGenres) / sizeof(kGenres[0]));

inline quint32 synchsafe(const uchar* p) {
    return (quint32(p[0] & 0x7F) << 21) | (quint32(p[1] & 0x7F) << 14) | (quint32(p[2] & 0x7F) << 7) | quint32(p[3] & 0x7F);
}
inline quint32 be32(const uchar* p) {
    return (quint32(p[0]) << 24) | (quint32(p[1]) << 16) | (quint32(p[2]) << 8) | quint32(p[3]);
}
inline quint32 be24(const uchar* p) {
    return (quint32(p[0]) << 16) | (quint32(p[1]) << 8) | quint32(p[2]);
}

QString genreName(int n) {
    return (n >= 0 && n < kGenreCount) ? QString::fromLatin1(kGenres[n]) : QString();
}

// "(17)Rock", "(17)", "17" atau teks bebas.
QString parseGenre(QString s) {
    s = s.trimmed();
    while (s.startsWith(QLatin1Char('('))) {
        const int close = s.indexOf(QLatin1Char(')'));
        if (close < 0) break;
        const QString inner = s.mid(1, close - 1);
        const QString rest = s.mid(close + 1).trimmed();
        bool ok = false;
        const int n = inner.toInt(&ok);
        if (ok) return rest.isEmpty() ? genreName(n) : rest;
        if (inner == QLatin1String("RX") || inner == QLatin1String("CR")) {
            s = rest;
            continue;
        }
        break;
    }
    bool ok = false;
    const int n = s.toInt(&ok);
    return ok ? genreName(n) : s;
}

// Dekode string ID3 sesuai byte encoding (0 Latin1, 1 UTF-16+BOM, 2 UTF-16BE, 3 UTF-8).
QString decodeString(const QByteArray& b, int enc) {
    QString s;
    if (enc == 1 || enc == 2) {
        bool bigEndian = (enc == 2);
        int start = 0;
        if (b.size() >= 2) {
            const uchar b0 = uchar(b[0]);
            const uchar b1 = uchar(b[1]);
            if (b0 == 0xFF && b1 == 0xFE) {
                bigEndian = false;
                start = 2;
            } else if (b0 == 0xFE && b1 == 0xFF) {
                bigEndian = true;
                start = 2;
            }
        }
        s.reserve((b.size() - start) / 2);
        for (int i = start; i + 1 < b.size(); i += 2) {
            const uchar hi = uchar(b[bigEndian ? i : i + 1]);
            const uchar lo = uchar(b[bigEndian ? i + 1 : i]);
            const ushort u = ushort((hi << 8) | lo);
            if (u == 0) break;
            s.append(QChar(u));
        }
        return s;
    }
    s = QString::fromUtf8(b);
    // Banyak tagger menandai UTF-8 sebagai Latin1; bila bukan UTF-8 valid, anggap Latin1.
    if (enc != 3 && s.contains(QChar::ReplacementCharacter)) s = QString::fromLatin1(b);
    const int z = s.indexOf(QChar(0));
    if (z >= 0) s.truncate(z);
    return s;
}

QString textFrame(const QByteArray& d) {
    if (d.isEmpty()) return {};
    return decodeString(d.mid(1), uchar(d[0])).trimmed();
}

int leadingYear(const QString& s) {
    const QString t = s.trimmed().left(4);
    bool ok = false;
    const int y = t.toInt(&ok);
    return (ok && y > 0) ? y : 0;
}

// ---------------------------------------------------------------- ID3v2
struct FrameRef {
    QString id;
    qint64 pos = 0;
    qint64 size = 0;
    quint8 flags2 = 0;  // byte flag kedua frame (v2.3/v2.4)
};

QString canonicalId(const QString& id, int major) {
    if (major != 2) return id;
    static const struct {
        const char* v22;
        const char* v23;
    } map[] = {{"TT2", "TIT2"}, {"TP1", "TPE1"}, {"TP2", "TPE2"}, {"TAL", "TALB"},
               {"TCO", "TCON"}, {"TYE", "TYER"}, {"TRK", "TRCK"}, {"PIC", "APIC"}};
    for (const auto& m : map) {
        if (id == QLatin1String(m.v22)) return QString::fromLatin1(m.v23);
    }
    return id;
}

class TagWalker {
public:
    explicit TagWalker(QFile& f) : m_f(f) { parseHeader(); }

    bool valid() const { return m_valid; }
    int major() const { return m_major; }
    qint64 audioStart() const { return m_audioStart; }

    bool next(FrameRef& fr) {
        if (!m_valid) return false;
        const int hdr = (m_major == 2) ? 6 : 10;
        if (m_pos + hdr > m_end) return false;
        if (!m_f.seek(m_pos)) return false;
        const QByteArray h = m_f.read(hdr);
        if (h.size() < hdr || h[0] == 0) return false;  // padding / akhir
        const int idLen = (m_major == 2) ? 3 : 4;
        for (int i = 0; i < idLen; ++i) {
            const char c = h[i];
            if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return false;
        }
        const uchar* p = reinterpret_cast<const uchar*>(h.constData());
        quint32 sz;
        if (m_major == 2) sz = be24(p + 3);
        else if (m_major == 3) sz = be32(p + 4);
        else sz = synchsafe(p + 4);
        fr.id = QString::fromLatin1(h.constData(), idLen);
        fr.flags2 = (m_major >= 3) ? p[9] : 0;
        fr.pos = m_pos + hdr;
        fr.size = sz;
        if (fr.pos + fr.size > m_end) return false;
        m_pos = fr.pos + fr.size;
        return true;
    }

    // Isi frame (maks. maxBytes), sudah di-de-unsync. Kosong bila terkompresi/terenkripsi.
    QByteArray read(const FrameRef& fr, qint64 maxBytes) {
        qint64 skip = 0;
        bool unsync = m_unsync;
        if (m_major == 3) {
            if (fr.flags2 & 0xC0) return {};  // kompresi / enkripsi
            if (fr.flags2 & 0x20) skip += 1;  // grouping
        } else if (m_major == 4) {
            if (fr.flags2 & 0x0C) return {};  // kompresi / enkripsi
            if (fr.flags2 & 0x40) skip += 1;  // grouping
            if (fr.flags2 & 0x01) skip += 4;  // data length indicator
            if (fr.flags2 & 0x02) unsync = true;
        }
        const qint64 n = qMin(fr.size - skip, maxBytes);
        if (n <= 0) return {};
        if (!m_f.seek(fr.pos + skip)) return {};
        QByteArray d = m_f.read(n);
        if (unsync) d.replace(QByteArray("\xFF\x00", 2), QByteArray("\xFF", 1));
        return d;
    }

private:
    void parseHeader() {
        m_f.seek(0);
        const QByteArray h = m_f.read(10);
        if (h.size() < 10 || !h.startsWith("ID3")) return;
        const uchar* p = reinterpret_cast<const uchar*>(h.constData());
        const int major = p[3];
        const int flags = p[5];
        const qint64 size = synchsafe(p + 6);
        const bool footer = (major == 4) && (flags & 0x10);
        m_end = qMin<qint64>(10 + size, m_f.size());
        m_audioStart = 10 + size + (footer ? 10 : 0);
        if (major < 2 || major > 4) return;
        if (major == 2 && (flags & 0x40)) return;  // kompresi v2.2 tidak didukung
        m_major = major;
        m_unsync = (flags & 0x80) != 0;
        m_pos = 10;
        if ((flags & 0x40) && major >= 3) {  // extended header
            const QByteArray e = m_f.read(4);
            if (e.size() == 4) {
                const uchar* q = reinterpret_cast<const uchar*>(e.constData());
                const qint64 es = (major == 4) ? qint64(synchsafe(q)) : qint64(be32(q)) + 4;
                m_pos = 10 + es;
            }
        }
        m_valid = true;
    }

    QFile& m_f;
    bool m_valid = false;
    bool m_unsync = false;
    int m_major = 0;
    qint64 m_pos = 0;
    qint64 m_end = 0;
    qint64 m_audioStart = 0;
};

QImage parseApic(const QByteArray& d, bool v22, int* picType) {
    if (d.size() < 8) return {};
    const int enc = uchar(d[0]);
    int pos = 1;
    if (v22) {
        pos += 3;  // format gambar 3 huruf
    } else {
        const int z = d.indexOf('\0', pos);
        if (z < 0) return {};
        pos = z + 1;
    }
    if (pos >= d.size()) return {};
    *picType = uchar(d[pos]);
    ++pos;
    if (enc == 1 || enc == 2) {
        while (pos + 1 < d.size() && !(d[pos] == 0 && d[pos + 1] == 0)) pos += 2;
        pos += 2;
    } else {
        const int z = d.indexOf('\0', pos);
        if (z < 0) return {};
        pos = z + 1;
    }
    if (pos >= d.size()) return {};
    return QImage::fromData(reinterpret_cast<const uchar*>(d.constData()) + pos, int(d.size() - pos));
}

// ---------------------------------------------------------------- MPEG
struct FrameHeader {
    bool mpeg1 = false;
    int layer = 0;
    int bitrate = 0;  // kbps
    int sampleRate = 0;
    int samples = 0;  // sampel per frame
    int frameLen = 0;
    bool mono = false;
};

bool parseHeader(const uchar* p, FrameHeader& h) {
    if (p[0] != 0xFF || (p[1] & 0xE0) != 0xE0) return false;
    const int verBits = (p[1] >> 3) & 3;
    const int layerBits = (p[1] >> 1) & 3;
    const int brIdx = (p[2] >> 4) & 0xF;
    const int srIdx = (p[2] >> 2) & 3;
    if (verBits == 1 || layerBits == 0 || brIdx == 0 || brIdx == 15 || srIdx == 3) return false;

    static const int br1[3][15] = {
        {0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448},
        {0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384},
        {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320}};
    static const int br2[2][15] = {
        {0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256},
        {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160}};
    static const int sr[3][3] = {{44100, 48000, 32000}, {22050, 24000, 16000}, {11025, 12000, 8000}};

    h.mpeg1 = (verBits == 3);
    h.layer = 4 - layerBits;
    h.bitrate = h.mpeg1 ? br1[h.layer - 1][brIdx] : br2[h.layer == 1 ? 0 : 1][brIdx];
    h.sampleRate = sr[verBits == 3 ? 0 : (verBits == 2 ? 1 : 2)][srIdx];
    h.samples = h.layer == 1 ? 384 : ((h.layer == 2 || h.mpeg1) ? 1152 : 576);
    const int padding = (p[2] >> 1) & 1;
    h.frameLen = (h.layer == 1) ? (12 * h.bitrate * 1000 / h.sampleRate + padding) * 4
                                : (h.samples / 8) * h.bitrate * 1000 / h.sampleRate + padding;
    h.mono = ((p[3] >> 6) & 3) == 3;
    return h.bitrate > 0 && h.sampleRate > 0 && h.frameLen > 4;
}

qint64 mpegDuration(QFile& f, qint64 audioStart, qint64 audioEnd) {
    if (audioStart < 0 || audioStart >= audioEnd) return 0;
    if (!f.seek(audioStart)) return 0;
    const QByteArray buf = f.read(qMin<qint64>(96 * 1024, audioEnd - audioStart));
    const uchar* d = reinterpret_cast<const uchar*>(buf.constData());
    const int n = int(buf.size());

    for (int i = 0; i + 4 <= n; ++i) {
        if (d[i] != 0xFF) continue;
        FrameHeader h;
        if (!parseHeader(d + i, h)) continue;
        const int nxt = i + h.frameLen;
        if (nxt + 4 <= n) {  // validasi frame berikutnya agar tidak tertipu sync palsu
            FrameHeader h2;
            if (!parseHeader(d + nxt, h2) || h2.sampleRate != h.sampleRate || h2.layer != h.layer) continue;
        }

        qint64 frames = 0;
        const int side = h.mpeg1 ? (h.mono ? 17 : 32) : (h.mono ? 9 : 17);
        const int xo = i + 4 + side;
        if (xo + 12 <= n && (std::memcmp(d + xo, "Xing", 4) == 0 || std::memcmp(d + xo, "Info", 4) == 0)) {
            if (be32(d + xo + 4) & 1) frames = be32(d + xo + 8);
        }
        if (frames == 0) {
            const int vo = i + 4 + 32;
            if (vo + 18 <= n && std::memcmp(d + vo, "VBRI", 4) == 0) frames = be32(d + vo + 14);
        }
        if (frames > 0) return frames * h.samples * 1000 / h.sampleRate;
        return (audioEnd - (audioStart + i)) * 8 / h.bitrate;  // CBR: bit / kbps = ms
    }
    return 0;
}

QString v1String(const QByteArray& b) {
    const int z = b.indexOf('\0');
    return QString::fromLatin1(z >= 0 ? b.left(z) : b).trimmed();
}

// ======================================================================
// Pembaca metadata multi-format (FLAC, Ogg/Opus, WAV, MP4/M4A, WMA/ASF,
// WebM/Matroska, AAC-ADTS). Semua pembaca bekerja langsung pada berkas yang
// di-map: tidak ada salinan seluruh lagu ke memori dan tidak ada proses luar.
// ======================================================================

inline quint16 rle16(const uchar* p) { return quint16(p[0] | (quint16(p[1]) << 8)); }
inline quint16 rbe16(const uchar* p) { return quint16((quint16(p[0]) << 8) | p[1]); }
inline quint32 rle32(const uchar* p) {
    return quint32(p[0]) | (quint32(p[1]) << 8) | (quint32(p[2]) << 16) | (quint32(p[3]) << 24);
}
inline quint64 rle64(const uchar* p) {
    return quint64(rle32(p)) | (quint64(rle32(p + 4)) << 32);
}
inline quint64 rbe64(const uchar* p) {
    return (quint64(be32(p)) << 32) | quint64(be32(p + 4));
}
inline bool inBounds(qint64 size, qint64 pos, qint64 len) {
    return pos >= 0 && len >= 0 && pos <= size && len <= size - pos;
}

QString decodeUtf8(const uchar* p, qint64 n) {
    QString s = QString::fromUtf8(reinterpret_cast<const char*>(p), int(n));
    const int z = s.indexOf(QChar(0));
    return (z >= 0 ? s.left(z) : s).trimmed();
}

QString decodeLatin1(const uchar* p, qint64 n) {
    QString s = QString::fromLatin1(reinterpret_cast<const char*>(p), int(n));
    const int z = s.indexOf(QChar(0));
    return (z >= 0 ? s.left(z) : s).trimmed();
}

QString decodeLocal(const uchar* p, qint64 n) {
    QString s = decodeUtf8(p, n);
    if (s.contains(QChar::ReplacementCharacter)) s = decodeLatin1(p, n);
    return s;
}

QString decodeUtf16le(const uchar* p, qint64 n) {
    QString s;
    s.reserve(int(qMin<qint64>(n / 2, 1 << 20)));
    for (qint64 i = 0; i + 1 < n; i += 2) {
        const ushort u = ushort(p[i] | (ushort(p[i + 1]) << 8));
        if (u == 0) break;
        s.append(QChar(u));
    }
    return s.trimmed();
}

QString decodeUtf16be(const uchar* p, qint64 n) {
    QString s;
    s.reserve(int(qMin<qint64>(n / 2, 1 << 20)));
    for (qint64 i = 0; i + 1 < n; i += 2) {
        const ushort u = ushort((ushort(p[i]) << 8) | p[i + 1]);
        if (u == 0) break;
        s.append(QChar(u));
    }
    return s.trimmed();
}

int yearFromText(const QString& text) {
    const QString s = text.trimmed();
    for (int i = 0; i + 4 <= s.size(); ++i) {
        bool ok = false;
        const int y = s.mid(i, 4).toInt(&ok);
        if (ok && y >= 1000 && y <= 9999) return y;
    }
    return 0;
}

int trackFromText(const QString& text) {
    const QString s = text.trimmed();
    int n = 0;
    bool any = false;
    for (const QChar c : s) {
        if (c.isDigit()) {
            any = true;
            n = n * 10 + c.digitValue();
            if (n > 9999) break;
        } else if (any) {
            break;
        }
    }
    return any ? n : 0;
}

void addArtist(QString& target, const QString& value) {
    const QString v = value.trimmed();
    if (v.isEmpty()) return;
    if (target.isEmpty()) target = v;
    else if (!target.contains(v)) target += QStringLiteral(", ") + v;
}

qint64 id3v2TotalSize(const uchar* d, qint64 n) {
    if (n < 10 || std::memcmp(d, "ID3", 3) != 0) return 0;
    const int major = d[3];
    const int flags = d[5];
    const qint64 size = synchsafe(d + 6);
    const bool footer = (major == 4) && (flags & 0x10);
    return qMin<qint64>(n, 10 + size + (footer ? 10 : 0));
}

// ID3v2 dari buffer memori (dipakai untuk chunk "id3 " di WAV dan tag AAC ADTS).
bool parseId3v2Memory(const uchar* d, qint64 n, Id3Info& info, QImage* coverOut) {
    if (n < 10 || std::memcmp(d, "ID3", 3) != 0) return false;
    const int major = d[3];
    if (major < 2 || major > 4) return false;
    const int flags = d[5];
    const qint64 tagEnd = qMin<qint64>(n, 10 + synchsafe(d + 6));
    qint64 pos = 10;
    if ((flags & 0x40) && major >= 3) {
        if (pos + 4 > tagEnd) return false;
        const qint64 ext = (major == 4) ? qint64(synchsafe(d + pos)) : qint64(be32(d + pos)) + 4;
        pos += ext;
    }
    const bool globalUnsync = (flags & 0x80) != 0;
    const int hdr = (major == 2) ? 6 : 10;
    const int idLen = (major == 2) ? 3 : 4;
    QString artist2;
    bool any = false;

    while (pos + hdr <= tagEnd) {
        if (d[pos] == 0) break;
        bool validId = true;
        for (int i = 0; i < idLen; ++i) {
            const char c = char(d[pos + i]);
            if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) {
                validId = false;
                break;
            }
        }
        if (!validId) break;

        const QString rawId = QString::fromLatin1(reinterpret_cast<const char*>(d + pos), idLen);
        qint64 size = 0;
        if (major == 2) size = be24(d + pos + 3);
        else if (major == 3) size = be32(d + pos + 4);
        else size = synchsafe(d + pos + 4);
        const quint8 flag2 = (major >= 3) ? d[pos + 9] : 0;
        const qint64 frameStart = pos + hdr;
        const qint64 frameEnd = frameStart + size;
        if (size < 0 || frameEnd > tagEnd) break;

        qint64 skip = 0;
        bool unsync = globalUnsync;
        if (major == 3) {
            if (flag2 & 0xC0) { pos = frameEnd; continue; }
            if (flag2 & 0x20) skip += 1;
        } else if (major == 4) {
            if (flag2 & 0x0C) { pos = frameEnd; continue; }
            if (flag2 & 0x40) skip += 1;
            if (flag2 & 0x01) skip += 4;
            if (flag2 & 0x02) unsync = true;
        }
        qint64 dataStart = frameStart + skip;
        qint64 dataLen = frameEnd - dataStart;
        if (dataLen < 0) { pos = frameEnd; continue; }

        QByteArray data(reinterpret_cast<const char*>(d + dataStart), int(dataLen));
        if (unsync) data.replace(QByteArray("\xFF\x00", 2), QByteArray("\xFF", 1));

        const QString id = canonicalId(rawId, major);
        if (!id.isEmpty() && id.at(0) == QLatin1Char('T')) {
            const QString value = textFrame(data);
            if (id == QLatin1String("TIT2")) { if (!value.isEmpty()) { info.title = value; any = true; } }
            else if (id == QLatin1String("TPE1")) { if (!value.isEmpty()) { addArtist(info.artist, value); any = true; } }
            else if (id == QLatin1String("TPE2")) { if (!value.isEmpty()) artist2 = value; }
            else if (id == QLatin1String("TALB")) { if (!value.isEmpty()) { info.album = value; any = true; } }
            else if (id == QLatin1String("TCON")) { if (!value.isEmpty()) { info.genre = parseGenre(value); any = true; } }
            else if (id == QLatin1String("TYER") || id == QLatin1String("TDRC")) {
                if (info.year == 0) { info.year = yearFromText(value); if (info.year) any = true; }
            } else if (id == QLatin1String("TRCK")) {
                info.trackNo = trackFromText(value);
                if (info.trackNo) any = true;
            }
        } else if (id == QLatin1String("APIC") && coverOut) {
            int type = 0;
            const QImage img = parseApic(data, major == 2, &type);
            if (!img.isNull()) {
                if (coverOut->isNull() || type == 3) *coverOut = img;
                any = true;
            }
        }
        pos = frameEnd;
    }
    if (info.artist.isEmpty() && !artist2.isEmpty()) info.artist = artist2;
    return any;
}

struct FlacPicture {
    int type = 0;
    QByteArray mime;
    QByteArray data;
};

bool parseFlacPicture(const uchar* p, qint64 n, FlacPicture& out) {
    qint64 pos = 0;
    if (pos + 8 > n) return false;
    out.type = int(be32(p + pos));
    pos += 4;
    const quint32 mimeLen = be32(p + pos);
    pos += 4;
    if (!inBounds(n, pos, mimeLen)) return false;
    out.mime = QByteArray(reinterpret_cast<const char*>(p + pos), int(mimeLen));
    pos += mimeLen;
    if (pos + 4 > n) return false;
    const quint32 descLen = be32(p + pos);
    pos += 4;
    if (!inBounds(n, pos, descLen) || pos + descLen + 20 > n) return false;
    pos += descLen + 16;  // lewati deskripsi + width/height/depth/colors
    const quint32 dataLen = be32(p + pos);
    pos += 4;
    if (!inBounds(n, pos, dataLen)) return false;
    out.data = QByteArray(reinterpret_cast<const char*>(p + pos), int(dataLen));
    return !out.data.isEmpty();
}

void applyVorbisField(const QString& key, const QString& value, Id3Info& info,
                      QList<FlacPicture>* pictures) {
    if (value.isEmpty()) return;
    if (key == QLatin1String("TITLE")) info.title = value;
    else if (key == QLatin1String("ARTIST")) addArtist(info.artist, value);
    else if (key == QLatin1String("ALBUM")) info.album = value;
    else if (key == QLatin1String("GENRE")) info.genre = value;
    else if (key == QLatin1String("ALBUMARTIST") || key == QLatin1String("ALBUM ARTIST")) {
        if (info.artist.isEmpty()) info.artist = value;
    } else if (key == QLatin1String("DATE") || key == QLatin1String("YEAR") ||
               key == QLatin1String("ORIGINALDATE")) {
        if (info.year == 0) info.year = yearFromText(value);
    } else if (key == QLatin1String("TRACKNUMBER") || key == QLatin1String("TRACK")) {
        if (info.trackNo == 0) info.trackNo = trackFromText(value);
    } else if (pictures && (key == QLatin1String("METADATA_BLOCK_PICTURE") ||
                            key == QLatin1String("COVERART"))) {
        QByteArray decoded = QByteArray::fromBase64(value.toLatin1());
        if (decoded.isEmpty()) return;
        FlacPicture pic;
        if (key == QLatin1String("METADATA_BLOCK_PICTURE")) {
            const uchar* dp = reinterpret_cast<const uchar*>(decoded.constData());
            if (!parseFlacPicture(dp, decoded.size(), pic)) return;
        } else {
            pic.type = 3;
            pic.data = decoded;
        }
        pictures->append(pic);
    }
}

// Blok Vorbis Comment: vendor length + vendor + jumlah komentar + KEY=value.
void parseVorbisComments(const uchar* p, qint64 n, Id3Info& info, QList<FlacPicture>* pictures) {
    qint64 pos = 0;
    if (pos + 4 > n) return;
    const quint32 vendorLen = rle32(p + pos);
    pos += 4;
    if (!inBounds(n, pos, vendorLen)) return;
    pos += vendorLen;
    if (pos + 4 > n) return;
    const quint32 count = rle32(p + pos);
    pos += 4;
    for (quint32 i = 0; i < count && pos + 4 <= n; ++i) {
        const quint32 len = rle32(p + pos);
        pos += 4;
        if (!inBounds(n, pos, len)) break;
        const QByteArray entry(reinterpret_cast<const char*>(p + pos), int(len));
        pos += len;
        const int eq = entry.indexOf('=');
        if (eq <= 0) continue;
        const QString key = QString::fromLatin1(entry.left(eq)).trimmed().toUpper();
        const QString value = decodeUtf8(reinterpret_cast<const uchar*>(entry.constData()) + eq + 1,
                                         entry.size() - eq - 1);
        applyVorbisField(key, value, info, pictures);
    }
}

QImage imageFromPictureList(const QList<FlacPicture>& pictures) {
    QImage best;
    for (const FlacPicture& pic : pictures) {
        if (pic.data.isEmpty()) continue;
        const QImage img = QImage::fromData(pic.data);
        if (img.isNull()) continue;
        if (pic.type == 3) return img;  // front cover
        if (best.isNull()) best = img;
    }
    return best;
}

bool readFlacFile(const uchar* d, qint64 n, Id3Info& info, QImage* coverOut) {
    qint64 pos = 0;
    const qint64 id3Size = id3v2TotalSize(d, n);
    if (id3Size > 0) {
        parseId3v2Memory(d, id3Size, info, coverOut);
        pos = id3Size;
    }
    if (pos + 4 > n || std::memcmp(d + pos, "fLaC", 4) != 0) {
        const qint64 limit = qMin<qint64>(n, qint64(4) << 20);
        qint64 found = -1;
        for (qint64 i = 0; i + 4 <= limit; ++i) {
            if (std::memcmp(d + i, "fLaC", 4) == 0) { found = i; break; }
        }
        if (found < 0) return false;
        pos = found;
    }
    pos += 4;

    QList<FlacPicture> pictures;
    quint32 sampleRate = 0;
    quint64 totalSamples = 0;

    while (pos + 4 <= n) {
        const uchar header = d[pos];
        const bool last = (header & 0x80) != 0;
        const int type = header & 0x7F;
        const qint64 len = be24(d + pos + 1);
        pos += 4;
        if (!inBounds(n, pos, len)) break;
        const uchar* block = d + pos;

        if (type == 0 && len >= 34) {  // STREAMINFO
            sampleRate = (quint32(block[10]) << 12) | (quint32(block[11]) << 4) | (block[12] >> 4);
            totalSamples = (quint64(block[13] & 0x0F) << 32) | be32(block + 14);
        } else if (type == 4) {  // VORBIS_COMMENT
            parseVorbisComments(block, len, info, &pictures);
        } else if (type == 6) {  // PICTURE
            FlacPicture pic;
            if (parseFlacPicture(block, len, pic)) pictures.append(pic);
        }

        pos += len;
        if (last) break;
    }

    if (sampleRate > 0 && totalSamples > 0)
        info.durationMs = qint64(totalSamples * 1000 / sampleRate);
    if (coverOut) *coverOut = imageFromPictureList(pictures);
    return true;
}

qint64 lastOggGranule(const uchar* d, qint64 n) {
    const qint64 window = qMin<qint64>(n, qint64(256) << 10);
    const qint64 start = n - window;
    for (qint64 pos = n - 27; pos >= start; --pos) {
        if (std::memcmp(d + pos, "OggS", 4) != 0) continue;
        const int segments = d[pos + 26];
        if (!inBounds(n, pos, 27 + segments)) continue;
        const quint64 granule = rle64(d + pos + 6);
        if (granule != Q_UINT64_C(0xFFFFFFFFFFFFFFFF)) return qint64(granule & Q_UINT64_C(0x7FFFFFFFFFFFFFFF));
    }
    return 0;
}

bool readOggFile(const uchar* d, qint64 n, Id3Info& info, QImage* coverOut) {
    QList<QByteArray> packets;
    qint64 pos = 0;
    QByteArray current;
    while (pos + 27 <= n && packets.size() < 4) {
        if (std::memcmp(d + pos, "OggS", 4) != 0) {
            qint64 next = -1;
            const qint64 limit = qMin<qint64>(n - 4, pos + (qint64(1) << 20));
            for (qint64 i = pos + 1; i <= limit; ++i) {
                if (std::memcmp(d + i, "OggS", 4) == 0) { next = i; break; }
            }
            if (next < 0) break;
            pos = next;
            continue;
        }
        const int segments = d[pos + 26];
        const qint64 headerLen = 27 + segments;
        if (!inBounds(n, pos, headerLen)) break;
        qint64 dataPos = pos + headerLen;
        for (int i = 0; i < segments; ++i) {
            const int lacing = d[pos + 27 + i];
            if (!inBounds(n, dataPos, lacing)) { pos = n; break; }
            current.append(reinterpret_cast<const char*>(d + dataPos), lacing);
            dataPos += lacing;
            if (lacing < 255) {
                packets.append(current);
                current.clear();
                if (packets.size() >= 4) break;
            }
        }
        pos = dataPos;
    }
    if (packets.isEmpty()) return false;

    bool isOpus = false;
    bool isSpeex = false;
    quint32 sampleRate = 0;
    quint32 preSkip = 0;
    const QByteArray& first = packets.first();
    const uchar* fp = reinterpret_cast<const uchar*>(first.constData());
    const qint64 fn = first.size();
    if (first.startsWith("OpusHead")) {
        isOpus = true;
        sampleRate = 48000;
        if (fn >= 12) preSkip = rle16(fp + 10);
    } else if (fn >= 16 && fp[0] == 0x01 && std::memcmp(fp + 1, "vorbis", 6) == 0) {
        sampleRate = rle32(fp + 12);  // ISO Vorbis: sample rate di offset 12
    } else if (first.startsWith("Speex   ") && fn >= 40) {
        isSpeex = true;
        sampleRate = rle32(fp + 36);
    } else if (first.startsWith("\x7f" "FLAC")) {
        sampleRate = 0;  // Ogg FLAC: biarkan durasi dari backend pemutar
    }

    QList<FlacPicture> pictures;
    for (int i = 1; i < packets.size(); ++i) {
        const QByteArray& pkt = packets.at(i);
        const uchar* p = reinterpret_cast<const uchar*>(pkt.constData());
        const qint64 len = pkt.size();
        if (isOpus && pkt.startsWith("OpusTags") && len >= 8) {
            parseVorbisComments(p + 8, len - 8, info, &pictures);
        } else if (!isOpus && len >= 7 && p[0] == 0x03 && std::memcmp(p + 1, "vorbis", 6) == 0) {
            parseVorbisComments(p + 7, len - 7, info, &pictures);
        } else if (isSpeex && i == 1) {
            // Paket komentar Speex tidak memakai magic; langsung vendor+komentar.
            parseVorbisComments(p, len, info, &pictures);
        }
    }

    const qint64 granule = lastOggGranule(d, n);
    if (granule > 0 && sampleRate > 0) {
        qint64 samples = granule - qint64(preSkip);
        if (samples < 0) samples = granule;
        info.durationMs = samples * 1000 / sampleRate;
    }
    if (coverOut) *coverOut = imageFromPictureList(pictures);
    return true;
}

void applyInfoField(const char* id, const QByteArray& value, Id3Info& info, QImage* coverOut) {
    const QString s = decodeLocal(reinterpret_cast<const uchar*>(value.constData()), value.size());
    if (s.isEmpty() && std::memcmp(id, "id3 ", 4) != 0) return;
    if (std::memcmp(id, "INAM", 4) == 0) info.title = s;
    else if (std::memcmp(id, "IART", 4) == 0) addArtist(info.artist, s);
    else if (std::memcmp(id, "IPRD", 4) == 0) info.album = s;
    else if (std::memcmp(id, "IGNR", 4) == 0) info.genre = s;
    else if (std::memcmp(id, "ICRD", 4) == 0) info.year = yearFromText(s);
    else if (std::memcmp(id, "ITRK", 4) == 0 || std::memcmp(id, "IPRT", 4) == 0)
        info.trackNo = trackFromText(s);
    else if (std::memcmp(id, "id3 ", 4) == 0 || std::memcmp(id, "ID3 ", 4) == 0) {
        parseId3v2Memory(reinterpret_cast<const uchar*>(value.constData()), value.size(), info, coverOut);
    }
}

bool readWavFile(const uchar* d, qint64 n, Id3Info& info, QImage* coverOut) {
    if (n < 12 || std::memcmp(d, "RIFF", 4) != 0 || std::memcmp(d + 8, "WAVE", 4) != 0)
        return false;
    qint64 pos = 12;
    quint32 byteRate = 0;
    qint64 dataSize = 0;
    while (pos + 8 <= n) {
        const char* id = reinterpret_cast<const char*>(d + pos);
        const quint32 len = rle32(d + pos + 4);
        const qint64 dataPos = pos + 8;
        if (!inBounds(n, dataPos, len)) break;
        if (std::memcmp(id, "fmt ", 4) == 0 && len >= 12) {
            byteRate = rle32(d + dataPos + 8);
        } else if (std::memcmp(id, "data", 4) == 0) {
            dataSize = len;
        } else if (std::memcmp(id, "LIST", 4) == 0 && len >= 4 &&
                   std::memcmp(d + dataPos, "INFO", 4) == 0) {
            qint64 sub = dataPos + 4;
            const qint64 listEnd = dataPos + len;
            while (sub + 8 <= listEnd) {
                const char* sid = reinterpret_cast<const char*>(d + sub);
                const quint32 slen = rle32(d + sub + 4);
                const qint64 sdata = sub + 8;
                if (!inBounds(listEnd, sdata, slen)) break;
                applyInfoField(sid, QByteArray(reinterpret_cast<const char*>(d + sdata), int(slen)),
                               info, coverOut);
                sub = sdata + slen + (slen & 1);
            }
        } else if ((std::memcmp(id, "id3 ", 4) == 0 || std::memcmp(id, "ID3 ", 4) == 0) &&
                   coverOut) {
            parseId3v2Memory(d + dataPos, len, info, coverOut);
        }
        pos = dataPos + len + (len & 1);
        if (pos <= dataPos) break;
    }
    if (byteRate > 0 && dataSize > 0) info.durationMs = dataSize * 1000 / byteRate;
    return true;
}

// ---------------------------------------------------------------- MP4 / M4A
struct Mp4Atom {
    qint64 pos = 0;
    qint64 size = 0;
    qint64 dataOff = 0;
    qint64 dataLen = 0;
    uchar type[4] = {0, 0, 0, 0};
};

bool mp4Next(const uchar* d, qint64 n, qint64& pos, qint64 end, Mp4Atom& atom) {
    if (pos < 0 || pos + 8 > end || end > n) return false;
    quint64 size = be32(d + pos);
    qint64 header = 8;
    if (size == 1) {
        if (pos + 16 > end) return false;
        size = rbe64(d + pos + 8);
        header = 16;
    } else if (size == 0) {
        size = quint64(end - pos);
    }
    if (size < quint64(header) || qint64(size) > end - pos) return false;
    atom.pos = pos;
    atom.size = qint64(size);
    atom.dataOff = pos + header;
    atom.dataLen = qint64(size) - header;
    std::memcpy(atom.type, d + pos + 4, 4);
    pos += qint64(size);
    return true;
}

bool mp4Type(const Mp4Atom& atom, const char* type) {
    return std::memcmp(atom.type, type, 4) == 0;
}

void parseMp4Ilst(const uchar* d, qint64 n, qint64 pos, qint64 end, Id3Info& info, QImage* coverOut) {
    Mp4Atom item;
    while (mp4Next(d, n, pos, end, item)) {
        Mp4Atom child;
        qint64 childPos = item.dataOff;
        const qint64 childEnd = item.dataOff + item.dataLen;
        while (mp4Next(d, n, childPos, childEnd, child)) {
            if (!mp4Type(child, "data") || child.dataLen < 8) continue;
            const quint32 valueType = be32(d + child.dataOff);
            const qint64 payload = child.dataOff + 8;
            const qint64 len = child.dataLen - 8;
            if (len <= 0) continue;
            const uchar* p = d + payload;
            const auto text = [&]() {
                return valueType == 2 ? decodeUtf16be(p, len) : decodeUtf8(p, len);
            };

            if (mp4Type(item, "\xA9nam")) info.title = text();
            else if (mp4Type(item, "\xA9" "ART")) addArtist(info.artist, text());
            else if (mp4Type(item, "aART")) {
                if (info.artist.isEmpty()) info.artist = text();
            } else if (mp4Type(item, "\xA9" "alb")) info.album = text();
            else if (mp4Type(item, "\xA9" "gen")) info.genre = text();
            else if (mp4Type(item, "\xA9" "day")) info.year = yearFromText(text());
            else if (mp4Type(item, "gnre")) {
                if (len >= 2) info.genre = genreName(int(rbe16(p)) - 1);
            } else if (mp4Type(item, "trkn")) {
                if (len >= 4) info.trackNo = int(rbe16(p + 2));
            } else if (mp4Type(item, "covr") && coverOut) {
                const QImage img = QImage::fromData(p, int(len));
                if (!img.isNull()) *coverOut = img;
            }
        }
    }
}

void parseMp4Mvhd(const uchar* d, const Mp4Atom& atom, Id3Info& info) {
    if (atom.dataLen < 20) return;
    const uchar* p = d + atom.dataOff;
    const int version = p[0];
    quint32 timescale = 0;
    quint64 duration = 0;
    if (version == 1) {
        if (atom.dataLen < 32) return;
        timescale = be32(p + 20);
        duration = rbe64(p + 24);
    } else {
        timescale = be32(p + 12);
        duration = be32(p + 16);
    }
    if (timescale > 0 && duration > 0)
        info.durationMs = qint64(static_cast<long double>(duration) * 1000.0L / timescale);
}

void parseMp4Walk(const uchar* d, qint64 n, qint64 pos, qint64 end, int depth,
                  Id3Info& info, QImage* coverOut) {
    if (depth > 10) return;
    Mp4Atom atom;
    while (mp4Next(d, n, pos, end, atom)) {
        if (mp4Type(atom, "mvhd")) {
            parseMp4Mvhd(d, atom, info);
        } else if (mp4Type(atom, "ilst")) {
            parseMp4Ilst(d, n, atom.dataOff, atom.dataOff + atom.dataLen, info, coverOut);
        } else if (mp4Type(atom, "moov") || mp4Type(atom, "trak") || mp4Type(atom, "mdia") ||
                   mp4Type(atom, "minf") || mp4Type(atom, "stbl") || mp4Type(atom, "udta") ||
                   mp4Type(atom, "meta") || mp4Type(atom, "edts") || mp4Type(atom, "dinf")) {
            const qint64 childStart = atom.dataOff + (mp4Type(atom, "meta") ? 4 : 0);
            if (childStart <= atom.dataOff + atom.dataLen)
                parseMp4Walk(d, n, childStart, atom.dataOff + atom.dataLen, depth + 1, info, coverOut);
        }
    }
}

bool readMp4File(const uchar* d, qint64 n, Id3Info& info, QImage* coverOut) {
    if (n < 12) return false;
    bool ftyp = false;
    for (qint64 i = 0; i + 12 <= qMin<qint64>(n, 4096); ++i) {
        if (std::memcmp(d + i + 4, "ftyp", 4) == 0) { ftyp = true; break; }
    }
    if (!ftyp && !(n >= 8 && (std::memcmp(d + 4, "moov", 4) == 0 ||
                              std::memcmp(d + 4, "mdat", 4) == 0 ||
                              std::memcmp(d + 4, "free", 4) == 0)))
        return false;
    parseMp4Walk(d, n, 0, n, 0, info, coverOut);
    return true;
}

// ---------------------------------------------------------------- WMA / ASF
const uchar kAsfHeaderGuid[16] = {0x30, 0x26, 0xB2, 0x75, 0x8E, 0x66, 0xCF, 0x11,
                                  0xA6, 0xD9, 0x00, 0xAA, 0x00, 0x62, 0xCE, 0x6C};
const uchar kAsfFilePropsGuid[16] = {0xA1, 0xDC, 0xAB, 0x8C, 0x47, 0xA9, 0xCF, 0x11,
                                     0x8E, 0xE4, 0x00, 0xC0, 0x0C, 0x20, 0x53, 0x65};
const uchar kAsfContentDescGuid[16] = {0x33, 0x26, 0xB2, 0x75, 0x8E, 0x66, 0xCF, 0x11,
                                       0xA6, 0xD9, 0x00, 0xAA, 0x00, 0x62, 0xCE, 0x6C};
const uchar kAsfExtendedDescGuid[16] = {0x40, 0xA4, 0xD0, 0xD2, 0x07, 0xE3, 0xD2, 0x11,
                                        0x97, 0xF0, 0x00, 0xA0, 0xC9, 0x5E, 0xA8, 0x50};
const uchar kAsfHeaderExtGuid[16] = {0xB5, 0x03, 0xBF, 0x5F, 0x2E, 0xA9, 0xCF, 0x11,
                                     0x8E, 0xE3, 0x00, 0xC0, 0x0C, 0x20, 0x53, 0x65};

bool guidEq(const uchar* a, const uchar* b) { return std::memcmp(a, b, 16) == 0; }

void parseAsfContentDescription(const uchar* p, qint64 n, Id3Info& info) {
    if (n < 10) return;
    const quint16 lens[5] = {rle16(p), rle16(p + 2), rle16(p + 4), rle16(p + 6), rle16(p + 8)};
    qint64 pos = 10;
    QString values[5];
    for (int i = 0; i < 5; ++i) {
        if (!inBounds(n, pos, lens[i])) return;
        values[i] = decodeUtf16le(p + pos, lens[i]);
        pos += lens[i];
    }
    if (!values[0].isEmpty()) info.title = values[0];
    addArtist(info.artist, values[1]);
}

bool parseWmPicture(const uchar* p, qint64 n, QImage* coverOut) {
    if (!coverOut || n < 5) return false;
    const int type = p[0];
    quint32 dataLen = rle32(p + 1);
    qint64 pos = 5;
    // MIME UTF-16LE diakhiri NUL
    qint64 start = pos;
    while (pos + 1 < n && !(p[pos] == 0 && p[pos + 1] == 0)) pos += 2;
    QString mime = decodeUtf16le(p + start, pos - start);
    if (pos + 1 < n) pos += 2;
    // Deskripsi UTF-16LE diakhiri NUL
    start = pos;
    while (pos + 1 < n && !(p[pos] == 0 && p[pos + 1] == 0)) pos += 2;
    if (pos + 1 < n) pos += 2;
    if (dataLen > quint32(n - pos)) dataLen = quint32(n - pos);
    if (dataLen == 0) return false;
    const QImage img = QImage::fromData(p + pos, int(dataLen));
    if (img.isNull()) return false;
    if (coverOut->isNull() || type == 3) *coverOut = img;
    (void)mime;
    return true;
}

void parseAsfExtendedDescription(const uchar* p, qint64 n, Id3Info& info, QImage* coverOut) {
    if (n < 2) return;
    const quint16 count = rle16(p);
    qint64 pos = 2;
    for (quint16 i = 0; i < count && pos + 2 <= n; ++i) {
        const quint16 nameLen = rle16(p + pos);
        pos += 2;
        if (!inBounds(n, pos, nameLen)) return;
        const QString name = decodeUtf16le(p + pos, nameLen);
        pos += nameLen;
        if (pos + 4 > n) return;
        const quint16 valueType = rle16(p + pos);
        pos += 2;
        const quint16 valueLen = rle16(p + pos);
        pos += 2;
        if (!inBounds(n, pos, valueLen)) return;
        const uchar* value = p + pos;
        pos += valueLen;

        const QString key = name.trimmed().toLower();
        if (key == QLatin1String("wm/albumtitle")) info.album = decodeUtf16le(value, valueLen);
        else if (key == QLatin1String("wm/genre")) info.genre = decodeUtf16le(value, valueLen);
        else if (key == QLatin1String("wm/year") || key == QLatin1String("year") ||
                 key == QLatin1String("date"))
            info.year = yearFromText(decodeUtf16le(value, valueLen));
        else if (key == QLatin1String("wm/tracknumber"))
            info.trackNo = trackFromText(decodeUtf16le(value, valueLen));
        else if (key == QLatin1String("wm/albumartist")) {
            if (info.artist.isEmpty()) info.artist = decodeUtf16le(value, valueLen);
        } else if (key == QLatin1String("wm/picture")) {
            parseWmPicture(value, valueLen, coverOut);
        } else if (key == QLatin1String("wm/title")) {
            if (info.title.isEmpty()) info.title = decodeUtf16le(value, valueLen);
        }
        (void)valueType;
    }
}

void parseAsfObject(const uchar* guid, const uchar* p, qint64 n, Id3Info& info, QImage* coverOut) {
    if (guidEq(guid, kAsfFilePropsGuid)) {
        if (n >= 64) {
            const quint64 play = rle64(p + 40);
            const quint64 preroll = rle64(p + 56);
            if (play > 0) {
                qint64 ms = qint64(play / 10000);
                ms -= qint64(preroll);
                info.durationMs = qMax<qint64>(0, ms);
            }
        }
    } else if (guidEq(guid, kAsfContentDescGuid)) {
        parseAsfContentDescription(p, n, info);
    } else if (guidEq(guid, kAsfExtendedDescGuid)) {
        parseAsfExtendedDescription(p, n, info, coverOut);
    } else if (guidEq(guid, kAsfHeaderExtGuid)) {
        // Reserved GUID (16) + reserved WORD (2) + reserved DWORD (4), lalu objek bersarang.
        qint64 pos = 22;
        while (pos + 24 <= n) {
            const uchar* childGuid = p + pos;
            const quint64 size = rle64(p + pos + 16);
            if (size < 24 || quint64(n - pos) < size) break;
            parseAsfObject(childGuid, p + pos + 24, qint64(size) - 24, info, coverOut);
            pos += qint64(size);
        }
    }
}

bool readAsfFile(const uchar* d, qint64 n, Id3Info& info, QImage* coverOut) {
    if (n < 30 || !guidEq(d, kAsfHeaderGuid)) return false;
    quint64 headerSize = rle64(d + 16);
    if (headerSize > quint64(n) || headerSize < 30) headerSize = quint64(n);
    const quint32 objects = rle32(d + 24);
    qint64 pos = 30;
    for (quint32 i = 0; i < objects && pos + 24 <= qint64(headerSize); ++i) {
        const uchar* guid = d + pos;
        const quint64 size = rle64(d + pos + 16);
        if (size < 24 || quint64(qint64(headerSize) - pos) < size) break;
        parseAsfObject(guid, d + pos + 24, qint64(size) - 24, info, coverOut);
        pos += qint64(size);
    }
    return true;
}

// ---------------------------------------------------------------- WebM / Matroska
int ebmlVintLength(uchar first) {
    for (int i = 1; i <= 8; ++i) {
        if (first & (0x80 >> (i - 1))) return i;
    }
    return 0;
}

bool ebmlElement(const uchar* d, qint64 n, qint64& pos, qint64 end, quint64& id,
                 qint64& dataOff, qint64& dataEnd) {
    if (pos >= end || end > n) return false;
    const int idLen = ebmlVintLength(d[pos]);
    if (idLen <= 0 || pos + idLen >= end) return false;
    quint64 idValue = 0;
    for (int i = 0; i < idLen; ++i) idValue = (idValue << 8) | d[pos + i];
    const qint64 sizePos = pos + idLen;
    const int sizeLen = ebmlVintLength(d[sizePos]);
    if (sizeLen <= 0 || sizePos + sizeLen > end) return false;

    quint64 size = d[sizePos] & (0xFF >> sizeLen);
    bool unknown = size == (quint64(1) << (7 * sizeLen)) - 1;
    for (int i = 1; i < sizeLen; ++i) size = (size << 8) | d[sizePos + i];
    unknown = unknown || size == ((quint64(1) << (7 * sizeLen)) - 1);

    const qint64 start = sizePos + sizeLen;
    qint64 finish = unknown ? end : start + qint64(size);
    if (finish < start || finish > end) return false;
    id = idValue;
    dataOff = start;
    dataEnd = finish;
    pos = finish;
    return true;
}

quint64 ebmlUInt(const uchar* p, qint64 n) {
    quint64 v = 0;
    for (qint64 i = 0; i < n && i < 8; ++i) v = (v << 8) | p[i];
    return v;
}

double ebmlFloat(const uchar* p, qint64 n) {
    if (n == 4) {
        const quint32 bits = be32(p);
        float f = 0;
        std::memcpy(&f, &bits, sizeof(f));
        return f;
    }
    if (n == 8) {
        const quint64 bits = rbe64(p);
        double v = 0;
        std::memcpy(&v, &bits, sizeof(v));
        return v;
    }
    return 0;
}

void applyMatroskaTag(const QString& rawName, const QString& value, Id3Info& info) {
    if (value.isEmpty()) return;
    const QString name = rawName.trimmed().toUpper();
    if (name == QLatin1String("TITLE")) info.title = value;
    else if (name == QLatin1String("ARTIST")) addArtist(info.artist, value);
    else if (name == QLatin1String("ALBUM")) info.album = value;
    else if (name == QLatin1String("GENRE")) info.genre = value;
    else if (name == QLatin1String("DATE_RELEASED") || name == QLatin1String("DATE") ||
             name == QLatin1String("YEAR") || name == QLatin1String("ORIGINAL_RELEASE_DATE"))
        info.year = yearFromText(value);
    else if (name == QLatin1String("PART_NUMBER") || name == QLatin1String("TRACKNUMBER") ||
             name == QLatin1String("TRACK"))
        info.trackNo = trackFromText(value);
    else if (name == QLatin1String("ALBUM_ARTIST") || name == QLatin1String("ALBUMARTIST")) {
        if (info.artist.isEmpty()) info.artist = value;
    }
}

void parseMatroskaSimpleTag(const uchar* d, qint64 n, qint64 pos, qint64 end, Id3Info& info) {
    QString name;
    QString value;
    quint64 id = 0;
    qint64 off = 0;
    qint64 elemEnd = 0;
    while (ebmlElement(d, n, pos, end, id, off, elemEnd)) {
        if (id == 0x45A3) {  // TagName
            name = decodeUtf8(d + off, elemEnd - off);
        } else if (id == 0x4487) {  // TagString
            value = decodeUtf8(d + off, elemEnd - off);
        } else if (id == 0x67C8) {  // SimpleTag bersarang
            parseMatroskaSimpleTag(d, n, off, elemEnd, info);
        }
    }
    if (!name.isEmpty()) applyMatroskaTag(name, value, info);
}

void parseMatroskaAttachment(const uchar* d, qint64 n, qint64 pos, qint64 end, QImage* coverOut) {
    QString name;
    QString mime;
    QByteArray data;
    quint64 id = 0;
    qint64 off = 0;
    qint64 elemEnd = 0;
    while (ebmlElement(d, n, pos, end, id, off, elemEnd)) {
        if (id == 0x466E) name = decodeUtf8(d + off, elemEnd - off);
        else if (id == 0x4660) mime = decodeUtf8(d + off, elemEnd - off).toLower();
        else if (id == 0x465C)
            data = QByteArray(reinterpret_cast<const char*>(d + off), int(elemEnd - off));
    }
    if (!coverOut || data.isEmpty()) return;
    const bool imageMime = mime.startsWith(QLatin1String("image/"));
    const bool coverName = name.contains(QLatin1String("cover"), Qt::CaseInsensitive) ||
                           name.contains(QLatin1String("front"), Qt::CaseInsensitive) ||
                           name.contains(QLatin1String("folder"), Qt::CaseInsensitive);
    if (imageMime || coverName) {
        const QImage img = QImage::fromData(data);
        if (!img.isNull() && coverOut->isNull()) *coverOut = img;
    }
}

void parseMatroskaWalk(const uchar* d, qint64 n, qint64 pos, qint64 end, int depth,
                       Id3Info& info, quint64& timecodeScale, double& durationTicks,
                       bool& haveDuration, QImage* coverOut) {
    if (depth > 16) return;
    quint64 id = 0;
    qint64 off = 0;
    qint64 elemEnd = 0;
    while (ebmlElement(d, n, pos, end, id, off, elemEnd)) {
        switch (id) {
        case 0x18538067:  // Segment
        case 0x1549A966:  // Info
        case 0x1254C367:  // Tags
        case 0x7373:      // Tag
        case 0x1941A469:  // Attachments
            parseMatroskaWalk(d, n, off, elemEnd, depth + 1, info, timecodeScale, durationTicks,
                              haveDuration, coverOut);
            break;
        case 0x2AD7B1:  // TimecodeScale
            timecodeScale = ebmlUInt(d + off, elemEnd - off);
            if (timecodeScale == 0) timecodeScale = 1000000;
            break;
        case 0x4489:  // Duration
            durationTicks = ebmlFloat(d + off, elemEnd - off);
            haveDuration = true;
            break;
        case 0x7BA9:  // Info/Title
            if (info.title.isEmpty()) info.title = decodeUtf8(d + off, elemEnd - off);
            break;
        case 0x67C8:  // SimpleTag
            parseMatroskaSimpleTag(d, n, off, elemEnd, info);
            break;
        case 0x61A7:  // AttachedFile
            parseMatroskaAttachment(d, n, off, elemEnd, coverOut);
            break;
        default:
            break;
        }
    }
}

bool readMatroskaFile(const uchar* d, qint64 n, Id3Info& info, QImage* coverOut) {
    if (n < 4 || d[0] != 0x1A || d[1] != 0x45 || d[2] != 0xDF || d[3] != 0xA3) return false;
    quint64 timecodeScale = 1000000;
    double durationTicks = 0;
    bool haveDuration = false;
    parseMatroskaWalk(d, n, 0, n, 0, info, timecodeScale, durationTicks, haveDuration, coverOut);
    if (haveDuration && durationTicks > 0)
        info.durationMs = qint64(durationTicks * double(timecodeScale) / 1000000.0);
    return true;
}

// ---------------------------------------------------------------- AAC ADTS
qint64 adtsDuration(const uchar* d, qint64 n, qint64 start) {
    static const int rates[13] = {96000, 88200, 64000, 48000, 44100, 32000, 24000,
                                  22050, 16000, 12000, 11025, 8000,  7350};
    qint64 pos = qMax<qint64>(0, start);
    int sampleRate = 0;
    qint64 samples = 0;
    while (pos + 7 <= n) {
        if (d[pos] != 0xFF || (d[pos + 1] & 0xF0) != 0xF0) {
            ++pos;
            continue;
        }
        const int srIndex = (d[pos + 2] >> 2) & 0x0F;
        if (srIndex >= 13) { ++pos; continue; }
        const int frameLen = ((d[pos + 3] & 0x03) << 11) | (int(d[pos + 4]) << 3) |
                             (d[pos + 5] >> 5);
        if (frameLen < 7) { ++pos; continue; }
        if (sampleRate == 0) sampleRate = rates[srIndex];
        const int blocks = d[pos + 6] & 0x03;
        samples += qint64(1024) * (blocks + 1);
        pos += frameLen;
    }
    return sampleRate > 0 ? samples * 1000 / sampleRate : 0;
}

bool readAacFile(const uchar* d, qint64 n, Id3Info& info, QImage* coverOut) {
    const qint64 id3 = id3v2TotalSize(d, n);
    if (id3 > 0) parseId3v2Memory(d, id3, info, coverOut);
    const qint64 duration = adtsDuration(d, n, id3);
    if (duration > 0) info.durationMs = duration;
    return true;
}

// ---------------------------------------------------------------- map berkas
class MappedFile {
public:
    MappedFile() = default;
    ~MappedFile() { close(); }
    MappedFile(const MappedFile&) = delete;
    MappedFile& operator=(const MappedFile&) = delete;

    bool open(const QString& path) {
        close();
        m_file.setFileName(path);
        if (!m_file.open(QIODevice::ReadOnly)) return false;
        m_size = m_file.size();
        if (m_size <= 0) return true;
        m_data = m_file.map(0, m_size);
        return m_data != nullptr;
    }

    void close() {
        if (m_data) {
            m_file.unmap(m_data);
            m_data = nullptr;
        }
        if (m_file.isOpen()) m_file.close();
        m_size = 0;
    }

    const uchar* data() const { return m_data; }
    qint64 size() const { return m_size; }
    bool isOpen() const { return m_file.isOpen(); }

private:
    QFile m_file;
    uchar* m_data = nullptr;
    qint64 m_size = 0;
};

bool hasSuffix(const QString& suffix, std::initializer_list<const char*> values) {
    for (const char* value : values) {
        if (suffix == QLatin1String(value)) return true;
    }
    return false;
}

Id3Info readMp3File(const QString& path);
QImage coverMp3File(const QString& path);

bool readAny(const QString& path, Id3Info& info, QImage* coverOut) {
    const QString suffix = QFileInfo(path).suffix().toLower();

    if (hasSuffix(suffix, {"mp3", "mp2", "mp1", "mpa"})) {
        info = readMp3File(path);
        if (coverOut) *coverOut = coverMp3File(path);
        return true;
    }

    MappedFile file;
    if (!file.open(path)) return false;
    const uchar* d = file.data();
    const qint64 n = file.size();
    if (!d || n <= 0) return false;

    bool handled = false;
    const bool flacMagic = n >= 4 && std::memcmp(d, "fLaC", 4) == 0;
    const bool oggMagic = n >= 4 && std::memcmp(d, "OggS", 4) == 0;
    const bool riffMagic = n >= 12 && std::memcmp(d, "RIFF", 4) == 0;
    const bool asfMagic = n >= 16 && guidEq(d, kAsfHeaderGuid);
    const bool mkvMagic = n >= 4 && d[0] == 0x1A && d[1] == 0x45 && d[2] == 0xDF && d[3] == 0xA3;

    if (suffix == QLatin1String("flac") || flacMagic) {
        handled = readFlacFile(d, n, info, coverOut);
    } else if (hasSuffix(suffix, {"ogg", "oga", "opus", "spx"}) || oggMagic) {
        handled = readOggFile(d, n, info, coverOut);
    } else if (suffix == QLatin1String("wav") || riffMagic) {
        handled = readWavFile(d, n, info, coverOut);
    } else if (hasSuffix(suffix, {"m4a", "m4b", "m4r", "mp4"}) ||
               (n >= 12 && std::memcmp(d + 4, "ftyp", 4) == 0)) {
        handled = readMp4File(d, n, info, coverOut);
    } else if (hasSuffix(suffix, {"wma", "asf"}) || asfMagic) {
        handled = readAsfFile(d, n, info, coverOut);
    } else if (hasSuffix(suffix, {"webm", "weba", "mka"}) || mkvMagic) {
        handled = readMatroskaFile(d, n, info, coverOut);
    } else if (suffix == QLatin1String("aac")) {
        handled = readAacFile(d, n, info, coverOut);
    } else if (n >= 3 && std::memcmp(d, "ID3", 3) == 0) {
        // AAC-ADTS/format lain yang memakai tag ID3v2 di awal berkas.
        handled = readAacFile(d, n, info, coverOut);
    }

    if (handled) {
        if (info.sizeBytes <= 0) info.sizeBytes = QFileInfo(path).size();
        return true;
    }
    return false;
}

Id3Info readMp3File(const QString& path) {
    Id3Info info;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return info;
    const qint64 fileSize = f.size();
    info.sizeBytes = fileSize;

    TagWalker tag(f);
    if (tag.valid()) {
        QString artist2;
        FrameRef fr;
        while (tag.next(fr)) {
            const QString id = canonicalId(fr.id, tag.major());
            if (id.isEmpty() || id.at(0) != QLatin1Char('T')) continue;
            if (id == QLatin1String("TIT2")) info.title = textFrame(tag.read(fr, 2048));
            else if (id == QLatin1String("TPE1")) info.artist = textFrame(tag.read(fr, 2048));
            else if (id == QLatin1String("TPE2")) artist2 = textFrame(tag.read(fr, 2048));
            else if (id == QLatin1String("TALB")) info.album = textFrame(tag.read(fr, 2048));
            else if (id == QLatin1String("TCON")) info.genre = parseGenre(textFrame(tag.read(fr, 1024)));
            else if (id == QLatin1String("TYER") || id == QLatin1String("TDRC")) {
                if (info.year == 0) info.year = leadingYear(textFrame(tag.read(fr, 64)));
            } else if (id == QLatin1String("TRCK")) {
                info.trackNo = textFrame(tag.read(fr, 64)).section(QLatin1Char('/'), 0, 0).toInt();
            }
        }
        if (info.artist.isEmpty()) info.artist = artist2;
    }

    bool hasV1 = false;
    if (fileSize >= 128 && f.seek(fileSize - 128)) {
        const QByteArray v1 = f.read(128);
        if (v1.size() == 128 && v1.startsWith("TAG")) {
            hasV1 = true;
            if (info.title.isEmpty()) info.title = v1String(v1.mid(3, 30));
            if (info.artist.isEmpty()) info.artist = v1String(v1.mid(33, 30));
            if (info.album.isEmpty()) info.album = v1String(v1.mid(63, 30));
            if (info.year == 0) info.year = leadingYear(v1String(v1.mid(93, 4)));
            if (info.trackNo == 0 && v1[125] == 0 && v1[126] != 0) info.trackNo = uchar(v1[126]);
            if (info.genre.isEmpty()) info.genre = genreName(uchar(v1[127]));
        }
    }

    info.durationMs = mpegDuration(f, tag.audioStart(), fileSize - (hasV1 ? 128 : 0));
    return info;
}

QImage coverMp3File(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    TagWalker tag(f);
    if (!tag.valid()) return {};
    QImage best;
    FrameRef fr;
    while (tag.next(fr)) {
        if (canonicalId(fr.id, tag.major()) != QLatin1String("APIC")) continue;
        const QByteArray d = tag.read(fr, 16 * 1024 * 1024);
        int type = 0;
        const QImage img = parseApic(d, tag.major() == 2, &type);
        if (img.isNull()) continue;
        if (type == 3) return img;
        if (best.isNull()) best = img;
    }
    return best;
}

}  // namespace

namespace Id3Reader {

Id3Info read(const QString& path) {
    Id3Info info;
    if (!readAny(path, info, nullptr)) info = readMp3File(path);
    if (info.sizeBytes <= 0) info.sizeBytes = QFileInfo(path).size();
    return info;
}

QImage cover(const QString& path) {
    Id3Info info;
    QImage image;
    if (!readAny(path, info, &image)) return coverMp3File(path);
    return image;
}

}  // namespace Id3Reader
