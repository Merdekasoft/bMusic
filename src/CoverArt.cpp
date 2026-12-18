#include "CoverArt.h"

#include "Id3Reader.h"
#include "LibraryStore.h"
#include "Theme.h"
#include "Widgets.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QScreen>
#include <QSize>
#include <QtMath>

namespace CoverArt {

namespace {

QHash<QString, QImage> g_cache;
QSet<QString> g_missing;

}  // namespace

QImage load(const QString& trackPath) {
    if (trackPath.isEmpty()) return {};
    const auto cached = g_cache.constFind(trackPath);
    if (cached != g_cache.constEnd()) return cached.value();
    if (g_missing.contains(trackPath)) return {};

    QImage image = LibraryStore::loadCover(trackPath);
    if (image.isNull()) image = Id3Reader::cover(trackPath);

    // Sampul file di folder yang sama (cover/folder/front/album/...).
    if (image.isNull()) {
        const QDir dir(QFileInfo(trackPath).absolutePath());
        static const char* kNames[] = {"cover", "folder", "front", "album", "thumb", "artwork", "art"};
        static const char* kExts[] = {"jpg", "jpeg", "png", "webp", "bmp", "gif"};
        for (const char* n : kNames) {
            for (const char* e : kExts) {
                const QString candidate =
                    dir.filePath(QStringLiteral("%1.%2").arg(QLatin1String(n), QLatin1String(e)));
                if (!QFile::exists(candidate)) continue;
                image.load(candidate);
                if (!image.isNull()) break;
            }
            if (!image.isNull()) break;
        }
    }

    if (image.isNull()) {
        g_missing.insert(trackPath);
        return {};
    }
    g_cache.insert(trackPath, image);
    return image;
}

void refresh(const QString& trackPath) {
    g_cache.remove(trackPath);
    g_missing.remove(trackPath);
}

void drawRounded(QPainter& painter, const QRectF& rect, const QImage& image, qreal radius,
                 const QColor& border) {
    if (!rect.isValid()) return;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    QPainterPath clip;
    clip.addRoundedRect(rect, radius, radius);
    painter.setClipPath(clip);

    const QImage src = image.isNull() ? Theme::placeholderCover(qCeil(qMax(rect.width(), rect.height()) * 2))
                                      : image;
    const qreal dpr = painter.device() ? painter.device()->devicePixelRatioF() : 1.0;
    const int px = qMax(1, qCeil(qMax(rect.width(), rect.height()) * dpr));
    QImage scaled = src.scaled(px, px, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    if (scaled.width() > px) scaled = scaled.copy((scaled.width() - px) / 2, 0, px, px);
    if (scaled.height() > px) scaled = scaled.copy(0, (scaled.height() - px) / 2, px, px);
    painter.drawImage(rect, scaled);

    if (border.isValid()) {
        painter.setPen(QPen(border, 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    }
    painter.restore();
}

QPixmap roundedPixmap(const QImage& image, int size, qreal radius, const QColor& border) {
    Q_UNUSED(border);
    const qreal dpr = QGuiApplication::primaryScreen()
                          ? QGuiApplication::primaryScreen()->devicePixelRatio()
                          : 1.0;
    return createRoundedPixmap(QPixmap::fromImage(image), QSize(size, size), radius, dpr);
}

}  // namespace CoverArt
