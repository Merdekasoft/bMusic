#include "AlbumDetailView.h"

#include "AlbumGridView.h"
#include "CoverArt.h"
#include "Glyphs.h"
#include "Theme.h"
#include "TrackLibrary.h"
#include "Widgets.h"

#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QTableView>
#include <QVBoxLayout>

// ============================================================== AlbumTrackModel

AlbumTrackModel::AlbumTrackModel(TrackLibrary* library, QObject* parent)
    : QAbstractTableModel(parent),
      m_library(library),
      m_iconPlaying(Theme::nowPlayingIcon(true)),
      m_iconPaused(Theme::nowPlayingIcon(false)) {}

int AlbumTrackModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : m_indices.size();
}

int AlbumTrackModel::columnCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : ColCount;
}

int AlbumTrackModel::trackIndexAt(int row) const {
    return row >= 0 && row < m_indices.size() ? m_indices.at(row) : -1;
}

QVariant AlbumTrackModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_indices.size()) return {};
    const int ti = m_indices.at(index.row());
    if (!m_library || ti < 0 || ti >= m_library->size()) return {};
    const Track& t = m_library->at(ti);
    const int col = index.column();

    switch (role) {
    case Qt::DisplayRole:
        switch (col) {
        case ColNumber: return t.trackNo > 0 ? t.trackNo : index.row() + 1;
        case ColName: return t.title;
        case ColTime: return t.durationMs > 0 ? Theme::formatDuration(t.durationMs) : QString();
        default: return {};
        }
    case Qt::DecorationRole:
        if (col == ColPlaying && !m_nowPath.isEmpty() && t.path == m_nowPath) {
            return m_playing ? m_iconPlaying : m_iconPaused;
        }
        return {};
    case Qt::TextAlignmentRole:
        return int((col == ColNumber || col == ColTime ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter);
    case Qt::ToolTipRole:
        return {};
    case PathRole: return t.path;
    case TrackIndexRole: return ti;
    case NowPlayingStateRole: return m_playing;
    default: return {};
    }
}

QVariant AlbumTrackModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return {};
    switch (section) {
    case ColNumber: return QStringLiteral("#");
    case ColName: return tr("Name");
    case ColTime: return tr("Time");
    default: return QString();
    }
}

Qt::ItemFlags AlbumTrackModel::flags(const QModelIndex& index) const {
    if (!index.isValid()) return Qt::NoItemFlags;
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}

void AlbumTrackModel::setAlbum(const AlbumEntry& album) {
    beginResetModel();
    m_indices = album.trackIndices;
    endResetModel();
}

void AlbumTrackModel::setNowPlaying(const QString& path) {
    if (path == m_nowPath) return;
    const QString old = m_nowPath;
    m_nowPath = path;
    refreshRow(old);
    refreshRow(path);
}

void AlbumTrackModel::setPlaying(bool playing) {
    if (playing == m_playing) return;
    m_playing = playing;
    refreshRow(m_nowPath);
}

void AlbumTrackModel::refreshRow(const QString& path) {
    if (path.isEmpty() || !m_library) return;
    for (int r = 0; r < m_indices.size(); ++r) {
        const int ti = m_indices.at(r);
        if (ti < 0 || ti >= m_library->size()) continue;
        if (m_library->at(ti).path != path) continue;
        const QModelIndex idx = index(r, ColPlaying);
        emit dataChanged(idx, idx, {Qt::DecorationRole, NowPlayingStateRole});
    }
}

// ============================================================== AlbumDetailView

AlbumDetailView::AlbumDetailView(TrackLibrary* library, QWidget* parent)
    : QWidget(parent), m_library(library) {
    setObjectName(QStringLiteral("albumDetailView"));
    m_model = new AlbumTrackModel(library, this);
    buildUi();
}

