#include "ArtistsView.h"

#include "AlbumGridView.h"
#include "CoverArt.h"
#include "Glyphs.h"
#include "Theme.h"
#include "TrackLibrary.h"
#include "Widgets.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCollator>
#include <QFrame>
#include <QHash>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QListView>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QSplitter>
#include <QTableView>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QString artistNameFor(const Track& t) {
    const QString artist = t.artist.trimmed();
    return artist.isEmpty() ? QObject::tr("Unknown Artist") : artist;
}

QString artistKeyFor(const Track& t) {
    return artistNameFor(t).toLower();
}

int naturalCompare(const QString& a, const QString& b, const QCollator& coll) {
    int i = 0;
    int j = 0;
    while (i < a.size() && j < b.size()) {
        if (a.at(i).isDigit() && b.at(j).isDigit()) {
            const int si = i;
            const int sj = j;
            while (i < a.size() && a.at(i).isDigit()) ++i;
            while (j < b.size() && b.at(j).isDigit()) ++j;
            QStringView na = QStringView(a).mid(si, i - si);
            QStringView nb = QStringView(b).mid(sj, j - sj);
            while (na.size() > 1 && na.front() == QLatin1Char('0')) na = na.mid(1);
            while (nb.size() > 1 && nb.front() == QLatin1Char('0')) nb = nb.mid(1);
            if (na.size() != nb.size()) return na.size() < nb.size() ? -1 : 1;
            const int c = na.compare(nb);
            if (c != 0) return c < 0 ? -1 : 1;
        } else {
            const int si = i;
            const int sj = j;
            while (i < a.size() && !a.at(i).isDigit()) ++i;
            while (j < b.size() && !b.at(j).isDigit()) ++j;
            const int c = coll.compare(a.mid(si, i - si), b.mid(sj, j - sj));
            if (c != 0) return c < 0 ? -1 : 1;
        }
    }
    if (i < a.size()) return 1;
    if (j < b.size()) return -1;
    return 0;
}

// Model lagu sederhana untuk blok album di panel detail artis.
class ArtistAlbumTrackModel : public QAbstractTableModel {
    Q_OBJECT
public:
    enum Column { ColPlaying = 0, ColNumber, ColName, ColTime, ColCount };
    enum Role { TrackIndexRole = Qt::UserRole + 200 };

    ArtistAlbumTrackModel(TrackLibrary* lib, const QVector<int>& indices, QObject* parent = nullptr)
        : QAbstractTableModel(parent), m_library(lib), m_indices(indices),
          m_iconPlaying(Theme::nowPlayingIcon(true)), m_iconPaused(Theme::nowPlayingIcon(false)) {}

    int rowCount(const QModelIndex& parent = QModelIndex()) const override { return parent.isValid() ? 0 : m_indices.size(); }
    int columnCount(const QModelIndex& parent = QModelIndex()) const override { return parent.isValid() ? 0 : ColCount; }
    Qt::ItemFlags flags(const QModelIndex& index) const override {
        return index.isValid() ? Qt::ItemIsEnabled | Qt::ItemIsSelectable : Qt::NoItemFlags;
    }
    QVariant headerData(int section, Qt::Orientation o, int role) const override {
        if (o != Qt::Horizontal || role != Qt::DisplayRole) return {};
        if (section == ColNumber) return QStringLiteral("#");
        if (section == ColName) return QObject::tr("Name");
        if (section == ColTime) return QObject::tr("Time");
        return {};
    }
    QVariant data(const QModelIndex& index, int role) const override {
        if (!index.isValid() || !m_library) return {};
        const int ti = m_indices.value(index.row(), -1);
        if (ti < 0 || ti >= m_library->size()) return {};
        const Track& t = m_library->at(ti);
        if (role == Qt::DisplayRole) {
            if (index.column() == ColNumber) return t.trackNo > 0 ? t.trackNo : index.row() + 1;
            if (index.column() == ColName) return t.title;
            if (index.column() == ColTime) return t.durationMs > 0 ? Theme::formatDuration(t.durationMs) : QString();
        } else if (role == Qt::DecorationRole) {
            if (index.column() == ColPlaying && !m_nowPath.isEmpty() && t.path == m_nowPath)
                return m_playing ? m_iconPlaying : m_iconPaused;
        } else if (role == Qt::TextAlignmentRole) {
            return int((index.column() == ColNumber || index.column() == ColTime ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter);
        } else if (role == TrackIndexRole) {
            return ti;
        }
        return {};
    }
    void setNowPlaying(const QString& path, bool playing) {
        const QString old = m_nowPath;
        m_nowPath = path;
        m_playing = playing;
        refreshPath(old);
        refreshPath(path);
    }

private:
    void refreshPath(const QString& path) {
        if (path.isEmpty() || !m_library) return;
        for (int r = 0; r < m_indices.size(); ++r) {
            const int ti = m_indices.at(r);
            if (ti >= 0 && ti < m_library->size() && m_library->at(ti).path == path) {
                emit dataChanged(index(r, 0), index(r, ColCount - 1), {Qt::DecorationRole});
            }
        }
    }
    TrackLibrary* m_library = nullptr;
    QVector<int> m_indices;
    QString m_nowPath;
    bool m_playing = false;
    QIcon m_iconPlaying;
    QIcon m_iconPaused;
};

}  // namespace

