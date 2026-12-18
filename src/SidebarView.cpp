#include "SidebarView.h"

#include "PlaylistManager.h"
#include "SidebarModel.h"
#include "TrackTableModel.h"
#include "Theme.h"
#include "CoverArt.h"

#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QPainter>
#include <QPaintEvent>
#include <QLabel>
#include <QResizeEvent>
#include <QSizePolicy>
#include <QVBoxLayout>
#include <QPixmap>

SidebarView::SidebarView(QWidget* parent) : QTreeView(parent) {
    setObjectName(QStringLiteral("sidebar"));
    setFrameShape(QFrame::NoFrame);
    setHeaderHidden(true);
    setRootIsDecorated(false);
    setIndentation(0);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setUniformRowHeights(true);
    setAlternatingRowColors(false);
    setDragEnabled(true);
    setAcceptDrops(true);
    setDragDropMode(QAbstractItemView::DragDrop);
    setDefaultDropAction(Qt::CopyAction);
    setDropIndicatorShown(true);
    setContextMenuPolicy(Qt::CustomContextMenu);

    connect(this, &QTreeView::clicked, this, [this](const QModelIndex& idx) { emitSource(idx); });

    // Scrollbar memakai gaya global dari Theme (lihat styleSheet() di Theme.cpp)

    // Transparent background - SidebarContainer provides the unified gradient
    setStyleSheet(
        "QTreeView#sidebar {"
        "  background: transparent;"
        "  border: none;"
        "  outline: none;"
        "}"
        "QTreeView#sidebar::item { border: none; padding: 0; }"
        "QTreeView#sidebar::item:selected { background: transparent; }"
        "QTreeView#sidebar::item:hover { background: transparent; }"
    );
    setAttribute(Qt::WA_StyledBackground, true);
}

void SidebarView::setModel(QAbstractItemModel* model) {
    QTreeView::setModel(model);
    if (m_currentConnection) disconnect(m_currentConnection);
    if (selectionModel()) {
        m_currentConnection = connect(selectionModel(), &QItemSelectionModel::currentChanged, this,
                                      [this](const QModelIndex& current, const QModelIndex&) {
                                          emitSource(current);
                                      });
    }
}

void SidebarView::editPlaylistName(const QModelIndex& idx) {
    if (!idx.isValid()) return;
    setCurrentIndex(idx);
    edit(idx, QAbstractItemView::AllEditTriggers, nullptr);
}

void SidebarView::emitSource(const QModelIndex& idx) {
    if (!idx.isValid()) return;
    if (idx.data(SidebarModel::SectionRole).toBool()) return;
    const QVariant v = idx.data(SidebarModel::SourceRole);
    if (!v.isValid()) return;
    emit sourceChanged(v.value<Source>());
}

bool SidebarView::isPlaylistIndex(const QModelIndex& idx) const {
    return idx.isValid() && idx.data(SidebarModel::NodeTypeRole).toInt() == SidebarNode::UserPlaylist;
}

void SidebarView::updateDropTarget(QDropEvent* e) {
    const QModelIndex idx = indexAt(e->position().toPoint());
    if (!isPlaylistIndex(idx) || !e->mimeData()->hasFormat(
            QString::fromLatin1(TrackTableModel::kTrackIdsMime))) {
        clearDropTarget();
        e->ignore();
        return;
    }
    m_dropTarget = idx;
    const QRect r = visualRect(idx);
    m_dropBelow = e->position().toPoint().y() > r.center().y();
    e->setDropAction(Qt::CopyAction);
    e->accept();
    viewport()->update();
}

void SidebarView::clearDropTarget() {
    if (!m_dropTarget.isValid()) return;
    m_dropTarget = QModelIndex();
    m_dropBelow = false;
    viewport()->update();
}

void SidebarView::dragEnterEvent(QDragEnterEvent* e) {
    const QModelIndex idx = indexAt(e->position().toPoint());
    if (isPlaylistIndex(idx) && e->mimeData()->hasFormat(
            QString::fromLatin1(TrackTableModel::kTrackIdsMime))) {
        m_dropTarget = idx;
        m_dropBelow = e->position().toPoint().y() > visualRect(idx).center().y();
        e->setDropAction(Qt::CopyAction);
        e->accept();
        viewport()->update();
        return;
    }
    QTreeView::dragEnterEvent(e);
}

void SidebarView::dragMoveEvent(QDragMoveEvent* e) {
    updateDropTarget(e);
    if (!e->isAccepted()) QTreeView::dragMoveEvent(e);
}

void SidebarView::dragLeaveEvent(QDragLeaveEvent* e) {
    clearDropTarget();
    QTreeView::dragLeaveEvent(e);
}

bool SidebarView::addTrackIdsToPlaylist(const QModelIndex& idx, const QStringList& ids) {
    if (!isPlaylistIndex(idx) || ids.isEmpty()) return false;
    auto* sm = qobject_cast<SidebarModel*>(model());
    PlaylistManager* pm = sm ? sm->playlistManager() : nullptr;
    if (!pm) return false;
    const int pi = idx.data(SidebarModel::PlaylistIndexRole).toInt();
    for (const QString& id : ids) {
        const QString clean = id.trimmed();
        if (!clean.isEmpty()) pm->addTrack(pi, clean);
    }
    return true;
}

