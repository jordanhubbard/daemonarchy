#include "effects.h"

#include <QFont>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QVariantMap>

#include <algorithm>
#include <cmath>

namespace omabooth {
namespace {

inline int clampByte(int v) {
    return v < 0 ? 0 : (v > 255 ? 255 : v);
}

inline int lumaOf(QRgb px) {
    return (qRed(px) * 77 + qGreen(px) * 150 + qBlue(px) * 29) >> 8;
}

QRgb sampleBilinear(const QImage &img, float fx, float fy) {
    const int w = img.width();
    const int h = img.height();
    if (w <= 0 || h <= 0)
        return qRgb(0, 0, 0);

    fx = std::clamp(fx, 0.0f, static_cast<float>(w - 1));
    fy = std::clamp(fy, 0.0f, static_cast<float>(h - 1));

    const int x0 = static_cast<int>(fx);
    const int y0 = static_cast<int>(fy);
    const int x1 = std::min(x0 + 1, w - 1);
    const int y1 = std::min(y0 + 1, h - 1);

    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);

    const QRgb *row0 = reinterpret_cast<const QRgb *>(img.constScanLine(y0));
    const QRgb *row1 = reinterpret_cast<const QRgb *>(img.constScanLine(y1));

    const QRgb c00 = row0[x0];
    const QRgb c10 = row0[x1];
    const QRgb c01 = row1[x0];
    const QRgb c11 = row1[x1];

    const float w00 = (1.0f - tx) * (1.0f - ty);
    const float w10 = tx * (1.0f - ty);
    const float w01 = (1.0f - tx) * ty;
    const float w11 = tx * ty;

    const int r = clampByte(static_cast<int>(
        qRed(c00) * w00 + qRed(c10) * w10 + qRed(c01) * w01 + qRed(c11) * w11));
    const int g = clampByte(static_cast<int>(
        qGreen(c00) * w00 + qGreen(c10) * w10 + qGreen(c01) * w01 + qGreen(c11) * w11));
    const int b = clampByte(static_cast<int>(
        qBlue(c00) * w00 + qBlue(c10) * w10 + qBlue(c01) * w01 + qBlue(c11) * w11));
    return qRgba(r, g, b, 255);
}

// Daemonarchy thermal palette: obsidian -> plum -> crimson -> ember -> solar gold -> white hot.
QRgb daemonGlowRamp(int y) {
    struct Stop {
        int pos;
        int r, g, b;
    };
    static constexpr Stop kStops[] = {
        {0,   10,  2,  10},
        {48,  58,  4,  28},
        {104, 156, 12, 36},
        {156, 224, 28, 44},
        {204, 255, 108, 52},
        {238, 255, 198, 108},
        {255, 255, 248, 230},
    };
    y = clampByte(y);
    for (size_t i = 1; i < sizeof(kStops) / sizeof(kStops[0]); ++i) {
        if (y <= kStops[i].pos) {
            const Stop &a = kStops[i - 1];
            const Stop &b = kStops[i];
            const int span = std::max(1, b.pos - a.pos);
            const int t = y - a.pos;
            return qRgba(
                a.r + (b.r - a.r) * t / span,
                a.g + (b.g - a.g) * t / span,
                a.b + (b.b - a.b) * t / span,
                255);
        }
    }
    return qRgba(255, 248, 230, 255);
}

QImage applyDaemonGlow(const QImage &src) {
    QRgb lut[256];
    for (int i = 0; i < 256; ++i)
        lut[i] = daemonGlowRamp(i);

    QImage out(src.size(), QImage::Format_ARGB32);
    const int w = src.width();
    const int h = src.height();
    for (int y = 0; y < h; ++y) {
        const QRgb *inRow = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        QRgb *outRow = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < w; ++x)
            outRow[x] = lut[lumaOf(inRow[x])];
    }
    return out;
}

