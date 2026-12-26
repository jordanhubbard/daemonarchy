#pragma once

#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>
#include <QVector>

class PreviewProvider : public QQuickImageProvider {
public:
    PreviewProvider();

    void setLiveFrame(const QImage &frame);
    void setEffectTile(int effectId, const QImage &tile);
    void setCaptureDir(const QString &dirPath);

    QImage liveFrameSnapshot() const;

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    mutable QMutex m_mutex;
    QImage m_liveFrame;
    QVector<QImage> m_tiles;
    QString m_captureDir;
};
