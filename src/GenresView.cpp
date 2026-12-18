#include "GenresView.h"

#include "Glyphs.h"
#include "Theme.h"
#include "TrackLibrary.h"
#include "TrackTableModel.h"
#include "Widgets.h"

#include <QCollator>
#include <QFontMetrics>
#include <QHash>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QListView>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSet>
#include <QSplitter>
#include <QTableView>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QString genreNameFor(const Track& t) {
    const QString g = t.genre.trimmed();
    return g.isEmpty() ? QObject::tr("Unknown Genre") : g;
}

int naturalCompare(const QString& a, const QString& b, const QCollator& coll) {
    int i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (a.at(i).isDigit() && b.at(j).isDigit()) {
            const int si = i, sj = j;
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
            const int si = i, sj = j;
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

int countAlbumsFor(const TrackLibrary* lib, const QVector<int>& indices) {
    QSet<QString> keys;
    for (int ti : indices) {
        if (!lib || ti < 0 || ti >= lib->size()) continue;
        const Track& t = lib->at(ti);
        keys.insert(t.album.trimmed().toLower() + QChar(0x1F) + t.artist.trimmed().toLower());
    }
    return keys.size();
}

}  // namespace

int GenreEntry::albumCount() const { return 0; } // not used; counts computed with library context

// ============================================================== GenreTrackTableModel

GenreTrackTableModel::GenreTrackTableModel(TrackLibrary* lib, QObject* parent)
    : QAbstractTableModel(parent), m_library(lib),
      m_iconPlaying(Theme::nowPlayingIcon(true)), m_iconPaused(Theme::nowPlayingIcon(false)) {}

int GenreTrackTableModel::rowCount(const QModelIndex& parent) const { return parent.isValid() ? 0 : m_indices.size(); }
int GenreTrackTableModel::columnCount(const QModelIndex& parent) const { return parent.isValid() ? 0 : ColCount; }
Qt::ItemFlags GenreTrackTableModel::flags(const QModelIndex& index) const { return index.isValid() ? Qt::ItemIsEnabled | Qt::ItemIsSelectable : Qt::NoItemFlags; }

QVariant GenreTrackTableModel::headerData(int section, Qt::Orientation o, int role) const {
    if (o != Qt::Horizontal || role != Qt::DisplayRole) return {};
    switch (section) {
    case ColName: return QObject::tr("Name");
    case ColArtist: return QObject::tr("Artist");
    case ColAlbum: return QObject::tr("Album");
    case ColTime: return QObject::tr("Time");
    case ColYear: return QObject::tr("Year");
    case ColGenre: return QObject::tr("Genre");
    default: return {};
    }
}

QVariant GenreTrackTableModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || !m_library) return {};
    const int ti = m_indices.value(index.row(), -1);
    if (ti < 0 || ti >= m_library->size()) return {};
    const Track& t = m_library->at(ti);
    if (role == Qt::DisplayRole) {
        switch (index.column()) {
        case ColName: return t.title;
        case ColArtist: return t.artist;
        case ColAlbum: return t.album;
        case ColTime: return t.durationMs > 0 ? Theme::formatDuration(t.durationMs) : QString();
        case ColYear: return t.year > 0 ? t.year : QVariant();
        case ColGenre: return t.genre;
        default: return {};
        }
    } else if (role == Qt::DecorationRole) {
        if (index.column() == ColPlaying && !m_nowPath.isEmpty() && t.path == m_nowPath)
            return m_playing ? m_iconPlaying : m_iconPaused;
    } else if (role == Qt::TextAlignmentRole) {
        return int((index.column() == ColTime || index.column() == ColYear ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter);
    }
    return {};
}

void GenreTrackTableModel::setTracks(const QVector<int>& indices) { beginResetModel(); m_indices = indices; endResetModel(); }

void GenreTrackTableModel::setNowPlaying(const QString& path, bool playing) {
    const QString old = m_nowPath; m_nowPath = path; m_playing = playing;
    refreshPath(old); refreshPath(path);
}