QImage applyXRay(const QImage &src) {
    QImage out(src.size(), QImage::Format_ARGB32);
    const int w = src.width();
    const int h = src.height();
    for (int y = 0; y < h; ++y) {
        const QRgb *inRow = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        QRgb *outRow = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const int inv = 255 - lumaOf(inRow[x]);
            // Boost midtone contrast and give classic X-Ray cold cyan-blue tint.
            const float norm = inv / 255.0f;
            const float curved = std::pow(norm, 0.85f);
            const int r = clampByte(static_cast<int>(curved * 188.0f));
            const int g = clampByte(static_cast<int>(curved * 238.0f + 8.0f));
            const int b = clampByte(static_cast<int>(curved * 255.0f + 18.0f));
            outRow[x] = qRgba(r, g, b, 255);
        }
    }
    return out;
}

QImage applyPopArt(const QImage &src) {
    QImage out(src.size(), QImage::Format_ARGB32);
    const int w = src.width();
    const int h = src.height();
    const int hw = std::max(1, w / 2);
    const int hh = std::max(1, h / 2);

    struct QuadPalette {
        QRgb dark;
        QRgb mid;
        QRgb bright;
    };
    // Four Warhol silkscreen palettes: Daemon Crimson, Cyber Cyan, Solar Gold, Electric Violet.
    static const QuadPalette kPalettes[4] = {
        {qRgba(26, 4, 16, 255),  qRgba(212, 16, 28, 255),  qRgba(255, 206, 138, 255)},
        {qRgba(8, 22, 42, 255),  qRgba(0, 178, 214, 255),  qRgba(230, 255, 196, 255)},
        {qRgba(36, 10, 28, 255), qRgba(245, 158, 11, 255), qRgba(255, 246, 204, 255)},
        {qRgba(18, 8, 44, 255),  qRgba(158, 56, 236, 255), qRgba(255, 122, 178, 255)},
    };

    for (int y = 0; y < h; ++y) {
        const int qy = (y >= hh) ? 1 : 0;
        const int sy = std::min(((y - qy * hh) * h) / hh, h - 1);
        const QRgb *inRow = reinterpret_cast<const QRgb *>(src.constScanLine(sy));
        QRgb *outRow = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const int qx = (x >= hw) ? 1 : 0;
            const int sx = std::min(((x - qx * hw) * w) / hw, w - 1);
            const QuadPalette &pal = kPalettes[qy * 2 + qx];
            const int lum = lumaOf(inRow[sx]);
            QRgb color;
            if (lum < 86) {
                const int t = lum * 255 / 86;
                color = qRgba(
                    qRed(pal.dark) * t / 255,
                    qGreen(pal.dark) * t / 255,
                    qBlue(pal.dark) * t / 255,
                    255);
            } else if (lum < 176) {
                const int t = (lum - 86) * 255 / 90;
                color = qRgba(
                    qRed(pal.dark) + (qRed(pal.mid) - qRed(pal.dark)) * t / 255,
                    qGreen(pal.dark) + (qGreen(pal.mid) - qGreen(pal.dark)) * t / 255,
                    qBlue(pal.dark) + (qBlue(pal.mid) - qBlue(pal.dark)) * t / 255,
                    255);
            } else {
                const int t = (lum - 176) * 255 / 79;
                color = qRgba(
                    qRed(pal.mid) + (qRed(pal.bright) - qRed(pal.mid)) * t / 255,
                    qGreen(pal.mid) + (qGreen(pal.bright) - qGreen(pal.mid)) * t / 255,
                    qBlue(pal.mid) + (qBlue(pal.bright) - qBlue(pal.mid)) * t / 255,
                    255);
            }
            outRow[x] = color;
        }
    }
    return out;
}