#include "ArtistsView.moc"  // untuk ArtistAlbumTrackModel (Q_OBJECT di cpp)

// ============================================================== ArtistListModel

ArtistListModel::ArtistListModel(TrackLibrary* library, QObject* parent)
    : QAbstractListModel(parent), m_library(library) {
    if (m_library) {
        connect(m_library, &TrackLibrary::libraryChanged, this, &ArtistListModel::rebuild);
        connect(m_library, &TrackLibrary::trackChanged, this, &ArtistListModel::rebuild);
    }
    rebuild();
}

int ArtistListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : m_artists.size();
}

QVariant ArtistListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_artists.size()) return {};
    const ArtistEntry& a = m_artists.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole: return a.name;
    case AlbumCountRole: return a.albums.size();
    case SongCountRole: return a.songCount;
    case DurationRole: return a.durationMs;
    case CoverPathRole: return a.coverPath;
    case IsAllRole: return a.key.isEmpty();
    default: return {};
    }
}

bool ArtistListModel::matches(const Track& t) const {
    if (m_searchText.isEmpty()) return true;
    return artistNameFor(t).contains(m_searchText, Qt::CaseInsensitive);
}

void ArtistListModel::setSearchText(const QString& text) {
    if (text == m_searchText) return;
    m_searchText = text;
    rebuild();
}

void ArtistListModel::rebuild() {
    beginResetModel();
    m_artists.clear();

    if (m_library) {
        QCollator coll;
        coll.setCaseSensitivity(Qt::CaseInsensitive);
        QHash<QString, int> byKey;

        for (int i = 0; i < m_library->size(); ++i) {
            const Track& t = m_library->at(i);
            if (!matches(t)) continue;
            const QString key = artistKeyFor(t);
            int pos = byKey.value(key, -1);
            if (pos < 0) {
                ArtistEntry entry;
                entry.key = key;
                entry.name = artistNameFor(t);
                entry.coverPath = t.path;
                byKey.insert(key, m_artists.size());
                m_artists.append(entry);
                pos = m_artists.size() - 1;
            }
            ArtistEntry& entry = m_artists[pos];
            entry.songCount += 1;
            entry.durationMs += qMax<qint64>(0, t.durationMs);
        }

        QHash<QString, QVector<ArtistAlbum>> albumsByArtist;
        QHash<QString, QHash<QString, int>> albumPos;
        for (int i = 0; i < m_library->size(); ++i) {
            const Track& t = m_library->at(i);
            if (!matches(t)) continue;
            const QString aKey = artistKeyFor(t);
            const QString albumKey = t.album.trimmed().toLower() + QChar(0x1F) + aKey;
            auto& posMap = albumPos[aKey];
            auto& albums = albumsByArtist[aKey];
            int p = posMap.value(albumKey, -1);
            if (p < 0) {
                ArtistAlbum aa;
                aa.artistKey = aKey;
                aa.album.key = albumKey;
                aa.album.title = t.album.trimmed().isEmpty() ? tr("Unknown Album") : t.album.trimmed();
                aa.album.artist = artistNameFor(t);
                aa.album.coverPath = t.path;
                posMap.insert(albumKey, albums.size());
                albums.append(aa);
                p = albums.size() - 1;
            }
            AlbumEntry& album = albums[p].album;
            album.trackIndices.append(i);
            album.durationMs += qMax<qint64>(0, t.durationMs);
            if (album.genre.isEmpty() && !t.genre.trimmed().isEmpty()) album.genre = t.genre.trimmed();
            if (t.year > album.year) album.year = t.year;
        }

        for (auto& albums : albumsByArtist) {
            for (ArtistAlbum& aa : albums) {
                std::stable_sort(aa.album.trackIndices.begin(), aa.album.trackIndices.end(),
                                 [this, &coll](int ia, int ib) {
                                     const Track& a = m_library->at(ia);
                                     const Track& b = m_library->at(ib);
                                     const int na = a.trackNo > 0 ? a.trackNo : 1000000;
                                     const int nb = b.trackNo > 0 ? b.trackNo : 1000000;
                                     if (na != nb) return na < nb;
                                     return naturalCompare(a.title, b.title, coll) < 0;
                                 });
            }
            std::stable_sort(albums.begin(), albums.end(), [&coll](const ArtistAlbum& a, const ArtistAlbum& b) {
                const int ay = a.album.year > 0 ? a.album.year : 999999;
                const int by = b.album.year > 0 ? b.album.year : 999999;
                if (ay != by) return ay < by;
                return naturalCompare(a.album.title, b.album.title, coll) < 0;
            });
        }

        std::stable_sort(m_artists.begin(), m_artists.end(), [&coll](const ArtistEntry& a, const ArtistEntry& b) {
            return naturalCompare(a.name, b.name, coll) < 0;
        });

        ArtistEntry all;
        all.key.clear();
        all.name = tr("All Artists");
        for (ArtistEntry& a : m_artists) {
            a.albums = albumsByArtist.value(a.key);
            if (!a.albums.isEmpty()) a.coverPath = a.albums.first().album.coverPath;
            all.songCount += a.songCount;
            all.durationMs += a.durationMs;
            for (const ArtistAlbum& aa : a.albums) all.albums.append(aa);
        }
        if (m_searchText.isEmpty() || !m_artists.isEmpty()) {
            m_artists.prepend(all);
        }
    }

    endResetModel();
    emit changed();
}