void GenreTrackTableModel::refreshPath(const QString& path) {
    if (path.isEmpty() || !m_library) return;
    for (int r = 0; r < m_indices.size(); ++r) {
        const int ti = m_indices.at(r);
        if (ti >= 0 && ti < m_library->size() && m_library->at(ti).path == path)
            emit dataChanged(index(r, 0), index(r, ColCount - 1), {Qt::DecorationRole});
    }
}

// ============================================================== GenreListModel

GenreListModel::GenreListModel(TrackLibrary* library, QObject* parent)
    : QAbstractListModel(parent), m_library(library) {
    if (m_library) {
        connect(m_library, &TrackLibrary::libraryChanged, this, &GenreListModel::rebuild);
        connect(m_library, &TrackLibrary::trackChanged, this, &GenreListModel::rebuild);
    }
    rebuild();
}

int GenreListModel::rowCount(const QModelIndex& parent) const { return parent.isValid() ? 0 : m_genres.size(); }

QVariant GenreListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_genres.size()) return {};
    const GenreEntry& g = m_genres.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole: return g.name;
    case SongCountRole: return g.songCount();
    case DurationRole: return g.durationMs;
    case IsAllRole: return g.key.isEmpty();
    case AlbumCountRole: return countAlbumsFor(m_library, g.trackIndices);
    default: return {};
    }
}

bool GenreListModel::matches(const Track& t) const {
    if (m_searchText.isEmpty()) return true;
    return genreNameFor(t).contains(m_searchText, Qt::CaseInsensitive) ||
           t.title.contains(m_searchText, Qt::CaseInsensitive) ||
           t.artist.contains(m_searchText, Qt::CaseInsensitive) ||
           t.album.contains(m_searchText, Qt::CaseInsensitive);
}

void GenreListModel::setSearchText(const QString& text) {
    if (text == m_searchText) return;
    m_searchText = text;
    rebuild();
}

void GenreListModel::rebuild() {
    beginResetModel();
    m_genres.clear();
    if (m_library) {
        QHash<QString, int> byKey;
        QCollator coll; coll.setCaseSensitivity(Qt::CaseInsensitive);
        for (int i = 0; i < m_library->size(); ++i) {
            const Track& t = m_library->at(i);
            if (!matches(t)) continue;
            const QString name = genreNameFor(t);
            const QString key = name.toLower();
            int pos = byKey.value(key, -1);
            if (pos < 0) {
                GenreEntry e; e.key = key; e.name = name;
                byKey.insert(key, m_genres.size()); m_genres.append(e); pos = m_genres.size() - 1;
            }
            GenreEntry& e = m_genres[pos];
            e.trackIndices.append(i);
            e.durationMs += qMax<qint64>(0, t.durationMs);
        }
        for (GenreEntry& e : m_genres) {
            std::stable_sort(e.trackIndices.begin(), e.trackIndices.end(), [this, &coll](int a, int b) {
                const Track& ta = m_library->at(a), tb = m_library->at(b);
                int c = naturalCompare(ta.title, tb.title, coll); if (c != 0) return c < 0;
                c = naturalCompare(ta.artist, tb.artist, coll); if (c != 0) return c < 0;
                return naturalCompare(ta.album, tb.album, coll) < 0;
            });
        }
        std::stable_sort(m_genres.begin(), m_genres.end(), [&coll](const GenreEntry& a, const GenreEntry& b) {
            const bool au = a.name.compare(QObject::tr("Unknown Genre"), Qt::CaseInsensitive) == 0;
            const bool bu = b.name.compare(QObject::tr("Unknown Genre"), Qt::CaseInsensitive) == 0;
            if (au != bu) return bu;
            return naturalCompare(a.name, b.name, coll) < 0;
        });
        GenreEntry all; all.key.clear(); all.name = tr("All Genres");
        for (const GenreEntry& e : m_genres) { all.durationMs += e.durationMs; all.trackIndices += e.trackIndices; }
        if (m_searchText.isEmpty() || !m_genres.isEmpty()) m_genres.prepend(all);
    }
    endResetModel();
    emit changed();
}

