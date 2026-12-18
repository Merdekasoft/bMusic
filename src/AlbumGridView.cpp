#include "AlbumGridView.h"

#include "AlbumListModel.h"
#include "CoverArt.h"
#include "Theme.h"
#include "Widgets.h"

#include <QAbstractItemModel>
#include <QApplication>
#include <QEvent>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QStackedLayout>

#include <algorithm>

namespace {

constexpr int kCardPadding = 8;
constexpr int kCoverTop = kCardPadding;
constexpr int kTextGap = 8;
constexpr int kTitleHeight = 18;
constexpr int kArtistHeight = 16;

}  // namespace

// ============================================================== AlbumCardDelegate

AlbumCardDelegate::AlbumCardDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

QRect AlbumCardDelegate::coverRect(const QRect& cell) {
    const int x = cell.x() + (cell.width() - AlbumUi::kCoverSize) / 2;
    return QRect(x, cell.y() + kCoverTop, AlbumUi::kCoverSize, AlbumUi::kCoverSize);
}

QRect AlbumCardDelegate::titleRect(const QRect& cell) {
    const QRect cover = coverRect(cell);
    return QRect(cover.left(), cover.bottom() + kTextGap, cover.width(), kTitleHeight);
}

QRect AlbumCardDelegate::artistRect(const QRect& cell) {
    const QRect title = titleRect(cell);
    return QRect(title.left(), title.bottom() + 2, title.width(), kArtistHeight);
}

QRect AlbumCardDelegate::playButtonRect(const QRect& cover) {
    QRect button(0, 0, 28, 28);
    button.moveCenter(QPoint(cover.right() - 10, cover.bottom() - 10));
    return button;
}

QSize AlbumCardDelegate::sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const {
    return QSize(AlbumUi::kCardWidth, AlbumUi::kCardHeight);
}

void AlbumCardDelegate::setHovered(const QModelIndex& index) {
    m_hovered = index;
}

void AlbumCardDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                              const QModelIndex& index) const {
    if (!index.isValid()) return;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    const bool hovered = QModelIndex(m_hovered) == index;
    const bool selected = option.state & QStyle::State_Selected;

    // Highlight halus di seluruh kartu dengan sudut membulat.
    if (hovered || selected) {
        QRect bg = option.rect.adjusted(2, 2, -2, -2);
        painter->setPen(QPen(QColor(0xC8, 0xD9, 0xF5), 1));
        painter->setBrush(hovered ? QColor(0xEA, 0xF2, 0xFD) : QColor(0xDE, 0xEA, 0xFA));
        painter->drawRoundedRect(bg, 8.0, 8.0);
    }

    const QRect cover = coverRect(option.rect);
    const QString coverPath = index.data(AlbumListModel::CoverPathRole).toString();
    const qreal dpr = painter->device() ? painter->device()->devicePixelRatio() : 1.0;
    const QPixmap coverPm = createRoundedPixmap(QPixmap::fromImage(CoverArt::load(coverPath)),
                                                cover.size(), AlbumUi::kCardRadius, dpr);
    painter->drawPixmap(cover, coverPm);

    // Judul album: satu baris, semi-bold, elipsis di kanan.
    QFont font = option.font;
    font.setPixelSize(13);
    font.setBold(true);
    painter->setFont(font);
    painter->setPen(QColor(0x26, 0x26, 0x26));
    const QRect title = titleRect(option.rect);
    painter->drawText(title, Qt::AlignLeft | Qt::AlignVCenter,
                      QFontMetrics(font).elidedText(index.data(AlbumListModel::TitleRole).toString(),
                                                    Qt::ElideRight, title.width()));

    // Artis: lebih kecil dan abu-abu sekunder, rata kiri sejajar cover.
    font.setPixelSize(11);
    font.setBold(false);
    painter->setFont(font);
    painter->setPen(QColor(0x70, 0x78, 0x84));
    const QRect artist = artistRect(option.rect);
    painter->drawText(artist, Qt::AlignLeft | Qt::AlignVCenter,
                      QFontMetrics(font).elidedText(index.data(AlbumListModel::ArtistRole).toString(),
                                                    Qt::ElideRight, artist.width()));

    if (hovered) {
        const QRect button = playButtonRect(cover);
        painter->setPen(QPen(QColor(0xD0, 0xD7, 0xDE), 1));
        painter->setBrush(QColor(0xFF, 0xFF, 0xFF));
        painter->drawEllipse(button);

        QPainterPath triangle;
        const QPointF center = QRectF(button).center();
        triangle.moveTo(center.x() - 3.5, center.y() - 5.0);
        triangle.lineTo(center.x() + 5.0, center.y());
        triangle.lineTo(center.x() - 3.5, center.y() + 5.0);
        triangle.closeSubpath();
        painter->setPen(Qt::NoPen);
        painter->setBrush(Theme::kAccent);
        painter->drawPath(triangle);
    }
    painter->restore();
}