void ArtistListModel::refreshCovers() {
    if (m_artists.isEmpty()) return;
    emit dataChanged(index(0), index(m_artists.size() - 1), {CoverPathRole});
}

int ArtistListModel::artistCount() const {
    int n = 0;
    for (const ArtistEntry& a : m_artists) if (!a.key.isEmpty()) ++n;
    return n;
}

int ArtistListModel::totalSongs() const {
    return m_artists.isEmpty() ? 0 : m_artists.first().songCount;
}

qint64 ArtistListModel::totalDurationMs() const {
    return m_artists.isEmpty() ? 0 : m_artists.first().durationMs;
}

int ArtistListModel::rowOfKey(const QString& key) const {
    for (int i = 0; i < m_artists.size(); ++i) if (m_artists.at(i).key == key) return i;
    return -1;
}

// ============================================================== ArtistListDelegate

ArtistListDelegate::ArtistListDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

QSize ArtistListDelegate::sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const {
    return QSize(220, 48);
}

void ArtistListDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                               const QModelIndex& index) const {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);

    const bool selected = option.state & QStyle::State_Selected;
    if (selected) painter->fillRect(option.rect, QColor(0xEE, 0xF0, 0xF1));
    else if (option.state & QStyle::State_MouseOver) painter->fillRect(option.rect, QColor(0xEE, 0xF0, 0xF1));

    const QRect r = option.rect.adjusted(10, 8, -10, -8);
    const QRect avatar(r.left(), r.top() + (r.height() - 32) / 2, 32, 32);
    const bool isAll = index.data(ArtistListModel::IsAllRole).toBool();
    if (isAll) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(0xE6, 0xEC, 0xF4));
        painter->drawEllipse(avatar);
        painter->setBrush(QColor(0x7A, 0x90, 0xAA));
        painter->drawEllipse(avatar.adjusted(8, 8, -16, -16));
        painter->drawEllipse(avatar.adjusted(16, 8, -8, -16));
        painter->drawRoundedRect(QRect(avatar.left() + 6, avatar.bottom() - 13, 10, 7), 3, 3);
        painter->drawRoundedRect(QRect(avatar.left() + 16, avatar.bottom() - 13, 10, 7), 3, 3);
    } else {
        const QImage img = CoverArt::load(index.data(ArtistListModel::CoverPathRole).toString());
        QPainterPath clip;
        clip.addEllipse(QRectF(avatar));
        painter->setClipPath(clip);
        if (img.isNull()) {
            painter->fillRect(avatar, QColor(0xD8, 0xDF, 0xEA));
            painter->setClipping(false);
            painter->setPen(QColor(0x7A, 0x90, 0xAA));
            painter->drawEllipse(avatar.adjusted(10, 7, -10, -13));
            painter->drawChord(QRect(avatar.left() + 6, avatar.top() + 18, 20, 16), 0, 180 * 16);
        } else {
            const QImage scaled = img.scaled(64, 64, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
            painter->drawImage(avatar, scaled);
            painter->setClipping(false);
        }
    }

    const int textLeft = avatar.right() + 10;
    const QRect nameRect(textLeft, r.top(), r.right() - textLeft, 18);
    const QRect subRect(textLeft, nameRect.bottom() + 1, nameRect.width(), 14);
    QFont f = option.font;
    f.setPixelSize(12);
    painter->setFont(f);
    painter->setPen(QColor(0x26, 0x26, 0x26));
    const QString name = index.data(ArtistListModel::NameRole).toString();
    painter->drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter,
                      QFontMetrics(f).elidedText(name, Qt::ElideRight, nameRect.width()));

    f.setPixelSize(11);
    painter->setFont(f);
    painter->setPen(QColor(0x78, 0x82, 0x8F));
    const int albums = index.data(ArtistListModel::AlbumCountRole).toInt();
    const int songs = index.data(ArtistListModel::SongCountRole).toInt();
    const QString sub = tr("%1 %2, %3 %4").arg(albums).arg(albums == 1 ? tr("album") : tr("albums"))
                                        .arg(songs).arg(songs == 1 ? tr("song") : tr("songs"));
    painter->drawText(subRect, Qt::AlignLeft | Qt::AlignVCenter,
                      QFontMetrics(f).elidedText(sub, Qt::ElideRight, subRect.width()));
    painter->restore();
}

