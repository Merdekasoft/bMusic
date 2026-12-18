#pragma once

#include <QAbstractItemModel>
#include <QIcon>
#include <QList>
#include <QVariant>

#include "Source.h"

// Satu node sidebar: bisa seksi (header) atau item (Music, Artists, dll.).
struct SidebarNode {
    enum Type { Section, LibraryItem, SmartPlaylist, UserPlaylist };
    Type type = LibraryItem;
    int libraryColumn = -1;   // untuk LibraryItem: kolom TrackTableModel (dipakai ikon)
    QString name;
    QString tooltip;
    int playlistIndex = -1;   // untuk UserPlaylist: indeks di PlaylistManager
    Source source;            // disimpan di Qt::UserRole tiap item yang bisa dipilih
    bool collapsed = false;
    SidebarNode* parent = nullptr;
    QList<SidebarNode*> children;
    ~SidebarNode() { qDeleteAll(children); }
};

class PlaylistManager;

// Model tree untuk sidebar: seksi LIBRARY & PLAYLISTS + item + playlist.
class SidebarModel : public QAbstractItemModel {
    Q_OBJECT
public:
    enum Role {
        SourceRole = Qt::UserRole,
        NodeTypeRole = Qt::UserRole + 1,
        LibraryColumnRole,
        PlaylistIndexRole,
        CollapsedRole,
        SectionRole
    };

    explicit SidebarModel(PlaylistManager* pm, QObject* parent = nullptr);
    ~SidebarModel() override;

    QModelIndex index(int row, int column, const QModelIndex& parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex& child) const override;
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override { Q_UNUSED(parent); return 1; }
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex& index, const QVariant& value, int role = Qt::EditRole) override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;

    SidebarNode* nodeFromIndex(const QModelIndex& idx) const;
    PlaylistManager* playlistManager() const { return m_pm; }
    QModelIndex musicIndex() const;
    QModelIndex indexForSource(const Source& source) const;
    Source sourceAt(const QModelIndex& idx) const;

    void refreshPlaylists();
    void setCollapsed(const QModelIndex& idx, bool collapsed);
    bool isCollapsed(const QModelIndex& idx) const;

    enum LibraryMode { Music = 0, Artists, Albums, Genres, RecentlyAdded };
    static int libraryModeColumn(LibraryMode m);

private:
    void buildTree();
    QModelIndex findIndex(SidebarNode* parentNode, const QModelIndex& parentIdx,
                          const Source& source) const;

    SidebarNode* m_root = nullptr;
    PlaylistManager* m_pm = nullptr;
    SidebarNode* m_librarySection = nullptr;
    SidebarNode* m_playlistSection = nullptr;
    SidebarNode* m_musicNode = nullptr;
};