int GenreListModel::genreCount() const { int n = 0; for (const GenreEntry& g : m_genres) if (!g.key.isEmpty()) ++n; return n; }
int GenreListModel::totalSongs() const { return m_genres.isEmpty() ? 0 : m_genres.first().songCount(); }
qint64 GenreListModel::totalDurationMs() const { return m_genres.isEmpty() ? 0 : m_genres.first().durationMs; }

// ============================================================== GenreListDelegate

GenreListDelegate::GenreListDelegate(QObject* parent) : QStyledItemDelegate(parent) {}
QSize GenreListDelegate::sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const { return QSize(210, 48); }
void GenreListDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    const bool selected = option.state & QStyle::State_Selected;
    if (selected) painter->fillRect(option.rect, QColor(0xEE, 0xF0, 0xF1));
    else if (option.state & QStyle::State_MouseOver) painter->fillRect(option.rect, QColor(0xEE, 0xF0, 0xF1));

    const QRect r = option.rect.adjusted(10, 8, -10, -8);
    const QRect iconRect(r.left(), r.top() + (r.height() - 28) / 2, 28, 28);
    painter->setPen(Qt::NoPen); painter->setBrush(QColor(0xE6, 0xEC, 0xF4));
    painter->drawRoundedRect(iconRect, 6, 6);
    painter->setPen(QPen(QColor(0x6F, 0x86, 0xA3), 1.6)); painter->setBrush(Qt::NoBrush);
    QPainterPath tag;
    tag.moveTo(iconRect.left() + 8, iconRect.top() + 8);
    tag.lineTo(iconRect.left() + 16, iconRect.top() + 8);
    tag.lineTo(iconRect.left() + 21, iconRect.top() + 13);
    tag.lineTo(iconRect.left() + 13, iconRect.top() + 21);
    tag.lineTo(iconRect.left() + 8, iconRect.top() + 16);
    tag.closeSubpath();
    painter->drawPath(tag);
    painter->setBrush(QColor(0x6F, 0x86, 0xA3)); painter->setPen(Qt::NoPen);
    painter->drawEllipse(QPointF(iconRect.left() + 11.5, iconRect.top() + 11.5), 1.4, 1.4);

    const int textLeft = iconRect.right() + 10;
    QFont f = option.font; f.setPixelSize(12); painter->setFont(f); painter->setPen(QColor(0x26, 0x26, 0x26));
    const QRect nameRect(textLeft, r.top(), r.right() - textLeft, 18);
    painter->drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter,
                      QFontMetrics(f).elidedText(index.data(GenreListModel::NameRole).toString(), Qt::ElideRight, nameRect.width()));
    f.setPixelSize(11); painter->setFont(f); painter->setPen(QColor(0x78, 0x82, 0x8F));
    const int songs = index.data(GenreListModel::SongCountRole).toInt();
    painter->drawText(QRect(textLeft, nameRect.bottom() + 1, nameRect.width(), 14), Qt::AlignLeft | Qt::AlignVCenter,
                      tr("%1 %2").arg(songs).arg(songs == 1 ? tr("song") : tr("songs")));
    painter->restore();
}

// ============================================================== GenresView

GenresView::GenresView(TrackLibrary* library, QWidget* parent) : QWidget(parent), m_library(library) {
    m_model = new GenreListModel(library, this);
    buildUi();
    connect(m_model, &GenreListModel::changed, this, [this]() { ensureDefaultSelection(); });
    connect(m_list->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex&, const QModelIndex&) { rebuildDetail(); });
    ensureDefaultSelection();
}

