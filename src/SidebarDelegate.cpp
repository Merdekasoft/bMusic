#include "SidebarDelegate.h"

#include "SidebarModel.h"
#include "Theme.h"

#include <QApplication>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QStyleOptionViewItem>

void SidebarDelegate::paint(QPainter* p, const QStyleOptionViewItem& opt, const QModelIndex& idx) const {
    p->save();
    p->setRenderHint(QPainter::Antialiasing);

    const bool isSection = idx.data(SidebarModel::SectionRole).toBool();
    const bool selected = opt.state & QStyle::State_Selected;
    const bool active = opt.state & QStyle::State_Active;
    const bool hover = (opt.state & QStyle::State_MouseOver) && !selected;

    const QRect r = opt.rect;

    if (isSection) {
        // Header seksi: teks kapital kecil tebal abu-abu.
        QFont f = opt.font;
        f.setPixelSize(11);
        f.setBold(true);
        f.setLetterSpacing(QFont::PercentageSpacing, 105);
        p->setFont(f);
        p->setPen(QColor(0x8C, 0x95, 0xA1));
        p->drawText(r.adjusted(12, 0, -8, -2), Qt::AlignLeft | Qt::AlignBottom,
                    idx.data(Qt::DisplayRole).toString().toUpper());

        // "Hide"/"Show" di kanan saat hover
        if (hover) {
            QFont hf = opt.font;
            hf.setPixelSize(10);
            p->setFont(hf);
            p->setPen(QColor(0x8C, 0x95, 0xA1));
            const bool collapsed = idx.data(SidebarModel::CollapsedRole).toBool();
            const QString txt = collapsed ? tr("Show") : tr("Hide");
            const QRect tr2 = p->fontMetrics().boundingRect(txt);
            p->drawText(QRect(r.right() - tr2.width() - 12, r.top(), tr2.width() + 4, r.height()),
                        Qt::AlignRight | Qt::AlignVCenter, txt);
        }
        p->restore();
        return;
    }

    // Item biasa
    if (selected) {
        // Tetap biru aktif walau fokus pindah ke panel kanan.
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0.0, QColor(0x6B, 0xA1, 0xDA));
        g.setColorAt(1.0, QColor(0x3D, 0x78, 0xC4));
        p->fillRect(r, g);
        p->setPen(QColor(0x3A, 0x6A, 0xA8));
        p->drawLine(r.bottomLeft(), r.bottomRight());
        Q_UNUSED(active);
    } else if (hover) {
        p->fillRect(r, QColor(0xEE, 0xF0, 0xF1));
    }

    // Ikon 16x16 di kiri, indent 12px
    const int iconX = r.left() + 12;
    const int iconY = r.top() + (r.height() - 16) / 2;
    const QRect iconRect(iconX, iconY, 16, 16);

    const int nodeType = idx.data(SidebarModel::NodeTypeRole).toInt();
    QString iconName;
    Glyph glyph = Glyph::Note;
    if (nodeType == SidebarNode::LibraryItem) {
        const int col = idx.data(SidebarModel::LibraryColumnRole).toInt();
        const Source src = idx.data(SidebarModel::SourceRole).value<Source>();
        if (src.type == SourceType::Radio) {
            iconName = QStringLiteral("network-wireless");
            glyph = Glyph::Queue;
        } else if (col == 0) {
            iconName = QStringLiteral("audio-x-generic");
            glyph = Glyph::Note;
        } else if (col == 3) {
            iconName = QStringLiteral("system-users");
            glyph = Glyph::Artist;
        } else if (col == 4) {
            iconName = QStringLiteral("media-optical");
            glyph = Glyph::Album;
        } else if (col == 5) {
            iconName = QStringLiteral("tag");
            glyph = Glyph::Genre;
        } else {
            iconName = QStringLiteral("document-new");
            glyph = Glyph::Recent;
        }
    } else if (nodeType == SidebarNode::SmartPlaylist) {
        iconName = QStringLiteral("view-list-text");
        const Source src = idx.data(SidebarModel::SourceRole).value<Source>();
        glyph = src.type == SourceType::RecentlyPlayed ? Glyph::Recent : Glyph::Note;
    } else {
        iconName = QStringLiteral("view-list-text");
        glyph = Glyph::Queue;
    }

    // Ikon tema dipakai bila tersedia; glyph vektor menjadi cadangan agar ikon
    // navigasi tetap tampil di lingkungan tanpa tema ikon (mis. offscreen/Flatpak).
    const QIcon themedIcon = QIcon::fromTheme(iconName);
    if (!themedIcon.isNull()) {
        themedIcon.paint(p, iconRect, Qt::AlignCenter, selected ? QIcon::Selected : QIcon::Normal);
    } else {
        const QColor color = selected ? QColor(Qt::white) : Theme::mutedColor();
        paintGlyph(*p, glyph, iconRect, color);
    }

    // Teks
    QFont f = opt.font;
    f.setPixelSize(12);
    p->setFont(f);
    p->setPen(selected ? Qt::white : QColor(0x26, 0x26, 0x26));
    p->drawText(r.adjusted(34, 0, -8, 0), Qt::AlignLeft | Qt::AlignVCenter,
                idx.data(Qt::DisplayRole).toString());

    p->restore();
}

QSize SidebarDelegate::sizeHint(const QStyleOptionViewItem& opt, const QModelIndex& idx) const {
    Q_UNUSED(opt);
    const bool isSection = idx.data(SidebarModel::SectionRole).toBool();
    if (isSection) return QSize(0, 24);
    return QSize(0, 22);
}

bool SidebarDelegate::editorEvent(QEvent*, QAbstractItemModel*, const QStyleOptionViewItem&,
                                  const QModelIndex&) {
    return false;
}