QImage applyRadialWarp(const QImage &src, int mode) {
    QImage out(src.size(), QImage::Format_ARGB32);
    const int w = src.width();
    const int h = src.height();
    const float cx = (w - 1) * 0.5f;
    const float cy = (h - 1) * 0.5f;
    const float radius = std::min(w, h) * 0.46f;
    const float invR = radius > 1.0f ? (1.0f / radius) : 1.0f;

    for (int y = 0; y < h; ++y) {
        QRgb *outRow = reinterpret_cast<QRgb *>(out.scanLine(y));
        const float dy = y - cy;
        for (int x = 0; x < w; ++x) {
            const float dx = x - cx;
            const float dist = std::sqrt(dx * dx + dy * dy);
            float sx = static_cast<float>(x);
            float sy = static_cast<float>(y);

            if (mode == EffectBulge && dist < radius && dist > 0.001f) {
                const float rn = dist * invR;
                const float warped = std::pow(rn, 1.75f) * radius;
                const float scale = warped / dist;
                sx = cx + dx * scale;
                sy = cy + dy * scale;
            } else if (mode == EffectDent && dist < radius && dist > 0.001f) {
                const float rn = dist * invR;
                const float warped = std::pow(rn, 0.58f) * radius;
                const float scale = warped / dist;
                sx = cx + dx * scale;
                sy = cy + dy * scale;
            } else if (mode == EffectTwirl && dist < radius) {
                const float rn = 1.0f - (dist * invR);
                const float angle = 2.6f * rn * rn;
                const float cs = std::cos(angle);
                const float sn = std::sin(angle);
                sx = cx + dx * cs - dy * sn;
                sy = cy + dx * sn + dy * cs;
            } else if (mode == EffectTunnel) {
                const float tunnelR = std::min(w, h) * 0.27f;
                if (dist > tunnelR && dist > 0.001f) {
                    const float scale = tunnelR / dist;
                    sx = cx + dx * scale;
                    sy = cy + dy * scale;
                }
            }

            outRow[x] = sampleBilinear(src, sx, sy);
        }
    }
    return out;
}

// Beastie Noir: high-contrast graphic-novel charcoal ink with selective Daemonarchy crimson!
QImage applyBeastieNoir(const QImage &src) {
    QImage out(src.size(), QImage::Format_ARGB32);
    const int w = src.width();
    const int h = src.height();
    for (int y = 0; y < h; ++y) {
        const QRgb *rPrev = reinterpret_cast<const QRgb *>(src.constScanLine(std::max(0, y - 1)));
        const QRgb *rCurr = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        const QRgb *rNext = reinterpret_cast<const QRgb *>(src.constScanLine(std::min(h - 1, y + 1)));
        QRgb *outRow = reinterpret_cast<QRgb *>(out.scanLine(y));

        for (int x = 0; x < w; ++x) {
            const int xm = std::max(0, x - 1);
            const int xp = std::min(w - 1, x + 1);

            const int gx = -lumaOf(rPrev[xm]) + lumaOf(rPrev[xp])
                         - 2 * lumaOf(rCurr[xm]) + 2 * lumaOf(rCurr[xp])
                         - lumaOf(rNext[xm]) + lumaOf(rNext[xp]);
            const int gy = -lumaOf(rPrev[xm]) - 2 * lumaOf(rPrev[x]) - lumaOf(rPrev[xp])
                         + lumaOf(rNext[xm]) + 2 * lumaOf(rNext[x]) + lumaOf(rNext[xp]);
            const int edge = std::abs(gx) + std::abs(gy);

            const QRgb px = rCurr[x];
            const int pr = qRed(px);
            const int pg = qGreen(px);
            const int pb = qBlue(px);
            const int lum = lumaOf(px);

            // Detect strong red/crimson dominance for Sin-City selective red accent.
            const int redness = pr - std::max(pg, pb);
            if (edge > 210) {
                outRow[x] = qRgba(14, 8, 14, 255);
            } else if (redness > 42 && pr > 95) {
                const int boostR = clampByte(pr + 28);
                const int mutedG = pg / 3;
                const int mutedB = pb / 3;
                outRow[x] = qRgba(boostR, mutedG, mutedB, 255);
            } else {
                // Quantized 4-tone noir charcoal + warm silver highlights.
                int tone = lum < 64 ? 22 : (lum < 128 ? 92 : (lum < 192 ? 168 : 236));
                outRow[x] = qRgba(
                    clampByte(tone + 6),
                    clampByte(tone),
                    clampByte(tone + 4),
                    255);
            }
        }
    }
    return out;
}

