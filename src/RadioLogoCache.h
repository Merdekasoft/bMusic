#pragma once

#include <QImage>
#include <QObject>
#include <QSet>
#include <QString>

class QNetworkAccessManager;

// Mengunduh favicon/logo stasiun secara asinkron dan menyimpannya di cache lokal.
class RadioLogoCache : public QObject {
    Q_OBJECT
public:
    explicit RadioLogoCache(QObject* parent = nullptr);

    void requestLogo(const QString& url);
    static QString cachedPath(const QString& url);
    static bool hasCached(const QString& url);

signals:
    void logoReady(const QString& url, const QImage& image);

private:
    QNetworkAccessManager* m_net = nullptr;
    QSet<QString> m_pending;
};
