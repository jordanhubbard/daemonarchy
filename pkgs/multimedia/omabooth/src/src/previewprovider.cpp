#include "previewprovider.h"

#include "effects.h"

#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QMutexLocker>

PreviewProvider::PreviewProvider()
    : QQuickImageProvider(QQuickImageProvider::Image),
      m_tiles(omabooth::EffectCount) {
    const QImage initial = omabooth::renderStageTestFrame(640, 480, 0.0);
    m_liveFrame = omabooth::applyEffect(initial, omabooth::EffectNormal, true);
    const QImage small = initial.scaled(240, 180, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    for (int i = 0; i < omabooth::EffectCount; ++i)
        m_tiles[i] = omabooth::applyEffect(small, i, true);
}

void PreviewProvider::setLiveFrame(const QImage &frame) {
    QMutexLocker lock(&m_mutex);
    m_liveFrame = frame;
}

void PreviewProvider::setEffectTile(int effectId, const QImage &tile) {
    if (effectId < 0 || effectId >= m_tiles.size())
        return;
    QMutexLocker lock(&m_mutex);
    m_tiles[effectId] = tile;
}

void PreviewProvider::setCaptureDir(const QString &dirPath) {
    QMutexLocker lock(&m_mutex);
    m_captureDir = dirPath;
}

QImage PreviewProvider::liveFrameSnapshot() const {
    QMutexLocker lock(&m_mutex);
    return m_liveFrame;
}

QImage PreviewProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize) {
    QImage out;
    const QString cleanId = id.section(QLatin1Char('?'), 0, 0);
    const QStringList parts = cleanId.split(QLatin1Char('/'), Qt::SkipEmptyParts);

    if (!parts.isEmpty() && parts.first() == QStringLiteral("live")) {
        QMutexLocker lock(&m_mutex);
        out = m_liveFrame;
    } else if (parts.size() >= 2 && parts.first() == QStringLiteral("tile")) {
        const int idx = parts.at(1).toInt();
        QMutexLocker lock(&m_mutex);
        if (idx >= 0 && idx < m_tiles.size())
            out = m_tiles.at(idx);
    } else if (parts.size() >= 2 && parts.first() == QStringLiteral("shot")) {
        QString dir;
        {
            QMutexLocker lock(&m_mutex);
            dir = m_captureDir;
        }
        const QString fileName = QFileInfo(parts.at(1)).fileName();
        if (!dir.isEmpty() && !fileName.isEmpty()) {
            QImageReader reader(QDir(dir).filePath(fileName));
            reader.setAutoTransform(true);
            out = reader.read();
        }
    }

    if (out.isNull()) {
        out = QImage(320, 240, QImage::Format_ARGB32);
        out.fill(QColor(18, 10, 16));
    }

    if (size)
        *size = out.size();

    if (requestedSize.isValid() && requestedSize.width() > 0 && requestedSize.height() > 0)
        return out.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    return out;
}
