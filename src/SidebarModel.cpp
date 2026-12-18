#include "SidebarModel.h"

#include "PlaylistManager.h"
#include "Theme.h"

#include <QIcon>
#include <QSignalBlocker>

SidebarModel::SidebarModel(PlaylistManager* pm, QObject* parent)
    : QAbstractItemModel(parent), m_pm(pm) {
    buildTree();
    if (m_pm) connect(m_pm, &PlaylistManager::playlistsChanged, this, &SidebarModel::refreshPlaylists);
}

SidebarModel::~SidebarModel() { delete m_root; }

void SidebarModel::buildTree() {
    delete m_root;
    m_root = new SidebarNode;
    m_root->type = SidebarNode::Section;
    m_root->name = QStringLiteral("");

    // LIBRARY section
    m_librarySection = new SidebarNode;
    m_librarySection->type = SidebarNode::Section;
    m_librarySection->name = tr("LIBRARY");
    m_librarySection->parent = m_root;
    m_root->children.append(m_librarySection);

    auto addLib = [&](const QString& name, const QString& tip, SidebarNode::Type t, int col, SourceType st) {
        auto* n = new SidebarNode;
        n->type = t;
        n->name = name;
        n->tooltip = tip;
        n->libraryColumn = col;
        n->source.type = st;
        n->parent = m_librarySection;
        m_librarySection->children.append(n);
        if (st == SourceType::Music) m_musicNode = n;
        return n;
    };
    addLib(tr("Music"), tr("Show all songs"), SidebarNode::LibraryItem, 0, SourceType::Music);
    addLib(tr("Artists"), tr("Browse by artist"), SidebarNode::LibraryItem, 3, SourceType::Artists);
    addLib(tr("Albums"), tr("Browse by album"), SidebarNode::LibraryItem, 4, SourceType::Albums);
    addLib(tr("Genres"), tr("Browse by genre"), SidebarNode::LibraryItem, 5, SourceType::Genres);
    addLib(tr("Recently Added"), tr("Newest first"), SidebarNode::LibraryItem, 2, SourceType::RecentlyAdded);
    addLib(tr("Radio"), tr("Internet radio stations"), SidebarNode::LibraryItem, -1, SourceType::Radio);

    // PLAYLISTS section
    m_playlistSection = new SidebarNode;
    m_playlistSection->type = SidebarNode::Section;
    m_playlistSection->name = tr("PLAYLISTS");
    m_playlistSection->parent = m_root;
    m_root->children.append(m_playlistSection);

    auto addSmart = [&](const QString& name, SourceType st) {
        auto* n = new SidebarNode;
        n->type = SidebarNode::SmartPlaylist;
        n->name = name;
        n->tooltip = name;
        n->source.type = st;
        n->parent = m_playlistSection;
        m_playlistSection->children.append(n);
    };
    addSmart(tr("Recently Played"), SourceType::RecentlyPlayed);
    addSmart(tr("Top 25 Most Played"), SourceType::TopPlayed);

    refreshPlaylists();
}

void SidebarModel::refreshPlaylists() {
    if (!m_playlistSection || !m_pm) return;

    // Pakai insert/remove rows, bukan reset model: ekspansi seksi dan selection
    // view tetap bertahan saat playlist ditambah/diubah.
    const QModelIndex parentIdx = index(1, 0);
    int first = m_playlistSection->children.size();
    for (int i = 0; i < m_playlistSection->children.size(); ++i) {
        if (m_playlistSection->children.at(i)->type == SidebarNode::UserPlaylist) {
            first = i;
            break;
        }
    }
    const int oldCount = m_playlistSection->children.size() - first;
    if (oldCount > 0) {
        beginRemoveRows(parentIdx, first, first + oldCount - 1);
        for (int i = m_playlistSection->children.size() - 1; i >= first; --i) {
            delete m_playlistSection->children.takeAt(i);
        }
        endRemoveRows();
    }

    QList<SidebarNode*> fresh;
    fresh.reserve(m_pm->count());
    for (int i = 0; i < m_pm->count(); ++i) {
        auto* n = new SidebarNode;
        n->type = SidebarNode::UserPlaylist;
        n->name = m_pm->nameAt(i);
        n->tooltip = n->name;
        n->playlistIndex = i;
        n->source.type = SourceType::UserPlaylist;
        n->source.playlistId = m_pm->idAt(i);
        n->parent = m_playlistSection;
        fresh.append(n);
    }
    if (!fresh.isEmpty()) {
        beginInsertRows(parentIdx, first, first + fresh.size() - 1);
        for (SidebarNode* n : fresh) m_playlistSection->children.append(n);
        endInsertRows();
    }
}

QModelIndex SidebarModel::index(int row, int column, const QModelIndex& parent) const {
    if (column != 0) return QModelIndex();
    SidebarNode* parentNode = parent.isValid() ? nodeFromIndex(parent) : m_root;
    if (!parentNode || row < 0 || row >= parentNode->children.size()) return QModelIndex();
    return createIndex(row, column, parentNode->children.at(row));
}

