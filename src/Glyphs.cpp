#include "Glyphs.h"

#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>

namespace {

void fillPoly(QPainter& p, std::initializer_list<QPointF> pts) {
    p.drawPolygon(QPolygonF(QList<QPointF>(pts)));
}

}  // namespace

void paintGlyph(QPainter& p, Glyph g, const QRectF& rect, const QColor& c) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = qMin(rect.width(), rect.height()) / 24.0;
    p.translate(rect.center().x() - 12.0 * s, rect.center().y() - 12.0 * s);
    p.scale(s, s);

    const QPen soft(c, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    const QPen line(c, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setBrush(c);
    p.setPen(soft);

    switch (g) {
    case Glyph::Prev:
        fillPoly(p, {{11.2, 6.0}, {11.2, 18.0}, {3.0, 12.0}});
        fillPoly(p, {{21.0, 6.0}, {21.0, 18.0}, {12.8, 12.0}});
        break;
    case Glyph::Next:
        fillPoly(p, {{12.8, 6.0}, {12.8, 18.0}, {21.0, 12.0}});
        fillPoly(p, {{3.0, 6.0}, {3.0, 18.0}, {11.2, 12.0}});
        break;
    case Glyph::Play:
        fillPoly(p, {{6.5, 4.5}, {6.5, 19.5}, {19.5, 12.0}});
        break;
    case Glyph::Pause:
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(5.5, 4.5, 4.5, 15.0), 1.2, 1.2);
        p.drawRoundedRect(QRectF(14.0, 4.5, 4.5, 15.0), 1.2, 1.2);
        break;
    case Glyph::Shuffle: {
        QPainterPath a;
        a.moveTo(2.5, 17.0);
        a.lineTo(6.5, 17.0);
        a.cubicTo(11.0, 17.0, 10.5, 7.0, 15.0, 7.0);
        a.lineTo(17.0, 7.0);
        QPainterPath b;
        b.moveTo(2.5, 7.0);
        b.lineTo(6.5, 7.0);
        b.cubicTo(11.0, 7.0, 10.5, 17.0, 15.0, 17.0);
        b.lineTo(17.0, 17.0);
        p.setPen(line);
        p.setBrush(Qt::NoBrush);
        p.drawPath(a);
        p.drawPath(b);
        p.setBrush(c);
        p.setPen(soft);
        fillPoly(p, {{16.5, 3.5}, {16.5, 10.5}, {22.0, 7.0}});
        fillPoly(p, {{16.5, 13.5}, {16.5, 20.5}, {22.0, 17.0}});
        break;
    }
    case Glyph::Repeat:
    case Glyph::RepeatOne: {
        QPainterPath top;
        top.moveTo(4.0, 13.0);
        top.lineTo(4.0, 11.0);
        top.quadTo(4.0, 7.0, 8.0, 7.0);
        top.lineTo(16.0, 7.0);
        QPainterPath bottom;
        bottom.moveTo(20.0, 11.0);
        bottom.lineTo(20.0, 13.0);
        bottom.quadTo(20.0, 17.0, 16.0, 17.0);
        bottom.lineTo(8.0, 17.0);
        p.setPen(line);
        p.setBrush(Qt::NoBrush);
        p.drawPath(top);
        p.drawPath(bottom);
        p.setBrush(c);
        p.setPen(soft);
        fillPoly(p, {{15.5, 3.5}, {15.5, 10.5}, {21.0, 7.0}});
        fillPoly(p, {{8.5, 13.5}, {8.5, 20.5}, {3.0, 17.0}});
        if (g == Glyph::RepeatOne) {
            QFont f = p.font();
            f.setPixelSize(9);
            f.setBold(true);
            p.setFont(f);
            p.setPen(c);
            p.drawText(QRectF(7.0, 7.5, 10.0, 9.0), Qt::AlignCenter, QStringLiteral("1"));
        }
        break;
    }
    case Glyph::SpeakerMuted:
    case Glyph::SpeakerLow:
    case Glyph::SpeakerMedium:
    case Glyph::SpeakerHigh: {
        p.setPen(soft);
        fillPoly(p, {{3.0, 9.5}, {7.5, 9.5}, {13.0, 5.0}, {13.0, 19.0}, {7.5, 14.5}, {3.0, 14.5}});

        p.setBrush(Qt::NoBrush);
        if (g == Glyph::SpeakerMuted) {
            p.setPen(line);
            p.drawLine(QPointF(15.5, 8.5), QPointF(21.5, 15.5));
            p.drawLine(QPointF(21.5, 8.5), QPointF(15.5, 15.5));
        } else {
            p.setPen(QPen(c, 1.8, Qt::SolidLine, Qt::RoundCap));
            auto arc = [&p](const QRectF& r) {
                QPainterPath path;
                path.arcMoveTo(r, -42.0);
                path.arcTo(r, -42.0, 84.0);
                p.drawPath(path);
            };
            if (g == Glyph::SpeakerLow) arc(QRectF(11.0, 9.0, 6.0, 6.0));
            else if (g == Glyph::SpeakerMedium) arc(QRectF(8.0, 6.5, 10.0, 11.0));
            else {
                arc(QRectF(9.0, 8.0, 8.0, 8.0));
                arc(QRectF(5.0, 4.0, 16.0, 16.0));
            }
        }
        break;
    }
    case Glyph::Note: {
        p.setPen(Qt::NoPen);
        p.save();
        p.translate(8.5, 17.5);
        p.rotate(-20.0);
        p.drawEllipse(QPointF(0, 0), 4.0, 3.1);
        p.restore();
        p.drawRect(QRectF(11.3, 4.5, 1.9, 13.0));
        QPainterPath flag;
        flag.moveTo(13.0, 4.0);
        flag.cubicTo(16.0, 5.5, 20.0, 6.0, 19.5, 11.5);
        flag.cubicTo(18.5, 9.2, 16.0, 8.8, 13.0, 8.4);
        flag.closeSubpath();
        p.drawPath(flag);
        break;
    }
    case Glyph::Artist: {
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(12.0, 8.0), 4.2, 4.2);
        QPainterPath body;
        body.moveTo(4.0, 20.0);
        body.cubicTo(4.0, 13.0, 20.0, 13.0, 20.0, 20.0);
        body.closeSubpath();
        p.drawPath(body);
        break;
    }
    case Glyph::Album:
        p.setPen(line);
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(12.0, 12.0), 8.0, 8.0);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawEllipse(QPointF(12.0, 12.0), 2.6, 2.6);
        break;
    case Glyph::Genre:
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(4.0, 4.0, 7.0, 7.0), 1.6, 1.6);
        p.drawRoundedRect(QRectF(13.0, 4.0, 7.0, 7.0), 1.6, 1.6);
        p.drawRoundedRect(QRectF(4.0, 13.0, 7.0, 7.0), 1.6, 1.6);
        p.drawRoundedRect(QRectF(13.0, 13.0, 7.0, 7.0), 1.6, 1.6);
        break;
    case Glyph::Recent:
        p.setPen(line);
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(12.0, 12.0), 8.5, 8.5);
        p.drawLine(QPointF(12.0, 7.0), QPointF(12.0, 12.0));
        p.drawLine(QPointF(12.0, 12.0), QPointF(15.8, 14.2));
        break;
    case Glyph::Search:
        p.setPen(QPen(c, 2.2, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(10.5, 10.5), 6.0, 6.0);
        p.drawLine(QPointF(15.0, 15.0), QPointF(20.5, 20.5));
        break;
    case Glyph::Menu:
        p.setPen(QPen(c, 2.0, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawLine(QPointF(4.0, 7.0), QPointF(20.0, 7.0));
        p.drawLine(QPointF(4.0, 12.0), QPointF(20.0, 12.0));
        p.drawLine(QPointF(4.0, 17.0), QPointF(20.0, 17.0));
        break;
    case Glyph::Queue:
        p.setPen(QPen(c, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawLine(QPointF(9.0, 6.5), QPointF(20.0, 6.5));
        p.drawLine(QPointF(9.0, 12.0), QPointF(20.0, 12.0));
        p.drawLine(QPointF(9.0, 17.5), QPointF(20.0, 17.5));
        p.setBrush(c);
        p.setPen(Qt::NoPen);
        fillPoly(p, {{3.0, 8.5}, {3.0, 15.5}, {8.0, 12.0}});
        break;
    case Glyph::Plus:
        p.setPen(QPen(c, 2.2, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawLine(QPointF(12.0, 5.0), QPointF(12.0, 19.0));
        p.drawLine(QPointF(5.0, 12.0), QPointF(19.0, 12.0));
        break;
    case Glyph::Minimize:
        p.setPen(QPen(c, 2.0, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawLine(QPointF(5.0, 12.0), QPointF(19.0, 12.0));
        break;
    case Glyph::Maximize:
        p.setPen(line);
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(5.5, 5.5, 13.0, 13.0));
        break;
    case Glyph::Restore:
        p.setPen(QPen(c, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(4.5, 7.5, 12.0, 12.0));
        p.drawRect(QRectF(7.5, 4.5, 12.0, 12.0));
        break;
    case Glyph::Close:
        p.setPen(QPen(c, 2.0, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawLine(QPointF(6.0, 6.0), QPointF(18.0, 18.0));
        p.drawLine(QPointF(18.0, 6.0), QPointF(6.0, 18.0));
        break;
    }
    p.restore();
}
