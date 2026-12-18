#pragma once

#include <QMetaType>
#include <QString>

// Sumber tampilan daftar lagu. Nilai ini disimpan di Qt::UserRole pada SidebarModel
// dan dikirim lewat sinyal SidebarView::sourceChanged.
enum class SourceType {
    Music,
    Artists,
    Albums,
    Genres,
    RecentlyAdded,
    Radio,
    RecentlyPlayed,
    TopPlayed,
    UserPlaylist
};

struct Source {
    SourceType type = SourceType::Music;
    QString playlistId;  // hanya dipakai SourceType::UserPlaylist

    bool operator==(const Source& other) const {
        return type == other.type && playlistId == other.playlistId;
    }
    bool operator!=(const Source& other) const { return !(*this == other); }
};

Q_DECLARE_METATYPE(Source)