// ============================================================== ArtistsView

ArtistsView::ArtistsView(TrackLibrary* library, AlbumListModel* albumModel, QWidget* parent)
    : QWidget(parent), m_library(library), m_albumModel(albumModel) {
    m_model = new ArtistListModel(library, this);
    buildUi();
    connect(m_model, &ArtistListModel::changed, this, [this]() { ensureDefaultSelection(); });
    connect(m_list->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex& current, const QModelIndex&) {
                Q_UNUSED(current);
                rebuildDetail();
            });
    ensureDefaultSelection();
}

void ArtistsView::buildUi() {
    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->setHandleWidth(1);
    m_splitter->setChildrenCollapsible(false);
    m_splitter->setStyleSheet(QStringLiteral("QSplitter::handle { background: #D7DDE5; }"));

    m_list = new QListView;
    m_list->setObjectName(QStringLiteral("artistList"));
    m_list->setModel(m_model);
    m_list->setItemDelegate(new ArtistListDelegate(m_list));
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setMouseTracking(true);
    m_list->setMinimumWidth(180);
    m_list->setUniformItemSizes(true);

    QWidget* detailHost = new QWidget;
    detailHost->setObjectName(QStringLiteral("artistDetailHost"));
    auto* detailRoot = new QVBoxLayout(detailHost);
    detailRoot->setContentsMargins(18, 14, 18, 14);
    detailRoot->setSpacing(8);

    m_detailTitle = new QLabel;
    m_detailTitle->setObjectName(QStringLiteral("artistDetailTitle"));
    m_detailSub = new QLabel;
    m_detailSub->setObjectName(QStringLiteral("artistDetailSub"));

    auto* actions = new QHBoxLayout;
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

    detailRoot->addWidget(m_detailTitle);
    detailRoot->addWidget(m_detailSub);
    detailRoot->addLayout(actions);

    m_scroll = new QScrollArea;
    m_scroll->setObjectName(QStringLiteral("artistScroll"));
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_blocksHost = new QWidget;
    m_blocksHost->setObjectName(QStringLiteral("artistBlocksHost"));
    m_blocksLayout = new QVBoxLayout(m_blocksHost);
    m_blocksLayout->setContentsMargins(0, 4, 0, 0);
    m_blocksLayout->setSpacing(18);
    m_blocksLayout->addStretch(1);
    m_scroll->setWidget(m_blocksHost);
    detailRoot->addWidget(m_scroll, 1);

    m_empty = new QLabel(detailHost);
    m_empty->setObjectName(QStringLiteral("albumEmpty"));
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setWordWrap(true);
    m_empty->setText(tr("No audio files in your library.\n\nAdd music to see artists here."));
    m_empty->hide();
    detailRoot->addWidget(m_empty, 1);

    m_splitter->addWidget(m_list);
    m_splitter->addWidget(detailHost);
    m_splitter->setStretchFactor(0, 0);
    m_splitter->setStretchFactor(1, 1);
    m_splitter->setSizes({240, 800});
    root->addWidget(m_splitter);

    connect(m_play, &QPushButton::clicked, this, [this]() { emit playRequested(allTrackIndices(), false); });
    connect(m_shuffle, &QPushButton::clicked, this, [this]() { emit playRequested(allTrackIndices(), true); });
}

