#include "Scanner.h"

#include "AudioFormats.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QSet>

#include <utility>

Scanner::Scanner(std::shared_ptr<std::atomic_bool> cancel, QObject* parent)
    : QObject(parent), m_cancel(std::move(cancel)) {}

void Scanner::scan(const QStringList& paths, const QStringList& known) {
    QSet<QString> seen(known.begin(), known.end());
    TrackList batch;
    int count = 0;

    auto flush = [&]() {
        if (!batch.isEmpty()) {
            emit batchReady(batch);
            batch.clear();
        }
        emit progress(count);
    };

    auto handleFile = [&](const QString& file) {
        const QString abs = QDir::cleanPath(QFileInfo(file).absoluteFilePath());
        if (seen.contains(abs)) return;
        seen.insert(abs);
        batch.append(Track::fromFile(abs));
        ++count;
        if (batch.size() >= 40) flush();
    };

    for (const QString& path : paths) {
        if (m_cancel && m_cancel->load()) break;
        const QFileInfo fi(path);
        if (fi.isDir()) {
            QDirIterator it(fi.absoluteFilePath(), QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                if (m_cancel && m_cancel->load()) break;
                const QString file = it.next();
                if (AudioFormats::isSupported(file)) handleFile(file);
            }
        } else if (fi.isFile() && AudioFormats::isSupported(fi.fileName())) {
            handleFile(fi.absoluteFilePath());
        }
    }

    flush();
    emit finished();
}