void drawDaemonarchyMark(QPainter &p, const QRectF &box, const QColor &crimson, const QColor &ember) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    // Normalize original 120..880 x 84..935 mark coordinates into box.
    const qreal sx = box.width() / 760.0;
    const qreal sy = box.height() / 851.0;
    const qreal s = std::min(sx, sy);
    const qreal ox = box.center().x() - 500.0 * s;
    const qreal oy = box.center().y() - 509.5 * s;
    p.translate(ox, oy);
    p.scale(s, s);

    QLinearGradient hornGrad(296, 84, 704, 348);
    hornGrad.setColorAt(0.0, ember);
    hornGrad.setColorAt(0.55, crimson);
    hornGrad.setColorAt(1.0, crimson.darker(190));

    QPainterPath leftHorn;
    leftHorn.moveTo(446, 228);
    leftHorn.cubicTo(400, 206, 330, 176, 296, 84);
    leftHorn.cubicTo(290, 196, 328, 296, 390, 348);
    leftHorn.closeSubpath();

    QPainterPath rightHorn;
    rightHorn.moveTo(554, 228);
    rightHorn.cubicTo(600, 206, 670, 176, 704, 84);
    rightHorn.cubicTo(710, 196, 672, 296, 610, 348);
    rightHorn.closeSubpath();

    p.setPen(Qt::NoPen);
    p.setBrush(hornGrad);
    p.drawPath(leftHorn);
    p.drawPath(rightHorn);

    QLinearGradient markGrad(500, 110, 500, 935);
    markGrad.setColorAt(0.0, ember.lighter(110));
    markGrad.setColorAt(0.55, crimson);
    markGrad.setColorAt(1.0, QColor(90, 6, 32));

    QPainterPath aMark;
    aMark.setFillRule(Qt::OddEvenFill);
    aMark.moveTo(500, 110);
    aMark.lineTo(880, 935);
    aMark.lineTo(700, 935);
    aMark.lineTo(628, 770);
    aMark.lineTo(372, 770);
    aMark.lineTo(300, 935);
    aMark.lineTo(120, 935);
    aMark.closeSubpath();

    aMark.moveTo(500, 370);
    aMark.lineTo(572, 640);
    aMark.lineTo(428, 640);
    aMark.closeSubpath();

    p.setBrush(markGrad);
    p.drawPath(aMark);
    p.restore();
}

} // namespace

const QList<EffectMeta> &effectCatalog() {
    static const QList<EffectMeta> kEffects = {
        {EffectDaemonGlow,  "daemon_glow", "Daemon Glow",  "Thermal ember vision"},
        {EffectXRay,        "xray",        "X-Ray",        "Cold fluoroscope negative"},
        {EffectPopArt,      "pop_art",     "Pop Art",      "Four-panel Warhol silkscreen"},
        {EffectBulge,       "bulge",       "Bulge",        "Classic fisheye nose magnifier"},
        {EffectNormal,      "normal",      "Normal",       "Unfiltered camera feed"},
        {EffectDent,        "dent",        "Dent",         "Center pinch warp"},
        {EffectTwirl,       "twirl",       "Twirl",        "Vortex spin distortion"},
        {EffectTunnel,      "tunnel",      "Light Tunnel", "Radial kaleidoscopic stretch"},
        {EffectBeastieNoir, "noir_comic",  "Beastie Noir", "Charcoal ink & selective crimson"},
    };
    return kEffects;
}

QVariantList effectCatalogVariant() {
    QVariantList out;
    for (const EffectMeta &m : effectCatalog()) {
        QVariantMap row;
        row.insert(QStringLiteral("id"), m.id);
        row.insert(QStringLiteral("key"), QString::fromLatin1(m.key));
        row.insert(QStringLiteral("name"), QString::fromLatin1(m.name));
        row.insert(QStringLiteral("subtitle"), QString::fromLatin1(m.subtitle));
        out.append(row);
    }
    return out;
}

QString effectName(int effectId) {
    for (const EffectMeta &m : effectCatalog()) {
        if (m.id == effectId)
            return QString::fromLatin1(m.name);
    }
    return QStringLiteral("Normal");
}

