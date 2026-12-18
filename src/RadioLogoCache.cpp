#include "RadioLogoCache.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QTimer>
#include <QUrl>

namespace {
constexpr int kRequestTimeoutMs = 15000;
}

RadioLogoCache::RadioLogoCache(QObject* parent) : QObject(parent), m_net(new QNetworkAccessManager(this)) {}

QString RadioLogoCache::cachedPath(const QString& url) {
    if (url.isEmpty()) return QString();
    const QString dir = QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)).filePath(QStringLiteral("radio_logos"));
    QDir().mkpath(dir);
    const QByteArray hash = QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Md5).toHex();
    return QDir(dir).filePath(QString::fromLatin1(hash) + QStringLiteral(".png"));
}

bool RadioLogoCache::hasCached(const QString& url) {
    const QString path = cachedPath(url);
    return !path.isEmpty() && QFile::exists(path);
}

void RadioLogoCache::requestLogo(const QString& url) {
    if (url.isEmpty() || m_pending.contains(url)) return;

    // Bila sudah ada di cache disk, biarkan pipeline thumbnail di background yang
    // menanganinya (hindari decode QImage sinkron di main thread).
    if (hasCached(url)) return;

    m_pending.insert(url);
    QNetworkRequest req{QUrl(url)};
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("bMusic/1.0 (radio logo cache)"));
    QNetworkReply* reply = m_net->get(req);
    QTimer::singleShot(kRequestTimeoutMs, reply, [reply]() { reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, url, reply]() {
        QImage image;
        if (reply->error() == QNetworkReply::NoError) {
            const QByteArray data = reply->readAll();
            if (data.isEmpty()) {
                qDebug() << "RadioLogoCache: Empty data for" << url;
            }
            // Save to temporary file first, then read with QImageReader (works better for WebP)
            QTemporaryFile tempFile;
            if (tempFile.open()) {
                tempFile.write(data);
                tempFile.flush();
                tempFile.close();
                
                QImageReader reader(tempFile.fileName());
                reader.setAutoTransform(true);
                
                if (reader.canRead()) {
                    image = reader.read();
                }
            }
        }
        reply->deleteLater();
        m_pending.remove(url);
        if (image.isNull()) {
            emit logoReady(url, QImage());
            return;
        }
        const QString cacheFile = cachedPath(url);
        QSaveFile save(cacheFile);
        if (save.open(QIODevice::WriteOnly)) {
            image.save(&save, "PNG");
            save.commit();
        }
        emit logoReady(url, image);
    });
}
