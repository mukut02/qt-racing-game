#include "RasterAssets.h"
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QColor>
#include <QFont>
#include <QtMath>
#include <QRandomGenerator>

QImage RasterAssets::createVehicleSprite(VehicleType type, bool rearView, bool brakeLights, bool turnLeft, bool turnRight) {
    const int W = 280;
    const int H = 220;
    QImage car(W, H, QImage::Format_ARGB32_Premultiplied);
    car.fill(Qt::transparent);
    QPainter p(&car);
    p.setRenderHint(QPainter::Antialiasing, true);

    QColor bodyColor;
    int carWidth = 216;
    int carHeight = 106;
    int carY = 76;

    switch (type) {
        case VEHICLE_SPORTS_RED: // VORTEX V12 (Rosso Corsa Crimson Hypercar)
            bodyColor = QColor(220, 28, 34);
            carWidth = 236;
            carHeight = 88;
            carY = 94;
            break;
        case VEHICLE_SEDAN_SILVER: // APEX GT-R (Liquid Gunmetal Titanium Coupe)
            bodyColor = QColor(118, 128, 142);
            carWidth = 224;
            carHeight = 98;
            carY = 84;
            break;
        case VEHICLE_SUV_BLACK: // TITAN ENFORCER (Tactical Emerald-Obsidian Interceptor)
            bodyColor = QColor(28, 48, 38);
            carWidth = 242;
            carHeight = 124;
            carY = 56;
            break;
        case VEHICLE_COMPACT_BLUE: // DRIFT SPEC-R (Solar Amber-Gold JDM Widebody)
            bodyColor = QColor(235, 172, 38);
            carWidth = 234;
            carHeight = 96;
            carY = 86;
            break;
        case VEHICLE_TRUCK_SEMI: // Commercial Semi Truck
            bodyColor = QColor(226, 229, 235);
            carWidth = 248;
            carHeight = 158;
            carY = 22;
            break;
    }

    int cx = W / 2;
    int left = cx - carWidth / 2;
    int right = cx + carWidth / 2;

    // 1. Realistic Road Drop Shadow with Ambient Occlusion
    QRadialGradient shadowGrad(cx, carY + carHeight - 4, carWidth * 0.58);
    shadowGrad.setColorAt(0.0, QColor(8, 10, 14, 210));
    shadowGrad.setColorAt(0.7, QColor(8, 10, 14, 120));
    shadowGrad.setColorAt(1.0, QColor(8, 10, 14, 0));
    p.setBrush(shadowGrad);
    p.setPen(Qt::NoPen);
    p.drawEllipse(cx - carWidth / 2 - 8, carY + carHeight - 16, carWidth + 16, 28);

    // 2. Wide Rubber Performance Tires with Tread Grooves
    auto drawTire = [&](int tx, int ty, int tw, int th) {
        p.setBrush(QColor(18, 20, 24));
        p.setPen(QPen(QColor(10, 11, 14), 1));
        p.drawRoundedRect(tx, ty, tw, th, 5, 5);
        p.setPen(QColor(32, 35, 42));
        for (int i = tx + 4; i < tx + tw - 2; i += 5) {
            p.drawLine(i, ty + 4, i, ty + th - 4);
        }
    };

    if (type == VEHICLE_TRUCK_SEMI) {
        // Dual tandem rear wheels
        drawTire(left + 4, carY + carHeight - 34, 26, 34);
        drawTire(left + 32, carY + carHeight - 34, 26, 34);
        drawTire(right - 58, carY + carHeight - 34, 26, 34);
        drawTire(right - 30, carY + carHeight - 34, 26, 34);
    } else {
        int tireW = (type == VEHICLE_SPORTS_RED) ? 38 : 32;
        drawTire(left + 8, carY + carHeight - 32, tireW, 32);
        drawTire(right - 8 - tireW, carY + carHeight - 32, tireW, 32);
    }

    // 2b. Underglow Lighting (for DRIFT SPEC-R)
    if (type == VEHICLE_COMPACT_BLUE) {
        p.setBrush(QColor(0, 240, 255, 150));
        p.setPen(Qt::NoPen);
        p.drawEllipse(cx - carWidth / 2 + 10, carY + carHeight - 14, carWidth - 20, 16);
    }

    // 3. Sculpted Body Geometry (Distinct silhouettes per car model!)
    QPainterPath body;
    if (type == VEHICLE_TRUCK_SEMI) {
        body.addRoundedRect(left, carY, carWidth, carHeight - 10, 6, 6);
    } else if (type == VEHICLE_SPORTS_RED) {
        // VORTEX V12: low, wide wedge body
        body.moveTo(left + 8, carY + carHeight - 10);
        body.lineTo(right - 8, carY + carHeight - 10);
        body.cubicTo(right + 8, carY + carHeight - 12, right + 6, carY + carHeight * 0.40, right - 16, carY + carHeight * 0.36);
        body.lineTo(right - 44, carY + 8);
        body.lineTo(left + 44, carY + 8);
        body.lineTo(left + 16, carY + carHeight * 0.36);
        body.cubicTo(left - 6, carY + carHeight * 0.40, left - 8, carY + carHeight - 12, left + 8, carY + carHeight - 10);
        body.closeSubpath();
    } else if (type == VEHICLE_COMPACT_BLUE) {
        // DRIFT SPEC-R: Extreme widebody stance with flared rivet overfenders
        body.moveTo(left + 6, carY + carHeight - 10);
        body.lineTo(right - 6, carY + carHeight - 10);
        body.cubicTo(right + 12, carY + carHeight - 14, right + 8, carY + carHeight * 0.46, right - 14, carY + carHeight * 0.42);
        body.lineTo(right - 34, carY + 8);
        body.lineTo(left + 34, carY + 8);
        body.lineTo(left + 14, carY + carHeight * 0.42);
        body.cubicTo(left - 8, carY + carHeight * 0.46, left - 12, carY + carHeight - 14, left + 6, carY + carHeight - 10);
        body.closeSubpath();
    } else if (type == VEHICLE_SUV_BLACK) {
        // TITAN ENFORCER: Muscular, heavy-duty boxy interceptor shoulders
        body.moveTo(left + 8, carY + carHeight - 10);
        body.lineTo(right - 8, carY + carHeight - 10);
        body.lineTo(right - 8, carY + carHeight * 0.50);
        body.lineTo(right - 26, carY + 6);
        body.lineTo(left + 26, carY + 6);
        body.lineTo(left + 8, carY + carHeight * 0.50);
        body.closeSubpath();
    } else {
        // APEX GT-R: Sculpted Twin-Turbo Coupe
        body.moveTo(left + 14, carY + carHeight - 12);
        body.lineTo(right - 14, carY + carHeight - 12);
        body.cubicTo(right + 5, carY + carHeight - 14, right + 4, carY + carHeight * 0.44, right - 12, carY + carHeight * 0.40);
        body.lineTo(right - 36, carY + 6);
        body.lineTo(left + 36, carY + 6);
        body.lineTo(left + 12, carY + carHeight * 0.40);
        body.cubicTo(left - 4, carY + carHeight * 0.44, left - 5, carY + carHeight - 14, left + 14, carY + carHeight - 12);
        body.closeSubpath();
    }

    // 3D Gouraud Vertex Base + True Per-Pixel Blinn-Phong Surface Normal Shader on Car Bodywork
    {
        QImage bodyLayer(W, H, QImage::Format_ARGB32_Premultiplied);
        bodyLayer.fill(Qt::transparent);
        {
            QPainter bp(&bodyLayer);
            bp.setRenderHint(QPainter::Antialiasing, true);
            QLinearGradient bGrad(cx - carWidth / 2, carY, cx + carWidth / 2, carY + carHeight);
            bGrad.setColorAt(0.0, bodyColor.lighter(138));
            bGrad.setColorAt(0.25, bodyColor.lighter(115));
            bGrad.setColorAt(0.55, bodyColor);
            bGrad.setColorAt(0.85, bodyColor.darker(128));
            bGrad.setColorAt(1.0, bodyColor.darker(160));
            bp.setBrush(bGrad);
            bp.setPen(Qt::NoPen);
            bp.drawPath(body);
        }

        // Per-Pixel 3D Phong + Gouraud Illumination Pass across Curved Automotive Bodywork
        // Evaluates N(x,y), L, V, H = normalize(L + V), Diffuse (N.L), Specular (N.H)^48, and Fresnel Rim
        const qreal lx = -0.32, ly = -0.74, lz = 0.59;    // Directional Sun/Sky Light Vector L
        const qreal hx1 = -0.18, hy1 = -0.48, hz1 = 0.86; // Primary Blinn-Phong Halfway Vector H1
        const qreal hx2 = 0.22, hy2 = -0.62, hz2 = 0.75;  // Secondary Sky-Fill Halfway Vector H2
        const int yMin = qMax(0, carY);
        const int yMax = qMin(H - 1, carY + carHeight);
        const int xMin = qMax(0, left - 12);
        const int xMax = qMin(W - 1, right + 12);

        for (int py = yMin; py <= yMax; ++py) {
            QRgb* scan = reinterpret_cast<QRgb*>(bodyLayer.scanLine(py));
            qreal v = (py - carY) / (qreal)qMax(1, carHeight); // [0..1] top to bottom
            for (int px = xMin; px <= xMax; ++px) {
                int alpha = qAlpha(scan[px]);
                if (alpha < 8) {
                    continue;
                }

                qreal u = (px - cx) / (qreal)qMax(1.0, carWidth * 0.5); // [-1..1] left to right
                // Reconstruct 3D multi-volume automotive surface normal N = (nx, ny, nz)
                qreal nx = u * 0.78;
                // Widebody 3D fender flare, C-pillar buttress & wheel-arch bulge normal perturbation
                qreal fenderWave = (v > 0.34 && v < 0.78) ? qSin((v - 0.34) * 3.14159 / 0.44) : 0.0;
                if (qAbs(u) > 0.40) {
                    nx += (u > 0 ? 1.0 : -1.0) * (qAbs(u) - 0.40) * 1.05 * fenderWave;
                }
                // Sharp 3D beltline horizon-reflection crease at v = 0.44 and rear bumper bevel at v = 0.66
                qreal creasePerturb = -0.32 * qExp(-qPow((v - 0.44) / 0.045, 2.0)) + 0.24 * qExp(-qPow((v - 0.64) / 0.055, 2.0));
                qreal ny = (v < 0.42)
                               ? ((v - 0.30) * 1.58 - 0.56)                               // 3D Fastback roof dome & C-pillar slope
                               : ((v - 0.56) * 1.68 - 0.44 * fenderWave + creasePerturb); // 3D haunches & bumper
                nx = qBound(-0.94, nx, 0.94);
                ny = qBound(-0.94, ny, 0.94);
                qreal nz = qSqrt(qMax(0.05, 1.0 - nx * nx - ny * ny));

                // 1. Gouraud / Lambertian Diffuse term: max(0, N . L) + automotive horizon reflection contrast
                qreal nDotL = qMax(0.0, nx * lx + ny * ly + nz * lz);
                qreal horizonBand = 1.0 - 0.28 * qExp(-qPow((v - 0.56) / 0.05, 2.0));
                qreal gouraudDiffuse = (0.42 + 0.78 * nDotL) * horizonBand;

                // 2. Primary Blinn-Phong Clear-Coat Specular lobe: (N . H1)^48
                qreal nDotH1 = qMax(0.0, nx * hx1 + ny * hy1 + nz * hz1);
                qreal p2 = nDotH1 * nDotH1;
                qreal p4 = p2 * p2;
                qreal p16 = p4 * p4;
                qreal phongSpec1 = p16 * p16 * p16; // nDotH1^48

                // 3. Secondary Anisotropic Metallic Flake Sheen: (N . H2)^16
                qreal nDotH2 = qMax(0.0, nx * hx2 + ny * hy2 + nz * hz2);
                qreal s2 = nDotH2 * nDotH2;
                qreal s4 = s2 * s2;
                qreal phongSpec2 = s4 * s4; // nDotH2^16

                // 4. Schlick Fresnel Clear-Coat Environment Rim: (1 - N . V)^3
                qreal oneMinusNdotV = qBound(0.0, 1.0 - nz, 1.0);
                qreal fresnelRim = oneMinusNdotV * oneMinusNdotV * oneMinusNdotV;

                int r0 = qRed(scan[px]);
                int g0 = qGreen(scan[px]);
                int b0 = qBlue(scan[px]);

                int specBoost = qRound(phongSpec1 * 235.0 + phongSpec2 * 72.0 + fresnelRim * 58.0);
                int r = qBound(0, qRound(r0 * gouraudDiffuse) + specBoost, 255);
                int g = qBound(0, qRound(g0 * gouraudDiffuse) + specBoost + qRound(fresnelRim * 8.0), 255);
                int b = qBound(0, qRound(b0 * gouraudDiffuse) + specBoost + qRound(fresnelRim * 18.0), 255);

                // Premultiply by alpha
                r = (r * alpha) / 255;
                g = (g * alpha) / 255;
                b = (b * alpha) / 255;
                scan[px] = qRgba(r, g, b, alpha);
            }
        }
        p.drawImage(0, 0, bodyLayer);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(bodyColor.darker(190), 2));
        p.drawPath(body);
    }

    // Twin Gold Racing Stripes on APEX GT-R
    if (type == VEHICLE_SEDAN_SILVER) {
        p.fillRect(cx - 8, carY + 6, 5, carHeight - 18, QColor(228, 182, 86, 215));
        p.fillRect(cx + 3, carY + 6, 5, carHeight - 18, QColor(228, 182, 86, 215));
    }

    // Carbon fiber deck on DRIFT SPEC-R
    if (type == VEHICLE_COMPACT_BLUE) {
        p.fillRect(cx - 36, carY + 6, 72, 14, QColor(24, 26, 30));
    }

    // Le Mans Dorsal Shark Fin on VORTEX V12
    if (type == VEHICLE_SPORTS_RED) {
        QPolygon sharkFin;
        sharkFin << QPoint(cx - 2, carY - 6) << QPoint(cx + 2, carY - 6)
                 << QPoint(cx + 2, carY + qRound(carHeight * 0.42))
                 << QPoint(cx - 2, carY + qRound(carHeight * 0.42));
        p.setBrush(QColor(22, 25, 30));
        p.setPen(QPen(QColor(215, 38, 48), 1.2));
        p.drawPolygon(sharkFin);
    }

    // Roof Police Strobe Bar on TITAN ENFORCER
    if (type == VEHICLE_SUV_BLACK) {
        QRect strobeBar(cx - 32, carY - 6, 64, 8);
        p.setBrush(QColor(20, 24, 30));
        p.setPen(QPen(QColor(90, 100, 115), 1));
        p.drawRoundedRect(strobeBar, 2, 2);
        p.setBrush(QColor(0, 160, 255));
        p.drawRoundedRect(cx - 30, carY - 5, 28, 6, 1, 1);
        p.setBrush(QColor(255, 35, 45));
        p.drawRoundedRect(cx + 2, carY - 5, 28, 6, 1, 1);
    }

    // 3b. Professional Multi-Volume Automotive Shading:
    if (type != VEHICLE_TRUCK_SEMI) {
        // Exterior wing mirrors
        int mirY = carY + qRound(carHeight * 0.34);
        p.setBrush(bodyColor.darker(125));
        p.setPen(QPen(bodyColor.darker(185), 1.2));
        p.drawRoundedRect(left - 2, mirY, 15, 9, 3, 3);
        p.drawRoundedRect(right - 13, mirY, 15, 9, 3, 3);

        int beltY = carY + qRound(carHeight * 0.41);
        QLinearGradient beltGrad(left + 12, beltY, right - 12, beltY);
        beltGrad.setColorAt(0.0, QColor(255, 255, 255, 35));
        beltGrad.setColorAt(0.25, bodyColor.lighter(175));
        beltGrad.setColorAt(0.5, QColor(255, 255, 255, 195));
        beltGrad.setColorAt(0.75, bodyColor.lighter(175));
        beltGrad.setColorAt(1.0, QColor(255, 255, 255, 35));
        p.setPen(QPen(QBrush(beltGrad), 2.2));
        p.drawLine(left + 14, beltY, right - 14, beltY);

        p.setPen(QPen(QColor(255, 255, 255, 145), 1.8));
        p.drawLine(left + 40, carY + 8, right - 40, carY + 8);
    }

    // Rear Spoilers / Wings (Customized per Car Model)
    if (rearView) {
        if (type == VEHICLE_SEDAN_SILVER) {
            // APEX GT-R: Swan-Neck GT Wing on dual stanchions
            p.setBrush(QColor(18, 20, 24));
            p.setPen(Qt::NoPen);
            p.drawRect(cx - 48, carY + carHeight * 0.36 - 16, 7, 16);
            p.drawRect(cx + 41, carY + carHeight * 0.36 - 16, 7, 16);
            p.setBrush(QColor(36, 40, 48));
            p.setPen(QPen(QColor(218, 175, 92), 1.2));
            p.drawRoundedRect(left + 10, carY + carHeight * 0.36 - 20, carWidth - 20, 7, 2, 2);
        } else if (type == VEHICLE_COMPACT_BLUE) {
            // DRIFT SPEC-R: Massive High-Rise Drift Wing on tall alloy struts
            p.setBrush(QColor(185, 190, 200));
            p.setPen(Qt::NoPen);
            p.drawRect(cx - 56, carY + carHeight * 0.36 - 26, 7, 26);
            p.drawRect(cx + 49, carY + carHeight * 0.36 - 26, 7, 26);
            p.setBrush(QColor(28, 30, 36));
            p.setPen(QPen(QColor(245, 185, 45), 1.5));
            p.drawRoundedRect(left + 2, carY + carHeight * 0.36 - 30, carWidth - 4, 8, 2, 2);
            // Tall drift endplates
            p.setBrush(QColor(235, 172, 38));
            p.drawRoundedRect(left - 2, carY + carHeight * 0.36 - 36, 6, 20, 2, 2);
            p.drawRoundedRect(right - 4, carY + carHeight * 0.36 - 36, 6, 20, 2, 2);
        } else if (type == VEHICLE_SPORTS_RED) {
            // VORTEX V12: Active aero deck spoiler blade
            p.setBrush(QColor(18, 20, 24));
            p.setPen(QPen(QColor(255, 45, 45), 1.5));
            p.drawRoundedRect(left + 12, carY + carHeight * 0.38 - 10, carWidth - 24, 6, 2, 2);
        } else if (type == VEHICLE_SUV_BLACK) {
            // TITAN ENFORCER: Drag Ducktail Spoiler
            p.setBrush(QColor(20, 24, 22));
            p.setPen(QPen(QColor(75, 95, 85), 1.8));
            p.drawRoundedRect(left + 14, carY + carHeight * 0.42 - 8, carWidth - 28, 7, 2, 2);
        }
    }

    if (rearView) {
        // 4. Rear Glass with Defroster Filaments & Interior Headrests
        if (type != VEHICLE_TRUCK_SEMI) {
            QPainterPath rearGlass;
            rearGlass.moveTo(left + 42, carY + 14);
            rearGlass.lineTo(right - 42, carY + 14);
            rearGlass.lineTo(right - 26, carY + carHeight * 0.42);
            rearGlass.lineTo(left + 26, carY + carHeight * 0.42);
            rearGlass.closeSubpath();
            p.setBrush(QColor(16, 22, 32));
            p.setPen(QPen(QColor(36, 42, 52), 1));
            p.drawPath(rearGlass);

            // Diagonal automotive sky reflection streak across rear glass
            {
                QPolygon glassGlare;
                glassGlare << QPoint(left + 52, carY + 15)
                           << QPoint(left + 78, carY + 15)
                           << QPoint(left + 54, carY + qRound(carHeight * 0.41))
                           << QPoint(left + 32, carY + qRound(carHeight * 0.41));
                p.setBrush(QColor(215, 235, 255, 52));
                p.setPen(Qt::NoPen);
                p.drawPolygon(glassGlare);
            }

            // Defroster lines
            p.setPen(QColor(220, 160, 60, 45));
            for (int gy = carY + 20; gy < carY + carHeight * 0.40; gy += 6) {
                p.drawLine(left + 38, gy, right - 38, gy);
            }

            // Headrest silhouettes
            p.setBrush(QColor(10, 12, 16, 200));
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(cx - 45, carY + 22, 22, 18, 5, 5);
            p.drawRoundedRect(cx + 23, carY + 22, 22, 18, 5, 5);

            // Center High-Mounted Stop Lamp (CHMSL)
            QColor chmslColor = brakeLights ? QColor(255, 30, 30) : QColor(140, 20, 20);
            p.setBrush(chmslColor);
            p.drawRoundedRect(cx - 24, carY + 14, 48, 4, 1, 1);
            if (brakeLights) {
                p.setBrush(QColor(255, 60, 60, 120));
                p.drawEllipse(cx - 30, carY + 11, 60, 10);
            }
        }

        // 5. Rear Diffuser & Stainless Exhaust Pipes
        if (type != VEHICLE_TRUCK_SEMI) {
            // Matte Carbon Diffuser
            p.setBrush(QColor(18, 20, 24));
            p.setPen(QPen(QColor(40, 44, 52), 1));
            QRect diffuserRect(cx - 65, carY + carHeight - 18, 130, 14);
            p.drawRoundedRect(diffuserRect, 2, 2);
            // Diffuser fins
            p.fillRect(cx - 45, carY + carHeight - 18, 4, 14, QColor(40, 44, 52));
            p.fillRect(cx - 15, carY + carHeight - 18, 4, 14, QColor(40, 44, 52));
            p.fillRect(cx + 11, carY + carHeight - 18, 4, 14, QColor(40, 44, 52));
            p.fillRect(cx + 41, carY + carHeight - 18, 4, 14, QColor(40, 44, 52));

            // Exhaust tips (Customized per Car Model)
            auto drawExhaust = [&](int ex, int ey, int ew, int eh) {
                p.setBrush(QColor(190, 195, 205));
                p.setPen(QPen(QColor(80, 85, 95), 1));
                p.drawEllipse(ex, ey, ew, eh);
                p.setBrush(QColor(14, 16, 20));
                p.drawEllipse(ex + 2, ey + 2, ew - 4, eh - 4);
            };

            if (type == VEHICLE_SPORTS_RED) {
                // VORTEX V12: Center Triple-Jet Exhaust Cluster (/\)
                drawExhaust(cx - 12, carY + carHeight - 14, 10, 8);
                drawExhaust(cx + 2, carY + carHeight - 14, 10, 8);
                drawExhaust(cx - 5, carY + carHeight - 22, 10, 8);
            } else if (type == VEHICLE_COMPACT_BLUE) {
                // DRIFT SPEC-R: Dual Angled JDM Blast Pipes on left side
                drawExhaust(left + 36, carY + carHeight - 13, 13, 10);
                drawExhaust(left + 52, carY + carHeight - 13, 13, 10);
            } else if (type == VEHICLE_SUV_BLACK) {
                // TITAN ENFORCER: Dual Heavy Rectangular Black-Chrome Exhausts
                p.setBrush(QColor(45, 50, 56));
                p.setPen(QPen(QColor(110, 120, 130), 1.5));
                p.drawRoundedRect(left + 36, carY + carHeight - 14, 20, 10, 2, 2);
                p.drawRoundedRect(right - 56, carY + carHeight - 14, 20, 10, 2, 2);
                p.setBrush(QColor(10, 12, 14));
                p.drawRoundedRect(left + 39, carY + carHeight - 12, 14, 6, 1, 1);
                p.drawRoundedRect(right - 53, carY + carHeight - 12, 14, 6, 1, 1);
            } else {
                // APEX GT-R: Quad Titanium Exhausts
                drawExhaust(left + 38, carY + carHeight - 14, 10, 8);
                drawExhaust(left + 50, carY + carHeight - 14, 10, 8);
                drawExhaust(right - 60, carY + carHeight - 14, 10, 8);
                drawExhaust(right - 48, carY + carHeight - 14, 10, 8);
            }
        }

        // 6. License Plate with Border, Tag & Dual LED Lamps
        p.setBrush(QColor(14, 16, 20));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(cx - 30, carY + carHeight - 32, 60, 20, 3, 3);
        p.setBrush(QColor(248, 248, 245));
        p.setPen(QPen(QColor(30, 32, 38), 1));
        p.drawRoundedRect(cx - 26, carY + carHeight - 30, 52, 16, 2, 2);
        // EU blue band or state bar
        p.setBrush(QColor(20, 70, 190));
        p.drawRect(cx - 25, carY + carHeight - 29, 6, 14);
        // Plate text
        p.setFont(QFont("Arial", 6, QFont::Bold));
        p.setPen(QColor(20, 22, 28));
        const char* pNames[5] = {"V12", "GT-R", "SPEC-R", "TITAN", "SEMI"};
        p.drawText(QRect(cx - 18, carY + carHeight - 30, 42, 16), Qt::AlignCenter, pNames[type]);
        // Plate LED lamps
        p.setBrush(QColor(255, 255, 240, 160));
        p.setPen(Qt::NoPen);
        p.drawEllipse(cx - 16, carY + carHeight - 32, 6, 3);
        p.drawEllipse(cx + 10, carY + carHeight - 32, 6, 3);

        // 7. Commercial Semi Trailer Rear Doors & Markings
        if (type == VEHICLE_TRUCK_SEMI) {
            // Aluminum corrugated panels
            p.setPen(QColor(190, 195, 205));
            for (int y = carY + 16; y < carY + carHeight - 24; y += 10) {
                p.drawLine(left + 12, y, right - 12, y);
            }
            // Vertical lock rods
            p.setPen(QPen(QColor(120, 125, 135), 4));
            p.drawLine(cx - 40, carY + 8, cx - 40, carY + carHeight - 16);
            p.drawLine(cx + 40, carY + 8, cx + 40, carY + carHeight - 16);
            // Cam handles
            p.setBrush(QColor(80, 85, 95));
            p.setPen(Qt::NoPen);
            p.drawRect(cx - 43, carY + carHeight * 0.55, 10, 18);
            p.drawRect(cx + 33, carY + carHeight * 0.55, 10, 18);
            // DOT-C2 red/white reflective tape along lower bumper
            for (int tx = left + 14; tx < right - 24; tx += 20) {
                p.fillRect(tx, carY + carHeight - 22, 10, 6, QColor(220, 30, 30));
                p.fillRect(tx + 10, carY + carHeight - 22, 10, 6, QColor(245, 245, 245));
            }
            // Rubber mud flaps with reflectors
            p.fillRect(left + 6, carY + carHeight - 14, 45, 20, QColor(20, 22, 26));
            p.fillRect(right - 51, carY + carHeight - 14, 45, 20, QColor(20, 22, 26));
            p.fillRect(left + 22, carY + carHeight - 6, 12, 6, QColor(220, 30, 30));
            p.fillRect(right - 34, carY + carHeight - 6, 12, 6, QColor(220, 30, 30));
        }

        // 8. Multi-Stage LED Taillights (Customized per Car Model)
        int tailW = 46;
        int tailH = 20;
        int tailY = carY + carHeight * 0.44;

        if (type == VEHICLE_COMPACT_BLUE) {
            // DRIFT SPEC-R: Skyline GT-R Dual Twin-Circle Round LED Taillights
            auto drawRoundLEDs = [&](int centerX) {
                for (int c = -1; c <= 1; c += 2) {
                    QPoint rCenter(centerX + c * 14, tailY + tailH / 2);
                    p.setBrush(brakeLights ? QColor(255, 30, 30) : QColor(195, 18, 24));
                    p.setPen(QPen(QColor(255, 180, 180), 1.2));
                    p.drawEllipse(rCenter, 9, 9);
                    p.setBrush(brakeLights ? QColor(255, 230, 200) : QColor(20, 10, 12));
                    p.setPen(Qt::NoPen);
                    p.drawEllipse(rCenter, brakeLights ? 6 : 4, brakeLights ? 6 : 4);
                }
            };
            drawRoundLEDs(left + 30);
            drawRoundLEDs(right - 30);

        } else if (type == VEHICLE_SPORTS_RED) {
            // VORTEX V12: Razor-Thin Angular Chevron LED Blades
            p.setPen(QPen(brakeLights ? QColor(255, 45, 45) : QColor(215, 25, 35), brakeLights ? 3.5 : 2.2));
            QPolygon leftChev;
            leftChev << QPoint(left + 46, tailY) << QPoint(left + 16, tailY + tailH / 2) << QPoint(left + 46, tailY + tailH);
            p.drawPolyline(leftChev);
            QPolygon rightChev;
            rightChev << QPoint(right - 46, tailY) << QPoint(right - 16, tailY + tailH / 2) << QPoint(right - 46, tailY + tailH);
            p.drawPolyline(rightChev);

        } else if (type == VEHICLE_SUV_BLACK) {
            // TITAN ENFORCER: Solid Blocky Armored Rectangular LED Tail Light Clusters
            auto drawArmoredLED = [&](int lx) {
                QRect br(lx, tailY, 44, 20);
                p.setBrush(brakeLights ? QColor(255, 25, 25) : QColor(160, 14, 20));
                p.setPen(QPen(QColor(85, 95, 105), 1.8));
                p.drawRoundedRect(br, 3, 3);
                p.setPen(QPen(QColor(30, 34, 40), 2.0));
                p.drawLine(lx + 15, tailY, lx + 15, tailY + 20);
                p.drawLine(lx + 29, tailY, lx + 29, tailY + 20);
            };
            drawArmoredLED(left + 14);
            drawArmoredLED(right - 58);

        } else {
            // APEX GT-R: Continuous LED light bar + Dual Halo Clusters
            auto drawLEDCluster = [&](int lx, int ly, bool isLeft) {
                p.setBrush(QColor(25, 15, 18));
                p.setPen(QPen(QColor(60, 25, 30), 1));
                p.drawRoundedRect(lx, ly, tailW, tailH, 4, 4);

                QColor tubeCol = brakeLights ? QColor(255, 40, 40) : QColor(190, 25, 25);
                p.setBrush(tubeCol);
                p.setPen(Qt::NoPen);
                p.drawRoundedRect(lx + 4, ly + 4, tailW - 8, tailH - 8, 2, 2);

                if (brakeLights) {
                    p.setBrush(QColor(255, 230, 230));
                    p.drawRoundedRect(lx + 10, ly + 6, tailW - 20, tailH - 12, 2, 2);
                }

                if ((isLeft && turnLeft) || (!isLeft && turnRight)) {
                    int amberX = isLeft ? lx + 3 : lx + tailW - 17;
                    p.setBrush(QColor(255, 175, 10));
                    p.drawRoundedRect(amberX, ly + 3, 14, tailH - 6, 2, 2);
                }
            };

            drawLEDCluster(left + 14, tailY, true);
            drawLEDCluster(right - 14 - tailW, tailY, false);

            // Full-width connecting light bar
            QColor barCol = brakeLights ? QColor(255, 40, 40) : QColor(190, 25, 25);
            p.setBrush(barCol);
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(left + 14 + tailW, tailY + tailH / 2 - 2, carWidth - 28 - tailW * 2, 4, 1, 1);
        }

    } else {
        // 9. FRONT VIEW (Seen in Rearview Mirror or Head-On)
        // Slanted Front Windshield
        QPainterPath frontGlass;
        frontGlass.moveTo(left + 42, carY + 14);
        frontGlass.lineTo(right - 42, carY + 14);
        frontGlass.lineTo(right - 26, carY + carHeight * 0.42);
        frontGlass.lineTo(left + 26, carY + carHeight * 0.42);
        frontGlass.closeSubpath();
        p.setBrush(QColor(22, 32, 46));
        p.setPen(QPen(QColor(45, 52, 65), 1));
        p.drawPath(frontGlass);

        // Radiator Grille
        p.setBrush(QColor(16, 18, 22));
        p.setPen(QPen(QColor(65, 70, 80), 2));
        QRect grilleRect(cx - 40, carY + carHeight * 0.50, 80, 26);
        p.drawRoundedRect(grilleRect, 5, 5);

        // Projector Headlights with LED Halo DRL Rings
        int hlW = 44;
        int hlH = 18;
        int hlY = carY + carHeight * 0.46;

        auto drawHeadlight = [&](int hx, int hy) {
            p.setBrush(QColor(240, 245, 255));
            p.setPen(QPen(QColor(180, 200, 220), 2));
            p.drawRoundedRect(hx, hy, hlW, hlH, 4, 4);

            // Projector lens
            p.setBrush(QColor(255, 255, 245));
            p.drawEllipse(hx + 10, hy + 2, 14, 14);

            // Headlight illumination beam halo
            QRadialGradient hlHalo(hx + hlW / 2, hy + hlH / 2, hlW * 0.85);
            hlHalo.setColorAt(0.0, QColor(255, 255, 220, 140));
            hlHalo.setColorAt(0.6, QColor(255, 255, 200, 50));
            hlHalo.setColorAt(1.0, QColor(255, 255, 200, 0));
            p.setBrush(hlHalo);
            p.setPen(Qt::NoPen);
            p.drawEllipse(hx - 12, hy - 10, hlW + 24, hlH + 20);
        };

        drawHeadlight(left + 16, hlY);
        drawHeadlight(right - 16 - hlW, hlY);

        // Front Lower Splitter
        p.setBrush(QColor(20, 22, 26));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(left + 20, carY + carHeight - 12, carWidth - 40, 8, 2, 2);
    }

    p.end();
    return car;
}