void ArtistsView::showEmptyState(bool empty) {
    m_scroll->setVisible(!empty);
    m_empty->setVisible(empty);
    m_play->setVisible(!empty);
    m_shuffle->setVisible(!empty);
}

void ArtistsView::clearBlocks() {
    m_tables.clear();
    while (QLayoutItem* item = m_blocksLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) w->deleteLater();
        delete item;
    }
}

QVector<int> ArtistsView::allTrackIndices() const {
    QVector<int> out;
    const QModelIndex cur = m_list->currentIndex();
    if (!cur.isValid()) return out;
    const ArtistEntry& a = m_model->artistAt(cur.row());
    for (const ArtistAlbum& aa : a.albums) out += aa.album.trackIndices;
    return out;
}

void ArtistsView::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    if (m_detailStale) rebuildDetail();
}

void ArtistsView::rebuildDetail() {
    // Saat tab Artists tidak tampil, cukup tandai perlu dibangun ulang:
    // memuat sampul dan membuat tabel per album mahal dan tidak terlihat.
    if (!isVisible()) {
        m_detailStale = true;
        return;
    }
    m_detailStale = false;
    clearBlocks();
    const QModelIndex cur = m_list->currentIndex();
    if (!cur.isValid()) {
        showEmptyState(true);
        m_detailTitle->setText(tr("Artists"));
        m_detailSub->setText(QString());
        m_blocksLayout->addStretch(1);
        return;
    }

    const ArtistEntry& a = m_model->artistAt(cur.row());
    if (a.songCount <= 0) {
        showEmptyState(true);
        m_detailTitle->setText(a.name);
        m_detailSub->setText(QString());
        m_blocksLayout->addStretch(1);
        return;
    }

    showEmptyState(false);
    m_detailTitle->setText(a.name);
    const qint64 minutes = qMax<qint64>(0, (a.durationMs + 30000) / 60000);
    m_detailSub->setText(tr("%1 %2, %3 %4, %5 min")
                             .arg(a.albums.size()).arg(a.albums.size() == 1 ? tr("album") : tr("albums"))
                             .arg(a.songCount).arg(a.songCount == 1 ? tr("song") : tr("songs"))
                             .arg(minutes));
    m_play->setEnabled(true);
    m_shuffle->setEnabled(true);

    bool firstArtist = true;
    QString lastArtist;
    for (const ArtistAlbum& aa : a.albums) {
        if (a.key.isEmpty() && aa.album.artist != lastArtist) {
            QLabel* group = new QLabel(aa.album.artist, m_blocksHost);
            group->setObjectName(QStringLiteral("artistGroupLabel"));
            QFont f = group->font();
            f.setPixelSize(15);
            f.setBold(true);
            group->setFont(f);
            m_blocksLayout->addWidget(group);
            lastArtist = aa.album.artist;
            firstArtist = false;
        }
        addAlbumBlock(m_blocksLayout, aa.album, false);
        Q_UNUSED(firstArtist);
    }
    m_blocksLayout->addStretch(1);
}