void GenresView::buildUi() {
    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);

    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->setHandleWidth(1);
    m_splitter->setChildrenCollapsible(false);
    m_splitter->setStyleSheet(QStringLiteral("QSplitter::handle { background: #D7DDE5; }"));

    m_list = new QListView;
    m_list->setObjectName(QStringLiteral("genreList"));
    m_list->setModel(m_model);
    m_list->setItemDelegate(new GenreListDelegate(m_list));
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setMouseTracking(true);
    m_list->setMinimumWidth(180);
    m_list->setUniformItemSizes(true);

    QWidget* detailHost = new QWidget;
    detailHost->setObjectName(QStringLiteral("artistDetailHost"));
    auto* dl = new QVBoxLayout(detailHost);
    dl->setContentsMargins(18, 14, 18, 14);
    dl->setSpacing(8);

    m_detailTitle = new QLabel; m_detailTitle->setObjectName(QStringLiteral("artistDetailTitle"));
    m_detailSub = new QLabel; m_detailSub->setObjectName(QStringLiteral("artistDetailSub"));
    auto* actions = new QHBoxLayout; actions->setSpacing(8);
    m_play = new QPushButton(tr("Play")); m_play->setObjectName(QStringLiteral("albumPlay")); m_play->setIcon(Theme::sidebarIcon(Glyph::Play));
    m_shuffle = new QPushButton(tr("Shuffle")); m_shuffle->setObjectName(QStringLiteral("albumShuffle")); m_shuffle->setIcon(Theme::sidebarIcon(Glyph::Shuffle));
    actions->addWidget(m_play); actions->addWidget(m_shuffle); actions->addStretch(1);
    dl->addWidget(m_detailTitle); dl->addWidget(m_detailSub); dl->addLayout(actions);

    m_trackModel = new GenreTrackTableModel(m_library, this);
    m_table = new QTableView;
    m_table->setObjectName(QStringLiteral("genreTable"));
    m_table->setModel(m_trackModel);
    m_table->setHorizontalHeader(new SongHeader(Qt::Horizontal, m_table));
    m_table->verticalHeader()->hide();
    m_table->verticalHeader()->setDefaultSectionSize(24);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->setShowGrid(false);
    m_table->setFrameShape(QFrame::NoFrame);
    m_table->setIconSize(QSize(14, 14));
    m_table->horizontalHeader()->setHighlightSections(false);
    m_table->horizontalHeader()->setSectionsMovable(false);
    m_table->horizontalHeader()->setStretchLastSection(false);
    m_table->horizontalHeader()->setFixedHeight(22);
    m_table->horizontalHeader()->resizeSection(GenreTrackTableModel::ColPlaying, 28);
    m_table->horizontalHeader()->resizeSection(GenreTrackTableModel::ColArtist, 170);
    m_table->horizontalHeader()->resizeSection(GenreTrackTableModel::ColAlbum, 180);
    m_table->horizontalHeader()->resizeSection(GenreTrackTableModel::ColTime, 65);
    m_table->horizontalHeader()->resizeSection(GenreTrackTableModel::ColYear, 60);
    m_table->horizontalHeader()->resizeSection(GenreTrackTableModel::ColGenre, 120);
    m_table->horizontalHeader()->setSectionResizeMode(GenreTrackTableModel::ColPlaying, QHeaderView::Fixed);
    m_table->horizontalHeader()->setSectionResizeMode(GenreTrackTableModel::ColName, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(GenreTrackTableModel::ColArtist, QHeaderView::Interactive);
    m_table->horizontalHeader()->setSectionResizeMode(GenreTrackTableModel::ColAlbum, QHeaderView::Interactive);
    m_table->horizontalHeader()->setSectionResizeMode(GenreTrackTableModel::ColTime, QHeaderView::Fixed);
    m_table->horizontalHeader()->setSectionResizeMode(GenreTrackTableModel::ColYear, QHeaderView::Fixed);
    m_table->horizontalHeader()->setSectionResizeMode(GenreTrackTableModel::ColGenre, QHeaderView::Interactive);
    dl->addWidget(m_table, 1);

    m_empty = new QLabel(tr("No audio files in your library.\n\nAdd music to see genres here."));
    m_empty->setObjectName(QStringLiteral("albumEmpty"));
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setWordWrap(true);
    m_empty->hide();
    dl->addWidget(m_empty, 1);

    m_splitter->addWidget(m_list);
    m_splitter->addWidget(detailHost);
    m_splitter->setStretchFactor(0, 0);
    m_splitter->setStretchFactor(1, 1);
    m_splitter->setSizes({230, 810});
    root->addWidget(m_splitter);

    connect(m_play, &QPushButton::clicked, this, [this]() { emit playRequested(allTrackIndices(), false); });
    connect(m_shuffle, &QPushButton::clicked, this, [this]() { emit playRequested(allTrackIndices(), true); });
    connect(m_table, &QTableView::doubleClicked, this, [this](const QModelIndex& idx) {
        if (idx.isValid()) emit trackActivated(allTrackIndices(), idx.row());
    });
}