QImage RasterAssets::createSideVehicleSprite(VehicleType type, bool facingLeft) {
    const int W = 380;
    const int H = 160;
    QImage sideCar(W, H, QImage::Format_ARGB32_Premultiplied);
    sideCar.fill(Qt::transparent);

    QPainter p(&sideCar);
    p.setRenderHint(QPainter::Antialiasing, true);

    QColor bodyColor;
    switch (type) {
        case VEHICLE_SPORTS_RED:
            bodyColor = QColor(220, 28, 34);
            break; // VORTEX V12 (Rosso Corsa)
        case VEHICLE_SEDAN_SILVER:
            bodyColor = QColor(118, 128, 142);
            break; // APEX GT-R (Gunmetal Titanium)
        case VEHICLE_SUV_BLACK:
            bodyColor = QColor(28, 48, 38);
            break; // TITAN ENFORCER (Tactical Emerald)
        case VEHICLE_COMPACT_BLUE:
            bodyColor = QColor(235, 172, 38);
            break; // DRIFT SPEC-R (Solar Gold)
        case VEHICLE_TRUCK_SEMI:
            bodyColor = QColor(226, 229, 235);
            break;
    }

    // 1. Soft Asphalt Drop Shadow
    QRadialGradient shadowGrad(W / 2, H - 18, W * 0.48);
    shadowGrad.setColorAt(0.0, QColor(8, 10, 14, 210));
    shadowGrad.setColorAt(0.7, QColor(8, 10, 14, 100));
    shadowGrad.setColorAt(1.0, QColor(8, 10, 14, 0));
    p.setBrush(shadowGrad);
    p.setPen(Qt::NoPen);
    p.drawEllipse(20, H - 28, W - 40, 26);

    // 2. High-Performance Alloy Wheels with Ventilated Rotors & Calipers
    int wheelY = H - 38;
    int wheelR = 29;

    auto drawRealisticWheel = [&](int wx, int wy) {
        // Outer Rubber Tire with Tread Profile
        p.setBrush(QColor(18, 20, 24));
        p.setPen(QPen(QColor(8, 9, 12), 2));
        p.drawEllipse(QPoint(wx, wy), wheelR, wheelR);

        // Tire sidewall rim
        p.setPen(QPen(QColor(36, 40, 48), 1));
        p.drawEllipse(QPoint(wx, wy), wheelR - 3, wheelR - 3);

        // Cross-Drilled Ventilated Silver Brake Rotor Disc
        p.setBrush(QColor(175, 180, 190));
        p.setPen(QPen(QColor(120, 125, 135), 1));
        p.drawEllipse(QPoint(wx, wy), 18, 18);

        // Rotor drill holes
        p.setPen(QColor(70, 75, 85));
        for (int a = 0; a < 360; a += 45) {
            qreal rad = qDegreesToRadians((qreal)a);
            p.drawPoint(QPointF(wx + 11 * qCos(rad), wy + 11 * qSin(rad)));
        }

        // Painted Racing Brake Caliper (Brembo Red)
        p.setBrush(QColor(220, 35, 35));
        p.setPen(QPen(QColor(120, 20, 20), 1));
        p.drawRoundedRect(wx + (facingLeft ? 4 : -12), wy - 14, 8, 14, 2, 2);

        // Machined 5-Twin-Spoke Alloy Rim
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(210, 215, 225), 3));
        p.drawEllipse(QPoint(wx, wy), 19, 19);

        p.setPen(QPen(QColor(225, 230, 240), 2));
        for (int a = 0; a < 360; a += 72) {
            qreal r1 = qDegreesToRadians((qreal)(a - 6));
            qreal r2 = qDegreesToRadians((qreal)(a + 6));
            p.drawLine(QPointF(wx + 6 * qCos(r1), wy + 6 * qSin(r1)), QPointF(wx + 18 * qCos(r1), wy + 18 * qSin(r1)));
            p.drawLine(QPointF(wx + 6 * qCos(r2), wy + 6 * qSin(r2)), QPointF(wx + 18 * qCos(r2), wy + 18 * qSin(r2)));
        }

        // Center Wheel Hub Cap
        p.setBrush(QColor(30, 34, 40));
        p.setPen(QPen(QColor(180, 185, 195), 1));
        p.drawEllipse(QPoint(wx, wy), 6, 6);
    };

    if (type == VEHICLE_TRUCK_SEMI) {
        // Semi-Truck Side Profile
        int cabW = 125;
        int cabX = facingLeft ? 25 : W - 25 - cabW;
        int trailerX = facingLeft ? cabX + cabW + 5 : 20;
        int trailerW = W - cabW - 55;

        // Cab
        QLinearGradient cabGrad(cabX, 25, cabX, H - 40);
        cabGrad.setColorAt(0.0, bodyColor.lighter(130));
        cabGrad.setColorAt(0.5, bodyColor);
        cabGrad.setColorAt(1.0, bodyColor.darker(140));
        p.setBrush(cabGrad);
        p.setPen(QPen(bodyColor.darker(180), 2));
        p.drawRoundedRect(cabX, 25, cabW, H - 65, 8, 8);

        // Cab Windshield & Side Glass
        p.setBrush(QColor(22, 32, 45));
        p.drawRoundedRect(facingLeft ? cabX + 10 : cabX + cabW - 55, 34, 45, 35, 4, 4);

        // Chrome Vertical Exhaust Stack
        int stackX = facingLeft ? cabX + cabW - 14 : cabX + 6;
        p.setBrush(QColor(210, 215, 225));
        p.setPen(QPen(QColor(120, 125, 135), 1));
        p.drawRoundedRect(stackX, 10, 8, 70, 2, 2);

        // Polished Fuel Tank
        p.setBrush(QColor(180, 185, 195));
        p.drawRoundedRect(cabX + (facingLeft ? 45 : 15), H - 55, 65, 22, 6, 6);

        // Trailer (Ribbed Aluminum Box)
        QLinearGradient trGrad(trailerX, 15, trailerX, H - 40);
        trGrad.setColorAt(0.0, QColor(235, 238, 244));
        trGrad.setColorAt(0.5, QColor(215, 220, 228));
        trGrad.setColorAt(1.0, QColor(190, 195, 204));
        p.setBrush(trGrad);
        p.setPen(QPen(QColor(140, 145, 155), 2));
        p.drawRect(trailerX, 15, trailerW, H - 50);

        // Trailer ribs
        p.setPen(QColor(170, 175, 185));
        for (int rx = trailerX + 15; rx < trailerX + trailerW - 10; rx += 18) {
            p.drawLine(rx, 16, rx, H - 36);
        }

        // Wheels
        drawRealisticWheel(facingLeft ? cabX + 40 : cabX + cabW - 40, wheelY);
        drawRealisticWheel(facingLeft ? trailerX + trailerW - 75 : trailerX + 35, wheelY);
        drawRealisticWheel(facingLeft ? trailerX + trailerW - 25 : trailerX + 85, wheelY);

    } else {
        // 3. Realistic Sports Car / Sedan / SUV Body Contours
        int noseX = facingLeft ? 20 : W - 20;
        int tailX = facingLeft ? W - 20 : 20;
        int hoodX = facingLeft ? 100 : W - 100;
        int roofStartX = facingLeft ? 150 : W - 150;
        int roofEndX = facingLeft ? 275 : W - 275;
        int trunkX = facingLeft ? 325 : W - 325;

        int roofY = (type == VEHICLE_SUV_BLACK) ? H - 128 : ((type == VEHICLE_SPORTS_RED) ? H - 108 : H - 116);
        int hoodY = H - 74;
        int beltY = H - 68;

        QPainterPath body;
        body.moveTo(noseX, H - 42);
        body.lineTo(noseX, beltY);
        body.cubicTo(noseX + (facingLeft ? 25 : -25), hoodY + 4, hoodX - (facingLeft ? 15 : -15), hoodY, hoodX, hoodY);
        body.lineTo(roofStartX, roofY);
        body.lineTo(roofEndX, roofY);
        body.cubicTo(roofEndX + (facingLeft ? 25 : -25), roofY + 6, trunkX - (facingLeft ? 15 : -15), beltY, trunkX, beltY);
        body.lineTo(tailX, beltY + 4);
        body.lineTo(tailX, H - 42);
        body.closeSubpath();

        // 3D Gouraud + Per-Pixel Phong Clear-Coat Shading on Side Profile Bodywork
        {
            QImage sideLayer(W, H, QImage::Format_ARGB32_Premultiplied);
            sideLayer.fill(Qt::transparent);
            {
                QPainter sp(&sideLayer);
                sp.setRenderHint(QPainter::Antialiasing, true);
                QLinearGradient bGrad(0, roofY, 0, H);
                bGrad.setColorAt(0.0, bodyColor.lighter(135));
                bGrad.setColorAt(0.35, bodyColor.lighter(110));
                bGrad.setColorAt(0.48, bodyColor.lighter(142));
                bGrad.setColorAt(0.52, bodyColor);
                bGrad.setColorAt(0.85, bodyColor.darker(132));
                bGrad.setColorAt(1.0, bodyColor.darker(165));
                sp.setBrush(bGrad);
                sp.setPen(Qt::NoPen);
                sp.drawPath(body);
            }

            // Per-Pixel Phong Specular + Gouraud Normal Evaluation across Side Doors & Fender Arches
            const qreal lx = facingLeft ? -0.28 : 0.28, ly = -0.75, lz = 0.60;
            const qreal hx = facingLeft ? -0.15 : 0.15, hy = -0.46, hz = 0.87;
            for (int py = qMax(0, roofY); py < H - 36; ++py) {
                QRgb* scan = reinterpret_cast<QRgb*>(sideLayer.scanLine(py));
                qreal v = (py - roofY) / (qreal)qMax(1, (H - 42) - roofY);
                for (int px = 16; px < W - 16; ++px) {
                    int alpha = qAlpha(scan[px]);
                    if (alpha < 8) {
                        continue;
                    }
                    qreal u = (px - W * 0.5) / (W * 0.45);
                    // Include 3D wheel-arch flare curvature at front & rear axles (u ~ +/- 0.55)
                    qreal archFlare = 0.32 * (qExp(-qPow((u + 0.52) / 0.18, 2.0)) - qExp(-qPow((u - 0.52) / 0.18, 2.0)));
                    qreal nx = u * 0.48 + archFlare;
                    qreal ny = (v - 0.44) * 1.58 - 0.34 * qSin(v * 6.28318);
                    nx = qBound(-0.92, nx, 0.92);
                    ny = qBound(-0.92, ny, 0.92);
                    qreal nz = qSqrt(qMax(0.06, 1.0 - nx * nx - ny * ny));

                    qreal nDotL = qMax(0.0, nx * lx + ny * ly + nz * lz);
                    qreal gouraud = 0.46 + 0.74 * nDotL;
                    qreal nDotH = qMax(0.0, nx * hx + ny * hy + nz * hz);
                    qreal s2 = nDotH * nDotH;
                    qreal s4 = s2 * s2;
                    qreal s16 = s4 * s4;
                    qreal phongSpec = s16 * s16; // (N.H)^32
                    qreal fresnel = qPow(qBound(0.0, 1.0 - nz, 1.0), 3.0);

                    int spec = qRound(phongSpec * 215.0 + s4 * 48.0 + fresnel * 42.0);
                    int r = qBound(0, qRound(qRed(scan[px]) * gouraud) + spec, 255);
                    int g = qBound(0, qRound(qGreen(scan[px]) * gouraud) + spec, 255);
                    int b = qBound(0, qRound(qBlue(scan[px]) * gouraud) + spec + 6, 255);
                    scan[px] = qRgba((r * alpha) / 255, (g * alpha) / 255, (b * alpha) / 255, alpha);
                }
            }
            p.drawImage(0, 0, sideLayer);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(bodyColor.darker(190), 2));
            p.drawPath(body);
        }

        // Sports Car Rear Wing in profile
        if (type == VEHICLE_SPORTS_RED) {
            p.setBrush(QColor(18, 20, 24));
            p.setPen(Qt::NoPen);
            int wingX = facingLeft ? W - 45 : 30;
            p.drawRect(wingX, H - 85, 4, 16);
            p.drawRoundedRect(wingX - 8, H - 90, 24, 6, 2, 2);
        }

        // Side Windows with Subtle Driver Silhouette
        QPolygon sideWindows;
        sideWindows << QPoint(roofStartX + (facingLeft ? 10 : -10), roofY + 6)
                    << QPoint(roofEndX + (facingLeft ? -10 : 10), roofY + 6)
                    << QPoint(trunkX + (facingLeft ? -18 : 18), beltY - 6)
                    << QPoint(hoodX + (facingLeft ? 22 : -22), beltY - 6);
        p.setBrush(QColor(18, 26, 36));
        p.setPen(QPen(QColor(42, 48, 60), 1));
        p.drawPolygon(sideWindows);

        // Driver headrest silhouette inside
        p.setBrush(QColor(10, 12, 16, 220));
        p.setPen(Qt::NoPen);
        int headX = facingLeft ? roofStartX + 35 : roofStartX - 50;
        p.drawRoundedRect(headX, roofY + 12, 18, 22, 5, 5);

        // B-Pillar divider
        int bPillarX = (roofStartX + roofEndX) / 2;
        p.setPen(QPen(QColor(22, 24, 28), 5));
        p.drawLine(bPillarX, roofY + 6, bPillarX, beltY - 6);

        // Aerodynamic Side Skirts
        p.setBrush(QColor(22, 24, 28));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(facingLeft ? 90 : 110, H - 44, 180, 6, 2, 2);

        // Recessed Door Handles
        p.setBrush(QColor(14, 16, 20));
        p.drawRoundedRect(facingLeft ? 160 : W - 185, beltY + 4, 24, 6, 2, 2);
        p.drawRoundedRect(facingLeft ? 230 : W - 255, beltY + 4, 24, 6, 2, 2);

        // Aerodynamic Side Mirror with Integrated Amber LED Indicator
        int mirX = facingLeft ? hoodX + 22 : hoodX - 34;
        p.setBrush(bodyColor.darker(120));
        p.setPen(QPen(bodyColor.darker(180), 1));
        p.drawRoundedRect(mirX, beltY - 14, 16, 10, 3, 3);
        p.setBrush(QColor(255, 175, 10)); // Amber LED repeater
        p.setPen(Qt::NoPen);
        p.drawRect(mirX + 2, beltY - 10, 12, 3);

        // Wrap-Around Front Headlight & Rear Taillight Lenses
        p.setBrush(QColor(255, 255, 230));
        p.drawRoundedRect(facingLeft ? noseX : noseX - 12, beltY - 4, 12, 8, 2, 2);
        p.setBrush(QColor(225, 30, 30));
        p.drawRoundedRect(facingLeft ? tailX - 12 : tailX, beltY - 4, 12, 8, 2, 2);

        // Wheels
        int frontWheelX = facingLeft ? 78 : W - 78;
        int rearWheelX = facingLeft ? W - 88 : 88;
        drawRealisticWheel(frontWheelX, wheelY);
        drawRealisticWheel(rearWheelX, wheelY);
    }

    p.end();
    return sideCar;
}

