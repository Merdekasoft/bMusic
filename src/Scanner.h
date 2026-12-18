#pragma once

#include <QObject>
#include <QStringList>

#include <atomic>
#include <memory>

#include "Track.h"

// Pemindai file/folder audio (MP3, Ogg/Opus, FLAC, WAV, M4A/AAC, WMA, WebM).
// Dijalankan di thread terpisah agar UI tetap responsif.
class Scanner : public QObject {
    Q_OBJECT
public:
    explicit Scanner(std::shared_ptr<std::atomic_bool> cancel, QObject* parent = nullptr);

    // Aman dipanggil dari thread mana pun; menghentikan pemindaian yang sedang berjalan.
    void cancel() {
        if (m_cancel) m_cancel->store(true);
    }

public slots:
    // `known` = path yang sudah ada di perpustakaan (dilewati).
    void scan(const QStringList& paths, const QStringList& known);

signals:
    void batchReady(const TrackList& tracks);
    void progress(int scanned);
    void finished();

private:
    // Flag dimiliki bersama MainWindow agar tetap aman setelah Scanner dihapus.
    std::shared_ptr<std::atomic_bool> m_cancel;
};
