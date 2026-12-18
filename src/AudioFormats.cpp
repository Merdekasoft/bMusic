#include "AudioFormats.h"

#include <QFileInfo>
#include <QSet>

namespace AudioFormats {

namespace {
const QStringList kExtensions = {
    QStringLiteral("mp3"),  QStringLiteral("mp2"),  QStringLiteral("mp1"),  QStringLiteral("mpa"),
    QStringLiteral("ogg"),  QStringLiteral("oga"),  QStringLiteral("opus"), QStringLiteral("spx"),
    QStringLiteral("flac"), QStringLiteral("wav"),  QStringLiteral("m4a"),  QStringLiteral("m4b"),
    QStringLiteral("m4r"),  QStringLiteral("mp4"),  QStringLiteral("aac"),  QStringLiteral("wma"),
    QStringLiteral("asf"),  QStringLiteral("weba"), QStringLiteral("webm"), QStringLiteral("mka"),
};
}  // namespace

QStringList extensions() { return kExtensions; }

QString patterns() {
    QStringList out;
    out.reserve(kExtensions.size());
    for (const QString& ext : kExtensions) out.append(QStringLiteral("*.") + ext);
    return out.join(QLatin1Char(' '));
}

QString fileDialogFilter() {
    return QStringLiteral("Audio Files (%1);;All Files (*)").arg(patterns());
}

bool isSupported(const QString& path) {
    static const QSet<QString> known(kExtensions.begin(), kExtensions.end());
    return known.contains(QFileInfo(path).suffix().toLower());
}

}  // namespace AudioFormats