void RasterAssets::generateVehicles() {
    VehicleType types[] = {
        VEHICLE_SPORTS_RED,
        VEHICLE_SEDAN_SILVER,
        VEHICLE_SUV_BLACK,
        VEHICLE_COMPACT_BLUE,
        VEHICLE_TRUCK_SEMI};

    for (VehicleType t : types) {
        // Rear views with all lighting combinations
        int k1 = (int)t * 1000 + 100 + 0; // Normal running lights
        m_vehicleSprites[k1] = createVehicleSprite(t, true, false, false, false);
        int k2 = (int)t * 1000 + 100 + 10; // Braking
        m_vehicleSprites[k2] = createVehicleSprite(t, true, true, false, false);
        int k3 = (int)t * 1000 + 100 + 0 + 1; // Turn left
        m_vehicleSprites[k3] = createVehicleSprite(t, true, false, true, false);
        int k4 = (int)t * 1000 + 100 + 0 + 2; // Turn right
        m_vehicleSprites[k4] = createVehicleSprite(t, true, false, false, true);

        // Brake + Turn combinations
        int k5 = (int)t * 1000 + 100 + 10 + 1; // Braking + Turn left
        m_vehicleSprites[k5] = createVehicleSprite(t, true, true, true, false);
        int k6 = (int)t * 1000 + 100 + 10 + 2; // Braking + Turn right
        m_vehicleSprites[k6] = createVehicleSprite(t, true, true, false, true);

        // Front view (seen in rearview mirror or oncoming)
        int kFront = (int)t * 1000 + 0;
        m_vehicleSprites[kFront] = createVehicleSprite(t, false, false, false, false);
    }
}

void RasterAssets::generateSideVehicles() {
    VehicleType types[] = {
        VEHICLE_SPORTS_RED,
        VEHICLE_SEDAN_SILVER,
        VEHICLE_SUV_BLACK,
        VEHICLE_COMPACT_BLUE,
        VEHICLE_TRUCK_SEMI};

    for (VehicleType t : types) {
        m_vehicleSideSprites[(int)t * 10 + 1] = createSideVehicleSprite(t, true);  // Facing left
        m_vehicleSideSprites[(int)t * 10 + 0] = createSideVehicleSprite(t, false); // Facing right
    }
}