void SidebarView::dropEvent(QDropEvent* e) {
    const QModelIndex idx = indexAt(e->position().toPoint());
    if (!isPlaylistIndex(idx) || !e->mimeData() ||
        !e->mimeData()->hasFormat(QString::fromLatin1(TrackTableModel::kTrackIdsMime))) {
        clearDropTarget();
        e->ignore();
        return;
    }

    const QStringList ids = QString::fromUtf8(
        e->mimeData()->data(QString::fromLatin1(TrackTableModel::kTrackIdsMime)))
        .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (!addTrackIdsToPlaylist(idx, ids)) {
        clearDropTarget();
        e->ignore();
        return;
    }
    clearDropTarget();
    e->setDropAction(Qt::CopyAction);
    e->accept();
    // Hanya segarkan bila playlist target sedang tampil; jangan pindahkan sumber secara diam-diam.
    if (currentIndex() == idx) emitSource(idx);
}

void SidebarView::paintEvent(QPaintEvent* e) {
    QTreeView::paintEvent(e);
    if (!m_dropTarget.isValid()) return;
    const QRect r = visualRect(m_dropTarget);
    if (!r.isValid()) return;
    const int y = m_dropBelow ? r.bottom() - 1 : r.top();
    QPainter p(viewport());
    p.fillRect(QRect(r.left(), y, r.width(), 2), QColor(0x3D, 0x78, 0xC4));
}

void SidebarView::drawBranches(QPainter*, const QRect&, const QModelIndex&) const {
    // Tidak ada branch indicator
}

// ============================================================== SidebarContainer

SidebarContainer::SidebarContainer(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("sidebarContainer"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);

    // Bagian atas: seluruh navigasi (LIBRARY + PLAYLISTS). Widget ini mengisi
    // sisa tinggi sidebar dan menggulir sendiri bila daftar playlist panjang.
    m_sidebarView = new SidebarView(this);
    m_sidebarView->setItemsExpandable(false);
    m_sidebarView->setRootIsDecorated(false);
    m_sidebarView->setHeaderHidden(true);
    m_sidebarView->expandAll();
    m_sidebarView->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_sidebarView->setMinimumHeight(0);
    m_sidebarView->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_layout->addWidget(m_sidebarView, 1);

    // Bagian bawah: sampul persegi, selalu menempel di atas bilah kontrol.
    m_coverLabel = new QLabel(this);
    m_coverLabel->setObjectName(QStringLiteral("sidebarCoverArt"));
    m_coverLabel->setAlignment(Qt::AlignCenter);
    m_coverLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_coverLabel->setStyleSheet(
        "QLabel#sidebarCoverArt {"
        "  background: transparent;"
        "  border: none;"
        "  border-radius: 12px;"
        "}"
    );
    m_coverLabel->setText(tr("No track playing"));
    m_coverLabel->setWordWrap(true);
    // AlignBottom meniru margin-top:auto: cover tetap di dasar sidebar walau
    // bagian navigasi sedang tersembunyi/kosong.
    m_layout->addWidget(m_coverLabel, 0, Qt::AlignBottom);

    // Match sidebar gradient background (warna dari Theme, ikut skin Winamp).
    applyStyle();
    setAutoFillBackground(true);

    // Forward sourceChanged signal
    connect(m_sidebarView, &SidebarView::sourceChanged, this, &SidebarContainer::sourceChanged);

    updateCoverGeometry();
}

void SidebarContainer::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    updateCoverGeometry();
}

void SidebarContainer::applyStyle() {
    const QString top = Theme::toolbarTopColor().name();
    const QString bottom = Theme::toolbarBottomColor().name();
    setStyleSheet(QStringLiteral(
        "SidebarContainer {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 %1, stop:1 %2);"
        "  border: none;"
        "}")
        .arg(top, bottom));
}

void SidebarContainer::updateCoverGeometry() {
    if (!m_coverLabel) return;
    // Sidebar bisa diubah lebarnya lewat splitter; jaga sampul tetap persegi
    // selebar sidebar tanpa memaksa lebar minimum container.
    const int side = qMax(0, width());
    m_coverLabel->setFixedHeight(side);
    updateCoverPixmap();
}

void SidebarContainer::updateCoverPixmap() {
    if (!m_coverLabel) return;
    if (m_coverImage.isNull()) {
        m_coverLabel->setPixmap(QPixmap());
        m_coverLabel->setText(tr("No track playing"));
        return;
    }
    m_coverLabel->setText(QString());
    const int size = qMin(width(), m_coverLabel->height());
    if (size <= 0) return;
    const QPixmap pm = CoverArt::roundedPixmap(m_coverImage, size, 12.0);
    m_coverLabel->setPixmap(pm);
}

void SidebarContainer::setCoverArt(const QImage& cover) {
    m_coverImage = cover;
    updateCoverPixmap();
}