QVector<int> GenresView::allTrackIndices() const {
    const QModelIndex cur = m_list->currentIndex();
    if (!cur.isValid()) return {};
    return m_model->genreAt(cur.row()).trackIndices;
}

void GenresView::rebuildDetail() {
    const QModelIndex cur = m_list->currentIndex();
    if (!cur.isValid() || m_model->totalSongs() <= 0) {
        m_detailTitle->setText(tr("Genres"));
        m_detailSub->clear();
        m_table->hide(); m_empty->show();
        m_play->setEnabled(false); m_shuffle->setEnabled(false);
        return;
    }
    const GenreEntry& g = m_model->genreAt(cur.row());
    m_empty->hide(); m_table->show();
    m_detailTitle->setText(g.name);
    const int albums = countAlbumsFor(m_library, g.trackIndices);
    const qint64 minutes = qMax<qint64>(0, (g.durationMs + 30000) / 60000);
    m_detailSub->setText(tr("%1 %2, %3 %4, %5 min")
                             .arg(albums).arg(albums == 1 ? tr("album") : tr("albums"))
                             .arg(g.songCount()).arg(g.songCount() == 1 ? tr("song") : tr("songs"))
                             .arg(minutes));
    static_cast<GenreTrackTableModel*>(m_trackModel)->setTracks(g.trackIndices);
    updateColumnVisibility();
    m_play->setEnabled(g.songCount() > 0);
    m_shuffle->setEnabled(g.songCount() > 0);
}

void GenresView::updateColumnVisibility() {
    const QModelIndex cur = m_list->currentIndex();
    const bool allGenres = cur.isValid() && m_model->genreAt(cur.row()).key.isEmpty();
    m_table->setColumnHidden(GenreTrackTableModel::ColGenre, !allGenres);
}

void GenresView::setSearchText(const QString& text) {
    const QString prevKey = m_list->currentIndex().isValid() ? m_model->genreAt(m_list->currentIndex().row()).key : QString();
    m_model->setSearchText(text);
    if (m_model->rowCount() <= 0) { m_list->clearSelection(); m_list->setCurrentIndex(QModelIndex()); rebuildDetail(); return; }
    int row = 0;
    for (int i = 0; i < m_model->rowCount(); ++i) if (m_model->genreAt(i).key == prevKey) { row = i; break; }
    const QModelIndex idx = m_model->index(row);
    m_list->setCurrentIndex(idx);
    m_list->selectionModel()->select(idx, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    rebuildDetail();
}

void GenresView::setNowPlaying(const QString& path) { m_nowPath = path; if (m_trackModel) m_trackModel->setNowPlaying(path, m_playing); }
void GenresView::setPlaying(bool playing) { m_playing = playing; if (m_trackModel) m_trackModel->setNowPlaying(m_nowPath, playing); }

int GenresView::visibleGenreCount() const { return m_model->genreCount(); }
int GenresView::visibleSongCount() const { return m_model->totalSongs(); }
qint64 GenresView::visibleDurationMs() const { return m_model->totalDurationMs(); }
void GenresView::playSelected(bool shuffle) { emit playRequested(allTrackIndices(), shuffle); }

void GenresView::ensureDefaultSelection() {
    if (m_model->rowCount() <= 0 || m_model->totalSongs() <= 0) {
        m_list->clearSelection(); m_list->setCurrentIndex(QModelIndex()); rebuildDetail(); return;
    }
    if (!m_list->currentIndex().isValid()) {
        const QModelIndex first = m_model->index(0, 0);
        m_list->setCurrentIndex(first);
        m_list->selectionModel()->select(first, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        m_list->scrollTo(first);
        rebuildDetail();
        return;
    }
    rebuildDetail();
}
