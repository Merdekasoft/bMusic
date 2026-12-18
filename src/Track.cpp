#include "Track.h"

#include "Id3Reader.h"

#include <QDateTime>
#include <QFileInfo>

Track Track::fromFile(const QString& path) {
    const QFileInfo fi(path);
    const Id3Info info = Id3Reader::read(path);

    Track t;
    t.id = path;
    t.path = path;
    t.title = info.title.isEmpty() ? fi.completeBaseName() : info.title;
    t.artist = info.artist;
    t.album = info.album;
    t.genre = info.genre;
    t.year = info.year;
    t.trackNo = info.trackNo;
    t.durationMs = info.durationMs;
    t.sizeBytes = info.sizeBytes > 0 ? info.sizeBytes : fi.size();
    t.mtimeSecs = fi.lastModified().toSecsSinceEpoch();
    t.addedSecs = QDateTime::currentSecsSinceEpoch();
    return t;
}