QModelIndex SidebarModel::parent(const QModelIndex& child) const {
    if (!child.isValid()) return QModelIndex();
    SidebarNode* node = static_cast<SidebarNode*>(child.internalPointer());
    if (!node || !node->parent || node->parent == m_root) return QModelIndex();
    SidebarNode* grandparent = node->parent->parent;
    if (!grandparent) return QModelIndex();
    int row = grandparent->children.indexOf(node->parent);
    if (row < 0) return QModelIndex();
    return createIndex(row, 0, node->parent);
}

int SidebarModel::rowCount(const QModelIndex& parent) const {
    SidebarNode* node = parent.isValid() ? nodeFromIndex(parent) : m_root;
    if (!node) return 0;
    return node->children.size();
}

QVariant SidebarModel::data(const QModelIndex& index, int role) const {
    SidebarNode* node = nodeFromIndex(index);
    if (!node) return QVariant();

    switch (role) {
    case Qt::DisplayRole:
    case Qt::EditRole:
        return node->name;
    case Qt::ToolTipRole:
        // Hanya playlist pengguna yang mendapat tooltip (nama panjang bisa terpotong).
        // Item library/seksi tidak: tooltip duplikat di samping kursor membuat hover terlihat
        // seperti label yang bergeser ke kanan.
        return node->type == SidebarNode::UserPlaylist ? node->tooltip : QVariant();
    case SourceRole:
        return QVariant::fromValue(node->source);
    case NodeTypeRole:
        return static_cast<int>(node->type);
    case LibraryColumnRole:
        return node->libraryColumn;
    case PlaylistIndexRole:
        return node->playlistIndex;
    case CollapsedRole:
        return node->collapsed;
    case SectionRole:
        return node->type == SidebarNode::Section;
    default:
        return QVariant();
    }
}

bool SidebarModel::setData(const QModelIndex& index, const QVariant& value, int role) {
    if (!index.isValid() || role != Qt::EditRole) return false;
    SidebarNode* node = nodeFromIndex(index);
    if (!node || node->type != SidebarNode::UserPlaylist || !m_pm) return false;
    const QString name = value.toString().trimmed();
    if (name.isEmpty()) return false;

    // renamePlaylist() memancarkan playlistsChanged yang me-reset model; editor sedang
    // aktif, jadi sinyalnya ditahan dan dataChanged dikirim langsung di sini.
    const QSignalBlocker blocker(m_pm);
    m_pm->renamePlaylist(node->playlistIndex, name);
    node->name = name;
    node->tooltip = name;
    emit dataChanged(index, index, {Qt::DisplayRole, Qt::EditRole, Qt::ToolTipRole});
    return true;
}

Qt::ItemFlags SidebarModel::flags(const QModelIndex& index) const {
    SidebarNode* node = nodeFromIndex(index);
    if (!node) return Qt::NoItemFlags;
    if (node->type == SidebarNode::Section) return Qt::ItemIsEnabled;
    Qt::ItemFlags f = Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled;
    if (node->type == SidebarNode::UserPlaylist) f |= Qt::ItemIsEditable;
    return f;
}

SidebarNode* SidebarModel::nodeFromIndex(const QModelIndex& idx) const {
    if (!idx.isValid()) return nullptr;
    return static_cast<SidebarNode*>(idx.internalPointer());
}

QModelIndex SidebarModel::musicIndex() const {
    if (!m_musicNode || !m_librarySection) return QModelIndex();
    const int row = m_librarySection->children.indexOf(m_musicNode);
    if (row < 0) return QModelIndex();
    return index(row, 0, index(0, 0));
}

Source SidebarModel::sourceAt(const QModelIndex& idx) const {
    SidebarNode* node = nodeFromIndex(idx);
    return node ? node->source : Source{};
}

QModelIndex SidebarModel::findIndex(SidebarNode* parentNode, const QModelIndex& parentIdx,
                                    const Source& source) const {
    if (!parentNode) return QModelIndex();
    for (int i = 0; i < parentNode->children.size(); ++i) {
        SidebarNode* child = parentNode->children.at(i);
        if (child->type != SidebarNode::Section && child->source == source) {
            return index(i, 0, parentIdx);
        }
    }
    return QModelIndex();
}

QModelIndex SidebarModel::indexForSource(const Source& source) const {
    const QModelIndex libIdx = index(0, 0);
    const QModelIndex plIdx = index(1, 0);
    QModelIndex result = findIndex(m_librarySection, libIdx, source);
    if (result.isValid()) return result;
    return findIndex(m_playlistSection, plIdx, source);
}

void SidebarModel::setCollapsed(const QModelIndex& idx, bool collapsed) {
    SidebarNode* node = nodeFromIndex(idx);
    if (!node || node->type != SidebarNode::Section) return;
    node->collapsed = collapsed;
    emit dataChanged(idx, idx, {CollapsedRole});
}

bool SidebarModel::isCollapsed(const QModelIndex& idx) const {
    SidebarNode* node = nodeFromIndex(idx);
    if (!node) return false;
    return node->collapsed;
}

int SidebarModel::libraryModeColumn(LibraryMode m) {
    switch (m) {
    case Music: return 0;
    case Artists: return 3;
    case Albums: return 4;
    case Genres: return 5;
    case RecentlyAdded: return 2;
    }
    return 0;
}