// ============================================================== AlbumCardView

void AlbumCardView::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton) {
        const QModelIndex idx = indexAt(e->position().toPoint());
        if (idx.isValid()) {
            const QRect cover = AlbumCardDelegate::coverRect(visualRect(idx));
            if (AlbumCardDelegate::playButtonRect(cover).contains(e->position().toPoint())) {
                emit playClicked(idx);
                e->accept();
                return;
            }
        }
    }
    QListView::mousePressEvent(e);
}

// ============================================================== AlbumGridView

AlbumGridView::AlbumGridView(AlbumListModel* model, QWidget* parent)
    : QWidget(parent), m_model(model) {
    setObjectName(QStringLiteral("albumGridView"));

    m_view = new AlbumCardView;
    m_view->setObjectName(QStringLiteral("albumGrid"));
    m_delegate = new AlbumCardDelegate(m_view);
    m_view->setItemDelegate(m_delegate);
    m_view->setModel(m_model);

    m_view->setViewMode(QListView::IconMode);
    m_view->setResizeMode(QListView::Adjust);
    m_view->setWrapping(true);
    m_view->setUniformItemSizes(true);
    m_view->setMovement(QListView::Static);
    m_view->setFlow(QListView::LeftToRight);
    m_view->setSpacing(AlbumUi::kGridSpacing);
    m_view->setGridSize(QSize(AlbumUi::kCardWidth, AlbumUi::kCardHeight));
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_view->setFrameShape(QFrame::NoFrame);
    m_view->setMouseTracking(true);
    m_view->viewport()->setMouseTracking(true);
    m_view->viewport()->installEventFilter(this);

    m_empty = new QLabel;
    m_empty->setObjectName(QStringLiteral("albumEmpty"));
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setWordWrap(true);

    auto* pages = new QStackedLayout(this);
    pages->setContentsMargins(0, 0, 0, 0);
    pages->addWidget(m_view);
    pages->addWidget(m_empty);

    connect(m_view, &QListView::clicked, this, &AlbumGridView::albumActivated);
    connect(m_view, &QListView::doubleClicked, this, &AlbumGridView::albumActivated);
    connect(m_view, &AlbumCardView::playClicked, this, &AlbumGridView::playAlbumRequested);
    if (m_model) {
        connect(m_model, &QAbstractItemModel::modelReset, this, &AlbumGridView::updateEmptyState);
    }
    updateEmptyState();
}

void AlbumGridView::setEmptyText(const QString& text) {
    m_empty->setText(text);
}

void AlbumGridView::updateEmptyState() {
    const bool empty = !m_model || m_model->rowCount() == 0;
    if (layout()) static_cast<QStackedLayout*>(layout())->setCurrentIndex(empty ? 1 : 0);
}

bool AlbumGridView::eventFilter(QObject* obj, QEvent* e) {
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
