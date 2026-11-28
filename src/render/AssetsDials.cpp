#include "RasterAssets.h"
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QColor>
#include <QFont>
#include <QtMath>
#include <QRandomGenerator>

void RasterAssets::generateGauges() {
    const int S = 220;
    const QPointF c(S / 2.0, S / 2.0);

    // Speedometer Day
    m_gaugeDialSpeed = QImage(S, S, QImage::Format_ARGB32_Premultiplied);
    m_gaugeDialSpeed.fill(Qt::transparent);
    {
        QPainter p(&m_gaugeDialSpeed);
        p.setRenderHint(QPainter::Antialiasing, true);

        QRadialGradient bg(c, S / 2.0);
        bg.setColorAt(0.0, QColor(14, 16, 20));
        bg.setColorAt(0.85, QColor(8, 10, 12));
        bg.setColorAt(0.95, QColor(35, 40, 48));
        bg.setColorAt(1.0, QColor(10, 12, 15));
        p.setBrush(bg);
        p.setPen(QPen(QColor(55, 60, 72), 2));
        p.drawEllipse(c, S / 2.0 - 4, S / 2.0 - 4);

        QFont f("Arial", 9, QFont::Bold);
        p.setFont(f);
        for (int speed = 0; speed <= 300; speed += 20) {
            qreal angle = 135.0 + (speed / 300.0) * 270.0;
            qreal rad = qDegreesToRadians(angle);
            qreal cosA = qCos(rad);
            qreal sinA = qSin(rad);

            qreal r1 = S / 2.0 - 12;
            qreal r2 = (speed % 40 == 0) ? (S / 2.0 - 24) : (S / 2.0 - 18);
            p.setPen(QPen((speed >= 240) ? QColor(240, 60, 60) : QColor(220, 225, 235), (speed % 40 == 0) ? 2 : 1));
            p.drawLine(QPointF(c.x() + r1 * cosA, c.y() + r1 * sinA),
                       QPointF(c.x() + r2 * cosA, c.y() + r2 * sinA));

            if (speed % 40 == 0) {
                qreal rText = S / 2.0 - 36;
                QRectF tr(c.x() + rText * cosA - 18, c.y() + rText * sinA - 10, 36, 20);
                p.drawText(tr, Qt::AlignCenter, QString::number(speed));
            }
        }
        QFont sf("Arial", 8, QFont::DemiBold);
        p.setFont(sf);
        p.setPen(QColor(140, 150, 170));
        p.drawText(QRectF(c.x() - 40, c.y() + 25, 80, 20), Qt::AlignCenter, "KM / H");
    }

    // Speedometer Night
    m_gaugeDialSpeedNight = QImage(S, S, QImage::Format_ARGB32_Premultiplied);
    m_gaugeDialSpeedNight.fill(Qt::transparent);
    {
        QPainter p(&m_gaugeDialSpeedNight);
        p.setRenderHint(QPainter::Antialiasing, true);

        QRadialGradient bg(c, S / 2.0);
        bg.setColorAt(0.0, QColor(4, 16, 26));
        bg.setColorAt(0.85, QColor(2, 8, 16));
        bg.setColorAt(0.95, QColor(0, 180, 255, 80));
        bg.setColorAt(1.0, QColor(5, 10, 18));
        p.setBrush(bg);
        p.setPen(QPen(QColor(0, 220, 255), 2));
        p.drawEllipse(c, S / 2.0 - 4, S / 2.0 - 4);

        QFont f("Arial", 9, QFont::Bold);
        p.setFont(f);
        for (int speed = 0; speed <= 300; speed += 20) {
            qreal angle = 135.0 + (speed / 300.0) * 270.0;
            qreal rad = qDegreesToRadians(angle);
            qreal cosA = qCos(rad);
            qreal sinA = qSin(rad);

            qreal r1 = S / 2.0 - 12;
            qreal r2 = (speed % 40 == 0) ? (S / 2.0 - 24) : (S / 2.0 - 18);
            p.setPen(QPen((speed >= 240) ? QColor(255, 60, 60) : QColor(0, 240, 255), (speed % 40 == 0) ? 2 : 1));
            p.drawLine(QPointF(c.x() + r1 * cosA, c.y() + r1 * sinA),
                       QPointF(c.x() + r2 * cosA, c.y() + r2 * sinA));

            if (speed % 40 == 0) {
                qreal rText = S / 2.0 - 36;
                QRectF tr(c.x() + rText * cosA - 18, c.y() + rText * sinA - 10, 36, 20);
                p.drawText(tr, Qt::AlignCenter, QString::number(speed));
            }
        }
        QFont sf("Arial", 8, QFont::Bold);
        p.setFont(sf);
        p.setPen(QColor(0, 240, 255));
        p.drawText(QRectF(c.x() - 40, c.y() + 25, 80, 20), Qt::AlignCenter, "KM / H");
    }

    // Tachometer Day
    m_gaugeDialRpm = QImage(S, S, QImage::Format_ARGB32_Premultiplied);
    m_gaugeDialRpm.fill(Qt::transparent);
    {
        QPainter p(&m_gaugeDialRpm);
        p.setRenderHint(QPainter::Antialiasing, true);

        QRadialGradient bg(c, S / 2.0);
        bg.setColorAt(0.0, QColor(14, 16, 20));
        bg.setColorAt(0.85, QColor(8, 10, 12));
        bg.setColorAt(0.95, QColor(35, 40, 48));
        bg.setColorAt(1.0, QColor(10, 12, 15));
        p.setBrush(bg);
        p.setPen(QPen(QColor(55, 60, 72), 2));
        p.drawEllipse(c, S / 2.0 - 4, S / 2.0 - 4);

        qreal redlineStart = 135.0 + (6.5 / 8.0) * 270.0;
        qreal redlineEnd = 405.0;
        p.setPen(QPen(QColor(230, 40, 40, 160), 6));
        QRectF arcRect(16, 16, S - 32, S - 32);
        p.drawArc(arcRect, (int)((360 - redlineEnd) * 16), (int)((redlineEnd - redlineStart) * 16));

        QFont f("Arial", 10, QFont::Bold);
        p.setFont(f);
        for (int rpm = 0; rpm <= 8; ++rpm) {
            qreal angle = 135.0 + (rpm / 8.0) * 270.0;
            qreal rad = qDegreesToRadians(angle);
            qreal cosA = qCos(rad);
            qreal sinA = qSin(rad);

            qreal r1 = S / 2.0 - 12;
            qreal r2 = S / 2.0 - 24;
            p.setPen(QPen((rpm >= 7) ? QColor(240, 60, 60) : QColor(220, 225, 235), 2));
            p.drawLine(QPointF(c.x() + r1 * cosA, c.y() + r1 * sinA),
                       QPointF(c.x() + r2 * cosA, c.y() + r2 * sinA));

            qreal rText = S / 2.0 - 36;
            QRectF tr(c.x() + rText * cosA - 15, c.y() + rText * sinA - 10, 30, 20);
            p.drawText(tr, Qt::AlignCenter, QString::number(rpm));
        }
        QFont sf("Arial", 8, QFont::DemiBold);
        p.setFont(sf);
        p.setPen(QColor(140, 150, 170));
        p.drawText(QRectF(c.x() - 50, c.y() + 25, 100, 20), Qt::AlignCenter, "RPM x 1000");
    }

    // Tachometer Night
    m_gaugeDialRpmNight = QImage(S, S, QImage::Format_ARGB32_Premultiplied);
    m_gaugeDialRpmNight.fill(Qt::transparent);
    {
        QPainter p(&m_gaugeDialRpmNight);
        p.setRenderHint(QPainter::Antialiasing, true);

        QRadialGradient bg(c, S / 2.0);
        bg.setColorAt(0.0, QColor(26, 12, 4));
        bg.setColorAt(0.85, QColor(14, 6, 2));
        bg.setColorAt(0.95, QColor(255, 140, 0, 80));
        bg.setColorAt(1.0, QColor(18, 8, 4));
        p.setBrush(bg);
        p.setPen(QPen(QColor(255, 150, 30), 2));
        p.drawEllipse(c, S / 2.0 - 4, S / 2.0 - 4);

        qreal redlineStart = 135.0 + (6.5 / 8.0) * 270.0;
        qreal redlineEnd = 405.0;
        p.setPen(QPen(QColor(255, 30, 30, 230), 6));
        QRectF arcRect(16, 16, S - 32, S - 32);
        p.drawArc(arcRect, (int)((360 - redlineEnd) * 16), (int)((redlineEnd - redlineStart) * 16));

        QFont f("Arial", 10, QFont::Bold);
        p.setFont(f);
        for (int rpm = 0; rpm <= 8; ++rpm) {
            qreal angle = 135.0 + (rpm / 8.0) * 270.0;
            qreal rad = qDegreesToRadians(angle);
            qreal cosA = qCos(rad);
            qreal sinA = qSin(rad);

            qreal r1 = S / 2.0 - 12;
            qreal r2 = S / 2.0 - 24;
            p.setPen(QPen((rpm >= 7) ? QColor(255, 50, 50) : QColor(255, 180, 50), 2));
            p.drawLine(QPointF(c.x() + r1 * cosA, c.y() + r1 * sinA),
                       QPointF(c.x() + r2 * cosA, c.y() + r2 * sinA));

            qreal rText = S / 2.0 - 36;
            QRectF tr(c.x() + rText * cosA - 15, c.y() + rText * sinA - 10, 30, 20);
            p.drawText(tr, Qt::AlignCenter, QString::number(rpm));
        }
        QFont sf("Arial", 8, QFont::Bold);
        p.setFont(sf);
        p.setPen(QColor(255, 160, 40));
        p.drawText(QRectF(c.x() - 50, c.y() + 25, 100, 20), Qt::AlignCenter, "RPM x 1000");
    }

    // Needle
    const int NW = 14;
    const int NH = 100;
    m_needle = QImage(NW, NH, QImage::Format_ARGB32_Premultiplied);
    m_needle.fill(Qt::transparent);
    {
        QPainter p(&m_needle);
        p.setRenderHint(QPainter::Antialiasing, true);

        QPolygonF needlePoly;
        needlePoly << QPointF(NW / 2.0, 4)
                   << QPointF(NW / 2.0 + 3, NH - 20)
                   << QPointF(NW / 2.0 - 3, NH - 20);

        p.setBrush(QColor(255, 40, 40));
        p.setPen(QPen(QColor(255, 140, 140), 1));
        p.drawPolygon(needlePoly);

        p.setBrush(QColor(25, 28, 32));
        p.setPen(QPen(QColor(80, 85, 95), 1));
        p.drawEllipse(QPointF(NW / 2.0, NH - 16), 8, 8);
        p.setBrush(QColor(255, 40, 40));
        p.drawEllipse(QPointF(NW / 2.0, NH - 16), 3, 3);
    }
}