QImage applyEffect(const QImage &source, int effectId, bool mirror) {
    if (source.isNull())
        return QImage();

    QImage base = source.format() == QImage::Format_ARGB32
        ? source
        : source.convertToFormat(QImage::Format_ARGB32);

    if (mirror)
        base = base.flipped(Qt::Horizontal);

    switch (effectId) {
    case EffectDaemonGlow:
        return applyDaemonGlow(base);
    case EffectXRay:
        return applyXRay(base);
    case EffectPopArt:
        return applyPopArt(base);
    case EffectBulge:
    case EffectDent:
    case EffectTwirl:
    case EffectTunnel:
        return applyRadialWarp(base, effectId);
    case EffectBeastieNoir:
        return applyBeastieNoir(base);
    case EffectNormal:
    default:
        return base;
    }
}

QImage renderStageTestFrame(int width, int height, double phaseSeconds) {
    width = std::max(64, width);
    height = std::max(48, height);

    QImage img(width, height, QImage::Format_ARGB32);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    // 1. Daemonarchy twilight horizon backdrop.
    QLinearGradient sky(0, 0, 0, height);
    sky.setColorAt(0.00, QColor(14, 4, 14));
    sky.setColorAt(0.38, QColor(58, 8, 30));
    sky.setColorAt(0.68, QColor(148, 20, 44));
    sky.setColorAt(0.84, QColor(235, 84, 52));
    sky.setColorAt(1.00, QColor(34, 6, 20));
    p.fillRect(0, 0, width, height, sky);

    // 2. Soft moving stage spotlight.
    const qreal sx = width * (0.5 + 0.14 * std::sin(phaseSeconds * 1.15));
    const qreal sy = height * (0.44 + 0.06 * std::cos(phaseSeconds * 0.85));
    QRadialGradient spot(QPointF(sx, sy), std::min(width, height) * 0.52);
    spot.setColorAt(0.0, QColor(255, 198, 128, 120));
    spot.setColorAt(0.45, QColor(255, 68, 56, 64));
    spot.setColorAt(1.0, QColor(20, 2, 12, 0));
    p.fillRect(0, 0, width, height, spot);

    // 3. Draped Photo Booth crimson velvet stage curtains on left & right!
    const int curtainW = std::max(28, width / 6);
    for (int side = 0; side < 2; ++side) {
        const int baseX = side == 0 ? 0 : (width - curtainW);
        const int folds = 5;
        const qreal foldW = static_cast<qreal>(curtainW) / folds;
        for (int f = 0; f < folds; ++f) {
            const qreal fx = baseX + f * foldW;
            QLinearGradient pleat(fx, 0, fx + foldW, 0);
            pleat.setColorAt(0.0, QColor(42, 3, 12, 235));
            pleat.setColorAt(0.45, QColor(168, 16, 34, 235));
            pleat.setColorAt(0.75, QColor(214, 34, 52, 225));
            pleat.setColorAt(1.0, QColor(32, 2, 10, 240));
            p.fillRect(QRectF(fx, 0, foldW + 0.8, height), pleat);
        }
    }

    // 4. Portrait subject silhouette + horned Daemonarchy portrait badge in center
    // so Bulge / Dent / Twirl / Tunnel / Pop Art / Noir effects show rich facial & geometric detail.
    const qreal cx = width * 0.5 + std::sin(phaseSeconds * 1.6) * (width * 0.025);
    const qreal cy = height * 0.52 + std::cos(phaseSeconds * 2.1) * (height * 0.015);
    const qreal headR = std::min(width, height) * 0.21;

    // Shoulders
    QPainterPath shoulders;
    shoulders.moveTo(cx - headR * 1.65, height);
    shoulders.quadTo(cx - headR * 1.35, cy + headR * 0.85, cx, cy + headR * 0.88);
    shoulders.quadTo(cx + headR * 1.35, cy + headR * 0.85, cx + headR * 1.65, height);
    shoulders.closeSubpath();
    p.setPen(QPen(QColor(255, 120, 96, 150), 2.0));
    p.setBrush(QColor(26, 18, 32, 235));
    p.drawPath(shoulders);

    // Daemonarchy collar badge
    drawDaemonarchyMark(
        p,
        QRectF(cx - headR * 0.34, cy + headR * 1.02, headR * 0.68, headR * 0.68),
        QColor(220, 20, 40),
        QColor(255, 112, 92));

    // Twin crimson daemon horns on portrait character!
    QPainterPath lHorn;
    lHorn.moveTo(cx - headR * 0.58, cy - headR * 0.58);
    lHorn.cubicTo(cx - headR * 0.95, cy - headR * 0.95,
                  cx - headR * 1.05, cy - headR * 1.48,
                  cx - headR * 0.66, cy - headR * 1.56);
    lHorn.cubicTo(cx - headR * 0.52, cy - headR * 1.18,
                  cx - headR * 0.35, cy - headR * 0.95,
                  cx - headR * 0.24, cy - headR * 0.82);
    lHorn.closeSubpath();

    QPainterPath rHorn;
    rHorn.moveTo(cx + headR * 0.58, cy - headR * 0.58);
    rHorn.cubicTo(cx + headR * 0.95, cy - headR * 0.95,
                  cx + headR * 1.05, cy - headR * 1.48,
                  cx + headR * 0.66, cy - headR * 1.56);
    rHorn.cubicTo(cx + headR * 0.52, cy - headR * 1.18,
                  cx + headR * 0.35, cy - headR * 0.95,
                  cx + headR * 0.24, cy - headR * 0.82);
    rHorn.closeSubpath();

    QLinearGradient hornFill(cx, cy - headR * 1.6, cx, cy - headR * 0.5);
    hornFill.setColorAt(0.0, QColor(255, 126, 98));
    hornFill.setColorAt(0.55, QColor(216, 18, 34));
    hornFill.setColorAt(1.0, QColor(112, 6, 18));
    p.setPen(Qt::NoPen);
    p.setBrush(hornFill);
    p.drawPath(lHorn);
    p.drawPath(rHorn);

    // Warm studio-lit portrait face disc
    QRadialGradient faceGrad(QPointF(cx - headR * 0.22, cy - headR * 0.25), headR * 1.25);
    faceGrad.setColorAt(0.0, QColor(252, 232, 214));
    faceGrad.setColorAt(0.65, QColor(224, 184, 162));
    faceGrad.setColorAt(1.0, QColor(156, 108, 96));
    p.setPen(QPen(QColor(48, 18, 24), 2.2));
    p.setBrush(faceGrad);
    p.drawEllipse(QPointF(cx, cy - headR * 0.08), headR * 0.88, headR * 0.95);

    // Cool studio sunglasses / eyes + friendly grin
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(22, 16, 28));
    p.drawRoundedRect(QRectF(cx - headR * 0.56, cy - headR * 0.30, headR * 0.46, headR * 0.28), 7, 7);
    p.drawRoundedRect(QRectF(cx + headR * 0.10, cy - headR * 0.30, headR * 0.46, headR * 0.28), 7, 7);
    p.fillRect(QRectF(cx - headR * 0.12, cy - headR * 0.22, headR * 0.24, headR * 0.07), QColor(22, 16, 28));

    // Lens glints
    p.setBrush(QColor(110, 226, 255, 185));
    p.drawEllipse(QPointF(cx - headR * 0.42, cy - headR * 0.21), headR * 0.08, headR * 0.05);
    p.drawEllipse(QPointF(cx + headR * 0.24, cy - headR * 0.21), headR * 0.08, headR * 0.05);

    // Smile arc
    QPainterPath smile;
    smile.moveTo(cx - headR * 0.34, cy + headR * 0.24);
    smile.quadTo(cx, cy + headR * 0.56, cx + headR * 0.34, cy + headR * 0.24);
    p.setPen(QPen(QColor(148, 22, 38), std::max(2.5, headR * 0.07), Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawPath(smile);

    // Color calibration chips along bottom stage edge for tonal richness
    static const QColor kChips[6] = {
        QColor(220, 24, 44),
        QColor(255, 152, 36),
        QColor(56, 210, 156),
        QColor(52, 164, 244),
        QColor(168, 85, 247),
        QColor(246, 242, 236),
    };
    const qreal chipW = std::min(width, height) * 0.045;
    const qreal totalChipsW = chipW * 6 + 6 * 5;
    qreal chipX = (width - totalChipsW) * 0.5;
    const qreal chipY = height - chipW - 10;
    p.setPen(QPen(QColor(255, 255, 255, 70), 1.0));
    for (int i = 0; i < 6; ++i) {
        p.setBrush(kChips[i]);
        p.drawRoundedRect(QRectF(chipX, chipY, chipW, chipW * 0.55), 3, 3);
        chipX += chipW + 6;
    }

    p.end();
    return img;
}

QImage composePhotoStrip(const QList<QImage> &frames,
                         const QColor &accentColor,
                         const QString &timestampLabel) {
    const QColor crimson = accentColor.isValid() ? accentColor : QColor(212, 16, 28);
    const QColor ember = crimson.lighter(135);

    const int cellW = 560;
    const int cellH = 420;
    const int margin = 32;
    const int gap = 20;
    const int footerH = 92;

    const int totalW = margin * 2 + cellW * 2 + gap;
    const int totalH = margin * 2 + cellH * 2 + gap + footerH;

    QImage strip(totalW, totalH, QImage::Format_ARGB32);
    QPainter p(&strip);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // Velvet obsidian booth card background.
    QLinearGradient bg(0, 0, 0, totalH);
    bg.setColorAt(0.0, QColor(18, 10, 16));
    bg.setColorAt(0.6, QColor(12, 8, 13));
    bg.setColorAt(1.0, QColor(24, 8, 16));
    p.fillRect(0, 0, totalW, totalH, bg);

    // Subtle outer border + inner crimson hairline.
    p.setPen(QPen(QColor(crimson.red(), crimson.green(), crimson.blue(), 130), 2.0));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(10, 10, totalW - 20, totalH - 20), 14, 14);

    for (int i = 0; i < 4; ++i) {
        const int col = i % 2;
        const int row = i / 2;
        const int x = margin + col * (cellW + gap);
        const int y = margin + row * (cellH + gap);
        const QRect cellRect(x, y, cellW, cellH);

        // White classic booth print mat border around each pose.
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(244, 240, 242));
        p.drawRoundedRect(cellRect.adjusted(-4, -4, 4, 4), 8, 8);

        if (i < frames.size() && !frames.at(i).isNull()) {
            const QImage scaled = frames.at(i).scaled(
                cellW, cellH, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
            const int sx = (scaled.width() - cellW) / 2;
            const int sy = (scaled.height() - cellH) / 2;
            p.drawImage(cellRect, scaled, QRect(sx, sy, cellW, cellH));
        } else {
            p.fillRect(cellRect, QColor(24, 16, 22));
        }

        // Pose index pill in bottom-right corner ("01".."04").
        const QRectF badge(x + cellW - 46, y + cellH - 30, 36, 22);
        p.setBrush(QColor(12, 8, 14, 185));
        p.setPen(QPen(QColor(crimson.red(), crimson.green(), crimson.blue(), 190), 1.0));
        p.drawRoundedRect(badge, 5, 5);

        QFont numFont(QStringLiteral("Monospace"), 9, QFont::Bold);
        p.setFont(numFont);
        p.setPen(QColor(248, 242, 244));
        p.drawText(badge, Qt::AlignCenter, QStringLiteral("0%1").arg(i + 1));
    }

    // Footer crest + title + timestamp.
    const int footerY = margin + cellH * 2 + gap + 18;
    drawDaemonarchyMark(p, QRectF(margin + 2, footerY + 6, 44, 48), crimson, ember);

    QFont brandFont(QStringLiteral("Sans Serif"), 14, QFont::Bold);
    brandFont.setLetterSpacing(QFont::AbsoluteSpacing, 2.4);
    p.setFont(brandFont);
    p.setPen(QColor(246, 240, 244));
    p.drawText(QRectF(margin + 58, footerY + 6, 520, 28),
               Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("DAEMONARCHY  ·  OMABOOTH"));

    QFont subFont(QStringLiteral("Monospace"), 10);
    p.setFont(subFont);
    p.setPen(QColor(196, 174, 184));
    p.drawText(QRectF(margin + 58, footerY + 32, 520, 22),
               Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("FOUR-POSE CAMERA STRIP"));

    p.setPen(ember);
    p.drawText(QRectF(totalW - margin - 360, footerY + 14, 360, 32),
               Qt::AlignRight | Qt::AlignVCenter,
               timestampLabel);

    p.end();
    return strip;
}

} // namespace omabooth
