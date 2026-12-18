#pragma once

#include <QColor>
#include <QHash>
#include <QImage>
#include <QSet>
#include <QString>

class QPainter;
class QPixmap;
class QRectF;

// Pemuat sampul bersama: dipakai LCD, grid album, dan halaman detail.
// Hasil dibaca sekali lalu di-cache supaya menggambar ulang kartu tidak
// berulang kali mem-parsing ID3 atau memindai folder.
namespace CoverArt {

// Sampul dari tag/custom/folder di sekitar lagu. Kosong bila tidak ada.
QImage load(const QString& trackPath);

// Buang cache satu lagu (dipanggil setelah sampul baru disimpan).
void refresh(const QString& trackPath);

// Menggambar sampul persegi bersudut membulat, opsional dengan border tipis.
void drawRounded(QPainter& painter, const QRectF& rect, const QImage& image, qreal radius,
                 const QColor& border = QColor());

// Versi QPixmap untuk QLabel (mis. sampul besar di halaman detail).
QPixmap roundedPixmap(const QImage& image, int size, qreal radius, const QColor& border = QColor());

}  // namespace CoverArt
