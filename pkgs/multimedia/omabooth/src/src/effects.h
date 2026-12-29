#pragma once

#include <QColor>
#include <QImage>
#include <QList>
#include <QString>
#include <QVariantList>

namespace omabooth {

// Ordered in 3x3 Photo Booth matrix order (row-major, center = 4 = Normal).
enum EffectId : int {
    EffectDaemonGlow = 0,
    EffectXRay = 1,
    EffectPopArt = 2,
    EffectBulge = 3,
    EffectNormal = 4,
    EffectDent = 5,
    EffectTwirl = 6,
    EffectTunnel = 7,
    EffectBeastieNoir = 8,
    EffectCount = 9
};

struct EffectMeta {
    int id;
    const char *key;
    const char *name;
    const char *subtitle;
};

const QList<EffectMeta> &effectCatalog();
QVariantList effectCatalogVariant();
QString effectName(int effectId);

// Applies horizontal mirroring (if mirror == true) and the selected Photo Booth
// effect. Converts input to Format_ARGB32 internally if needed.
QImage applyEffect(const QImage &source, int effectId, bool mirror);

// Generates an animated 16:10 / 4:3 "Daemonarchy Velvet Stage" synthetic camera
// frame used in --demo mode, headless tests, or when no V4L2/PipeWire camera is
// attached.
QImage renderStageTestFrame(int width, int height, double phaseSeconds);

// Composites 4 captured frames into a classic 2x2 Daemonarchy Photo Booth strip
// with velvet obsidian card stock, crimson accent trim, horned-A crest, and
// timestamp footer.
QImage composePhotoStrip(const QList<QImage> &frames,
                         const QColor &accentColor,
                         const QString &timestampLabel);

} // namespace omabooth