void ArtistsView::addAlbumBlock(QVBoxLayout* layout, const AlbumEntry& album, bool showArtist) {
    Q_UNUSED(showArtist);
    auto* block = new QWidget(m_blocksHost);
    block->setObjectName(QStringLiteral("artistAlbumBlock"));
    auto* row = new QHBoxLayout(block);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(14);

    auto* left = new QWidget(block);
    left->setFixedWidth(120);
    auto* ll = new QVBoxLayout(left);
    ll->setContentsMargins(0, 0, 0, 0);
    ll->setSpacing(4);
    auto* cover = new QLabel(left);
    cover->setFixedSize(96, 96);
    cover->setPixmap(CoverArt::roundedPixmap(CoverArt::load(album.coverPath), 96, 6.0, QColor(0xD0, 0xD7, 0xDE)));
    auto* title = new QLabel(album.title, left);
    title->setWordWrap(true);
    QFont tf = title->font(); tf.setBold(true); tf.setPixelSize(12); title->setFont(tf);
    auto* year = new QLabel(album.year > 0 ? QString::number(album.year) : QString(), left);
    year->setObjectName(QStringLiteral("albumDetailSub"));
    ll->addWidget(cover);
    ll->addWidget(title);
    if (album.year > 0) ll->addWidget(year);
    ll->addStretch(1);
    row->addWidget(left, 0, Qt::AlignTop);

    auto* model = new ArtistAlbumTrackModel(m_library, album.trackIndices, block);
    model->setNowPlaying(m_nowPath, m_playing);
    auto* table = new QTableView(block);
    table->setModel(model);
    table->setHorizontalHeader(new SongHeader(Qt::Horizontal, table));
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(24);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setShowGrid(false);
    table->setAlternatingRowColors(false);
    table->setFrameShape(QFrame::NoFrame);
    table->setIconSize(QSize(14, 14));
    table->horizontalHeader()->setHighlightSections(false);
    table->horizontalHeader()->setSectionsMovable(false);
    table->horizontalHeader()->setStretchLastSection(false);
    table->horizontalHeader()->setFixedHeight(22);
    table->horizontalHeader()->resizeSection(0, 28);
    table->horizontalHeader()->resizeSection(1, 36);
    table->horizontalHeader()->resizeSection(3, 65);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Fixed);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    table->setMinimumHeight(22 + qMax(1, album.trackIndices.size()) * 24 + 4);
    table->setMaximumHeight(table->minimumHeight());
    table->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    connect(table, &QTableView::doubleClicked, this, [this, indices = album.trackIndices](const QModelIndex& idx) {
        if (idx.isValid()) emit trackActivated(indices, idx.row());
    });
    m_tables.append(table);
    row->addWidget(table, 1);
    layout->addWidget(block);
}

void ArtistsView::setSearchText(const QString& text) {
    const QString prevKey = m_list->currentIndex().isValid()
                                ? m_model->artistAt(m_list->currentIndex().row()).key
                                : QString();
    m_model->setSearchText(text);
    if (m_model->rowCount() <= 0) {
        m_list->clearSelection();
        m_list->setCurrentIndex(QModelIndex());
        rebuildDetail();
        return;
    }
    int row = m_model->rowOfKey(prevKey);
    if (row < 0) row = 0;
    const QModelIndex idx = m_model->index(row);
    m_list->setCurrentIndex(idx);
    m_list->selectionModel()->select(idx, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    rebuildDetail();
}

void ArtistsView::refreshCovers() {
    m_model->refreshCovers();
    rebuildDetail();
}

void ArtistsView::setNowPlaying(const QString& path) {
    m_nowPath = path;
    for (QTableView* t : m_tables) {
        if (auto* m = qobject_cast<ArtistAlbumTrackModel*>(t->model())) m->setNowPlaying(path, m_playing);
    }
}

void ArtistsView::setPlaying(bool playing) {
    m_playing = playing;
    for (QTableView* t : m_tables) {
        if (auto* m = qobject_cast<ArtistAlbumTrackModel*>(t->model())) m->setNowPlaying(m_nowPath, playing);
    }
}

int ArtistsView::visibleArtistCount() const { return m_model->artistCount(); }
int ArtistsView::visibleSongCount() const { return m_model->totalSongs(); }
qint64 ArtistsView::visibleDurationMs() const { return m_model->totalDurationMs(); }

void ArtistsView::playSelected(bool shuffle) {
    emit playRequested(allTrackIndices(), shuffle);
}

void ArtistsView::ensureDefaultSelection() {
    if (m_model->rowCount() <= 0 || m_model->totalSongs() <= 0) {
        m_list->clearSelection();
        m_list->setCurrentIndex(QModelIndex());
        rebuildDetail();
        return;
    }

    if (!m_list->currentIndex().isValid()) {
        const QModelIndex first = m_model->index(0, 0);
        m_list->setCurrentIndex(first);
        m_list->selectionModel()->select(first, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        m_list->scrollTo(first);
        rebuildDetail();  // pastikan panel kanan langsung ter-render
        return;
    }

    // Seleksi masih valid tapi pastikan detail sinkron setelah model rebuild.
    rebuildDetail();
}
