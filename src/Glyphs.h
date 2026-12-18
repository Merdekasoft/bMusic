#pragma once

#include <QColor>
#include <QRectF>

class QPainter;

// Semua ikon digambar sebagai vektor (tanpa file gambar eksternal): tajam di semua DPI.
enum class Glyph {
    Prev,
    Play,
    Pause,
    Next,
    Shuffle,
    Repeat,
    RepeatOne,
    SpeakerMuted,
    SpeakerLow,
    SpeakerMedium,
    SpeakerHigh,
    Note,
    Artist,
    Album,
    Genre,
    Recent,
    Search,
    Menu,
    Queue,
    Plus,
    Minimize,
    Maximize,
    Restore,
    Close
};

// Menggambar glyph di tengah `rect` (kotak persegi), diskalakan dari ruang 24x24.
void paintGlyph(QPainter& p, Glyph g, const QRectF& rect, const QColor& color);