void AlbumDetailView::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 10, 16, 12);
    root->setSpacing(8);

    m_back = new QPushButton(QStringLiteral("← Albums"));
    m_back->setObjectName(QStringLiteral("albumBack"));
    m_back->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    root->addWidget(m_back, 0, Qt::AlignLeft);

    auto* header = new QHBoxLayout;
    header->setSpacing(18);

    m_cover = new QLabel;
    m_cover->setObjectName(QStringLiteral("albumDetailCover"));
    m_cover->setFixedSize(140, 140);
    m_cover->setAlignment(Qt::AlignCenter);
    header->addWidget(m_cover, 0, Qt::AlignTop);

    auto* info = new QVBoxLayout;
    info->setContentsMargins(0, 0, 0, 0);
    info->setSpacing(2);

    m_title = new QLabel;
    m_title->setObjectName(QStringLiteral("albumDetailTitle"));
    m_artist = new QLabel;
    m_artist->setObjectName(QStringLiteral("albumDetailArtist"));
    m_sub = new QLabel;
    m_sub->setObjectName(QStringLiteral("albumDetailSub"));
    info->addWidget(m_title);
    info->addWidget(m_artist);
    info->addWidget(m_sub);
    info->addStretch(1);

    auto* actions = new QHBoxLayout;
    actions->setContentsMargins(0, 0, 0, 0);
    actions->setSpacing(8);
    m_play = new QPushButton(tr("Play"));
    m_play->setObjectName(QStringLiteral("albumPlay"));
    m_play->setIcon(Theme::sidebarIcon(Glyph::Play));
    m_shuffle = new QPushButton(tr("Shuffle"));
    m_shuffle->setObjectName(QStringLiteral("albumShuffle"));
    m_shuffle->setIcon(Theme::sidebarIcon(Glyph::Shuffle));
    actions->addWidget(m_play);
    actions->addWidget(m_shuffle);
    actions->addStretch(1);
    info->addLayout(actions);
    header->addLayout(info, 1);
    root->addLayout(header);

    m_table = new QTableView;
    m_table->setObjectName(QStringLiteral("albumSongs"));
    m_table->setModel(m_model);
    m_table->setHorizontalHeader(new SongHeader(Qt::Horizontal, m_table));
    m_table->verticalHeader()->hide();
    m_table->verticalHeader()->setDefaultSectionSize(24);
    m_table->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->setShowGrid(false);
    m_table->setTextElideMode(Qt::ElideRight);
    m_table->setFrameShape(QFrame::NoFrame);
    m_table->setIconSize(QSize(14, 14));
    m_table->horizontalHeader()->setHighlightSections(false);
    m_table->horizontalHeader()->setSectionsMovable(false);
    m_table->horizontalHeader()->setStretchLastSection(false);
    m_table->horizontalHeader()->setFixedHeight(22);
    m_table->horizontalHeader()->resizeSection(AlbumTrackModel::ColPlaying, 32);
    m_table->horizontalHeader()->resizeSection(AlbumTrackModel::ColNumber, 40);
    m_table->horizontalHeader()->resizeSection(AlbumTrackModel::ColTime, 64);
    m_table->horizontalHeader()->setSectionResizeMode(AlbumTrackModel::ColPlaying, QHeaderView::Fixed);
    m_table->horizontalHeader()->setSectionResizeMode(AlbumTrackModel::ColNumber, QHeaderView::Fixed);
    m_table->horizontalHeader()->setSectionResizeMode(AlbumTrackModel::ColTime, QHeaderView::Fixed);
    m_table->horizontalHeader()->setSectionResizeMode(AlbumTrackModel::ColName, QHeaderView::Stretch);
    root->addWidget(m_table, 1);

    connect(m_back, &QPushButton::clicked, this, &AlbumDetailView::backRequested);
    connect(m_play, &QPushButton::clicked, this, [this]() { emit playAlbumRequested(false); });
    connect(m_shuffle, &QPushButton::clicked, this, [this]() { emit playAlbumRequested(true); });
    connect(m_table, &QTableView::doubleClicked, this, [this](const QModelIndex& idx) {
        if (idx.isValid()) emit trackActivated(idx.row());
    });
}

void AlbumDetailView::setAlbum(const AlbumEntry& album) {
    m_album = album;
    m_model->setAlbum(album);
    m_title->setText(album.title);
    m_artist->setText(album.artist);

    QString sub;
    QStringList head;
    if (!album.genre.isEmpty()) head.append(album.genre);
    if (album.year > 0) head.append(QString::number(album.year));
    if (!head.isEmpty()) sub = head.join(QStringLiteral(" • ")) + QStringLiteral(" • ");

    const int n = album.songCount();
    sub += n == 1 ? tr("1 song") : tr("%1 songs").arg(n);
    if (album.durationMs > 0) {
        const qint64 minutes = qMax<qint64>(1, (album.durationMs + 30000) / 60000);
        sub += QStringLiteral(", %1 min").arg(minutes);
    }
    m_sub->setText(sub);
    refreshCover();
}

void AlbumDetailView::refreshCover() {
    const QImage image = CoverArt::load(m_album.coverPath);
    m_cover->setPixmap(CoverArt::roundedPixmap(image, 140, AlbumUi::kCardRadius,
                                               QColor(0xD0, 0xD7, 0xDE)));
}

void AlbumDetailView::setNowPlaying(const QString& path) {
    m_model->setNowPlaying(path);
}

void AlbumDetailView::setPlaying(bool playing) {
    m_model->setPlaying(playing);
}
