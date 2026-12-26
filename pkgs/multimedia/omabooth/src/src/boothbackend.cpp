#include "boothbackend.h"

#include "effects.h"
#include "previewprovider.h"

#include <QClipboard>
#include <QColor>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImageWriter>
#include <QStandardPaths>
#include <QTextStream>
#include <QVariantMap>

#include <cstdio>

namespace {

const QString kDaemonCrimson = QStringLiteral("#D4101C");

QString omarchyCurrentDir() {
    return QDir::homePath() + QStringLiteral("/.local/state/omarchy/current");
}

QString omarchyColorsPath() {
    return omarchyCurrentDir() + QStringLiteral("/theme/colors.toml");
}

} // namespace

BoothBackend::BoothBackend(PreviewProvider *provider,
                           bool startInDemoStage,
                           QObject *parent)
    : QObject(parent),
      m_provider(provider),
      m_demoStage(startInDemoStage),
      m_captureDir(resolveCaptureDir()),
      m_omarchyAccent(kDaemonCrimson) {
    m_clock.start();

    QDir().mkpath(m_captureDir);
    if (m_provider)
        m_provider->setCaptureDir(m_captureDir);

    m_session.setVideoSink(&m_sink);
    connect(&m_sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &vf) {
        if (m_demoStage || !vf.isValid())
            return;
        const QImage img = vf.toImage();
        if (img.isNull())
            return;
        m_lastHardwareFrameMs = m_clock.elapsed();
        ingestRawFrame(img);
    });

    connect(&m_mediaDevices, &QMediaDevices::videoInputsChanged, this, &BoothBackend::refreshCameras);

    m_demoTimer.setInterval(45);
    connect(&m_demoTimer, &QTimer::timeout, this, &BoothBackend::onDemoTick);

    m_countdownTimer.setInterval(820);
    connect(&m_countdownTimer, &QTimer::timeout, this, &BoothBackend::onCountdownTick);

    m_flashOffTimer.setSingleShot(true);
    m_flashOffTimer.setInterval(240);
    connect(&m_flashOffTimer, &QTimer::timeout, this, [this] {
        if (m_flashActive) {
            m_flashActive = false;
            emit flashActiveChanged();
        }
    });

    const auto onThemeFs = [this] {
        watchTheme();
        loadThemeAccent();
    };
    connect(&m_themeWatcher, &QFileSystemWatcher::directoryChanged, this, onThemeFs);
    connect(&m_themeWatcher, &QFileSystemWatcher::fileChanged, this, onThemeFs);
    watchTheme();
    loadThemeAccent();

    m_lastRawFrame = omabooth::renderStageTestFrame(640, 480, 0.0);
    ingestRawFrame(m_lastRawFrame);
    reloadShots();
    refreshCameras();
    m_demoTimer.start();
}

BoothBackend::~BoothBackend() {
    stopHardwareCamera();
}

QString BoothBackend::resolveCaptureDir() {
    const QByteArray overrideDir = qgetenv("OMABOOTH_PICTURES_DIR");
    if (!overrideDir.isEmpty())
        return QFile::decodeName(overrideDir);

    QString pics = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (pics.isEmpty())
        pics = QDir::homePath() + QStringLiteral("/Pictures");
    return QDir(pics).filePath(QStringLiteral("Omabooth"));
}

QString BoothBackend::activeEffectName() const {
    return omabooth::effectName(m_activeEffect);
}

QVariantList BoothBackend::effects() const {
    return omabooth::effectCatalogVariant();
}

void BoothBackend::setActiveEffect(int effectId) {
    if (effectId < 0 || effectId >= omabooth::EffectCount)
        return;
    if (m_activeEffect == effectId)
        return;
    m_activeEffect = effectId;
    emit activeEffectChanged();
    if (!m_lastRawFrame.isNull())
        ingestRawFrame(m_lastRawFrame);
    setStatus(QStringLiteral("Effect: %1").arg(activeEffectName()));
}

void BoothBackend::setEffectsGridOpen(bool open) {
    if (m_effectsGridOpen == open)
        return;
    m_effectsGridOpen = open;
    if (m_effectsGridOpen) {
        m_selectedShot.clear();
        emit selectedShotChanged();
        refreshAllTiles();
    }
    emit effectsGridOpenChanged();
}

void BoothBackend::setMirrorEnabled(bool enabled) {
    if (m_mirrorEnabled == enabled)
        return;
    m_mirrorEnabled = enabled;
    emit mirrorEnabledChanged();
    if (!m_lastRawFrame.isNull())
        ingestRawFrame(m_lastRawFrame);
    setStatus(enabled ? QStringLiteral("Mirror preview on") : QStringLiteral("Mirror preview off"));
}

void BoothBackend::setFlashEnabled(bool enabled) {
    if (m_flashEnabled == enabled)
        return;
    m_flashEnabled = enabled;
    emit flashEnabledChanged();
    setStatus(enabled ? QStringLiteral("Screen flash enabled") : QStringLiteral("Screen flash off"));
}

void BoothBackend::setTimerEnabled(bool enabled) {
    if (m_timerEnabled == enabled)
        return;
    m_timerEnabled = enabled;
    emit timerEnabledChanged();
    setStatus(enabled ? QStringLiteral("3-second countdown enabled") : QStringLiteral("Instant shutter"));
}

void BoothBackend::setCaptureMode(int mode) {
    if (mode != ModeSingle && mode != ModeStrip4)
        return;
    if (m_captureMode == mode || m_busy)
        return;
    m_captureMode = mode;
    emit captureModeChanged();
    emit captureStateChanged();
    setStatus(mode == ModeStrip4
        ? QStringLiteral("4-Pose Photo Booth Strip mode")
        : QStringLiteral("Single Photo mode"));
}

void BoothBackend::setDemoStage(bool demo) {
    if (m_demoStage == demo)
        return;
    m_demoStage = demo;
    if (m_demoStage) {
        stopHardwareCamera();
        setStatus(QStringLiteral("Daemonarchy Stage Curtain generator active"));
    } else {
        startHardwareCamera();
    }
    emit demoStageChanged();
    emit camerasChanged();
}

QVariantList BoothBackend::cameras() const {
    QVariantList list;
    for (int i = 0; i < m_cameraDevices.size(); ++i) {
        QVariantMap item;
        item.insert(QStringLiteral("index"), i);
        item.insert(QStringLiteral("label"), m_cameraDevices.at(i).description());
        list.append(item);
    }
    return list;
}

void BoothBackend::setActiveCameraIndex(int index) {
    if (index < 0 || index >= m_cameraDevices.size())
        return;
    if (m_activeCameraIndex == index && !m_demoStage && m_camera != nullptr)
        return;
    m_activeCameraIndex = index;
    m_demoStage = false;
    emit demoStageChanged();
    startHardwareCamera();
    emit camerasChanged();
}

QString BoothBackend::activeSourceLabel() const {
    if (m_demoStage || m_cameraDevices.isEmpty())
        return QStringLiteral("Daemonarchy Stage (Demo)");
    if (m_activeCameraIndex >= 0 && m_activeCameraIndex < m_cameraDevices.size())
        return m_cameraDevices.at(m_activeCameraIndex).description();
    return QStringLiteral("Camera");
}

void BoothBackend::refreshCameras() {
    m_cameraDevices = QMediaDevices::videoInputs();
    if (m_activeCameraIndex >= m_cameraDevices.size())
        m_activeCameraIndex = 0;

    if (!m_demoStage) {
        if (!m_cameraDevices.isEmpty()) {
            startHardwareCamera();
        } else {
            stopHardwareCamera();
            setStatus(QStringLiteral("No V4L2/PipeWire camera detected — showing Stage Curtain"));
        }
    }
    emit camerasChanged();
}

void BoothBackend::startHardwareCamera() {
    stopHardwareCamera();
    if (m_demoStage || m_cameraDevices.isEmpty())
        return;
    if (m_activeCameraIndex < 0 || m_activeCameraIndex >= m_cameraDevices.size())
        m_activeCameraIndex = 0;

    const QCameraDevice dev = m_cameraDevices.at(m_activeCameraIndex);
    m_camera = new QCamera(dev, this);
    connect(m_camera, &QCamera::errorOccurred, this,
            [this](QCamera::Error, const QString &errStr) {
                if (!errStr.isEmpty())
                    setStatus(QStringLiteral("Camera notice: %1").arg(errStr));
            });
    m_session.setCamera(m_camera);
    m_camera->start();
    setStatus(QStringLiteral("Camera ready: %1").arg(dev.description()));
}

void BoothBackend::stopHardwareCamera() {
    if (!m_camera)
        return;
    m_camera->stop();
    m_session.setCamera(nullptr);
    m_camera->deleteLater();
    m_camera = nullptr;
}

void BoothBackend::onDemoTick() {
    // Feed the animated stage curtain when in demo mode, when no camera exists,
    // or while waiting for the first hardware V4L2 frame (>1200 ms idle).
    const bool needStageFallback = m_demoStage
        || m_cameraDevices.isEmpty()
        || (m_lastHardwareFrameMs == 0)
        || ((m_clock.elapsed() - m_lastHardwareFrameMs) > 1500);

    if (!needStageFallback)
        return;

    const double phase = m_clock.elapsed() / 1000.0;
    ingestRawFrame(omabooth::renderStageTestFrame(640, 480, phase));
}

void BoothBackend::ingestRawFrame(const QImage &raw) {
    m_lastRawFrame = raw;

    const QString res = QStringLiteral("%1×%2").arg(raw.width()).arg(raw.height());
    if (m_resolutionLabel != res) {
        m_resolutionLabel = res;
        emit resolutionChanged();
    }

    if (m_provider) {
        if (m_effectsGridOpen) {
            const QImage thumb = raw.scaled(256, 192, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            for (int i = 0; i < omabooth::EffectCount; ++i)
                m_provider->setEffectTile(i, omabooth::applyEffect(thumb, i, m_mirrorEnabled));
        } else {
            m_provider->setLiveFrame(omabooth::applyEffect(raw, m_activeEffect, m_mirrorEnabled));
        }
    }

    ++m_frameSeq;
    emit frameSeqChanged();
}

void BoothBackend::refreshAllTiles() {
    if (!m_provider || m_lastRawFrame.isNull())
        return;
    const QImage thumb = m_lastRawFrame.scaled(256, 192, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    for (int i = 0; i < omabooth::EffectCount; ++i)
        m_provider->setEffectTile(i, omabooth::applyEffect(thumb, i, m_mirrorEnabled));
    m_provider->setLiveFrame(omabooth::applyEffect(m_lastRawFrame, m_activeEffect, m_mirrorEnabled));
    ++m_frameSeq;
    emit frameSeqChanged();
}

void BoothBackend::triggerShutter() {
    if (m_busy) {
        cancelCapture();
        return;
    }

    m_effectsGridOpen = false;
    emit effectsGridOpenChanged();
    m_selectedShot.clear();
    emit selectedShotChanged();

    m_stripFrames.clear();
    m_stripPoseIndex = 1;
    m_busy = true;

    if (m_timerEnabled) {
        m_countdownValue = 3;
        emit captureStateChanged();
        setStatus(m_captureMode == ModeStrip4
            ? QStringLiteral("Pose 1 of 4 — Look at the camera!")
            : QStringLiteral("Smile!"));
        m_countdownTimer.start();
    } else {
        m_countdownValue = 0;
        emit captureStateChanged();
        performSnap();
    }
}

void BoothBackend::cancelCapture() {
    if (!m_busy)
        return;
    m_countdownTimer.stop();
    m_busy = false;
    m_countdownValue = 0;
    m_stripPoseIndex = 0;
    m_stripFrames.clear();
    emit captureStateChanged();
    setStatus(QStringLiteral("Capture cancelled"));
}

void BoothBackend::onCountdownTick() {
    if (!m_busy) {
        m_countdownTimer.stop();
        return;
    }
    if (m_countdownValue > 1) {
        --m_countdownValue;
        emit captureStateChanged();
        return;
    }
    m_countdownTimer.stop();
    m_countdownValue = 0;
    emit captureStateChanged();
    performSnap();
}

void BoothBackend::performSnap() {
    if (m_flashEnabled) {
        m_flashActive = true;
        emit flashActiveChanged();
        m_flashOffTimer.start();
    }

    const QImage processed = omabooth::applyEffect(m_lastRawFrame, m_activeEffect, m_mirrorEnabled);

    if (m_captureMode == ModeSingle) {
        const QString saved = writeImageAtomically(processed, QStringLiteral("omabooth"));
        m_busy = false;
        m_stripPoseIndex = 0;
        emit captureStateChanged();
        if (!saved.isEmpty()) {
            reloadShots();
            setSelectedShot(saved);
            setStatus(QStringLiteral("Saved %1").arg(saved));
            emit shotSaved(saved);
        }
        return;
    }

    // 4-Pose Strip mode!
    m_stripFrames.append(processed);
    if (m_stripFrames.size() < 4) {
        m_stripPoseIndex = static_cast<int>(m_stripFrames.size()) + 1;
        m_countdownValue = m_timerEnabled ? 2 : 1;
        emit captureStateChanged();
        setStatus(QStringLiteral("Pose %1 of 4 — Strike a new pose!").arg(m_stripPoseIndex));
        m_countdownTimer.start();
        return;
    }

    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd  HH:mm:ss"));
    const QImage strip = omabooth::composePhotoStrip(m_stripFrames, QColor(themeAccent()), stamp);
    const QString saved = writeImageAtomically(strip, QStringLiteral("omabooth_strip"));

    m_stripFrames.clear();
    m_busy = false;
    m_stripPoseIndex = 0;
    m_countdownValue = 0;
    emit captureStateChanged();

    if (!saved.isEmpty()) {
        reloadShots();
        setSelectedShot(saved);
        setStatus(QStringLiteral("Saved 4-pose strip %1").arg(saved));
        emit shotSaved(saved);
    }
}

void BoothBackend::captureImmediateNow() {
    const bool prevTimer = m_timerEnabled;
    const bool prevFlash = m_flashEnabled;
    m_timerEnabled = false;
    m_flashEnabled = false;

    if (m_captureMode == ModeSingle) {
        const QImage processed = omabooth::applyEffect(m_lastRawFrame, m_activeEffect, m_mirrorEnabled);
        const QString saved = writeImageAtomically(processed, QStringLiteral("omabooth"));
        if (!saved.isEmpty()) {
            reloadShots();
            setSelectedShot(saved);
            emit shotSaved(saved);
        }
    } else {
        QList<QImage> poses;
        const int sampleEffects[4] = {
            omabooth::EffectNormal,
            omabooth::EffectDaemonGlow,
            omabooth::EffectPopArt,
            omabooth::EffectBeastieNoir,
        };
        for (int i = 0; i < 4; ++i) {
            const QImage raw = omabooth::renderStageTestFrame(640, 480, i * 0.85);
            const int eff = (m_activeEffect == omabooth::EffectNormal) ? sampleEffects[i] : m_activeEffect;
            poses.append(omabooth::applyEffect(raw, eff, m_mirrorEnabled));
        }
        const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd  HH:mm:ss"));
        const QImage strip = omabooth::composePhotoStrip(poses, QColor(themeAccent()), stamp);
        const QString saved = writeImageAtomically(strip, QStringLiteral("omabooth_strip"));
        if (!saved.isEmpty()) {
            reloadShots();
            setSelectedShot(saved);
            emit shotSaved(saved);
        }
    }

    m_timerEnabled = prevTimer;
    m_flashEnabled = prevFlash;
}

QString BoothBackend::writeImageAtomically(const QImage &image, const QString &prefix) {
    if (image.isNull())
        return QString();

    QDir dir(m_captureDir);
    if (!dir.exists())
        dir.mkpath(QStringLiteral("."));

    const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
    const QString fileName = QStringLiteral("%1_%2.png").arg(prefix, ts);
    const QString finalPath = dir.filePath(fileName);
    const QString partPath = dir.filePath(QStringLiteral(".%1.part").arg(fileName));

    QImageWriter writer(partPath, QByteArrayLiteral("png"));
    if (!writer.write(image)) {
        QFile::remove(partPath);
        setStatus(QStringLiteral("Failed to write %1").arg(fileName));
        return QString();
    }

    if (std::rename(QFile::encodeName(partPath).constData(),
                    QFile::encodeName(finalPath).constData()) != 0) {
        QFile::remove(partPath);
        setStatus(QStringLiteral("Failed to finalize %1").arg(fileName));
        return QString();
    }

    return fileName;
}

void BoothBackend::reloadShots() {
    QDir dir(m_captureDir);
    const QFileInfoList entries = dir.entryInfoList(
        QStringList{QStringLiteral("*.png"), QStringLiteral("*.jpg")},
        QDir::Files | QDir::Readable,
        QDir::Time);

    QVariantList next;
    for (const QFileInfo &fi : entries) {
        QVariantMap row;
        row.insert(QStringLiteral("fileName"), fi.fileName());
        row.insert(QStringLiteral("path"), fi.absoluteFilePath());
        row.insert(QStringLiteral("isStrip"), fi.fileName().contains(QStringLiteral("strip")));
        row.insert(QStringLiteral("label"), fi.lastModified().toString(QStringLiteral("HH:mm:ss")));
        next.append(row);
    }
    m_shots = next;
    if (!m_selectedShot.isEmpty() && !QFileInfo::exists(dir.filePath(m_selectedShot))) {
        m_selectedShot.clear();
        emit selectedShotChanged();
    }
    emit shotsChanged();
}

void BoothBackend::setSelectedShot(const QString &fileName) {
    if (m_selectedShot == fileName)
        return;
    m_selectedShot = fileName;
    if (!m_selectedShot.isEmpty() && m_effectsGridOpen) {
        m_effectsGridOpen = false;
        emit effectsGridOpenChanged();
    }
    emit selectedShotChanged();
}

void BoothBackend::returnToLive() {
    setSelectedShot(QString());
}

bool BoothBackend::copyShotToClipboard(const QString &fileName) {
    const QString clean = QFileInfo(fileName).fileName();
    if (clean.isEmpty())
        return false;
    const QImage img(QDir(m_captureDir).filePath(clean));
    if (img.isNull())
        return false;
    if (QClipboard *cb = QGuiApplication::clipboard()) {
        cb->setImage(img);
        setStatus(QStringLiteral("Copied %1 to clipboard").arg(clean));
        return true;
    }
    return false;
}

bool BoothBackend::deleteShot(const QString &fileName) {
    const QString clean = QFileInfo(fileName).fileName();
    if (clean.isEmpty())
        return false;
    const QString fullPath = QDir(m_captureDir).filePath(clean);
    if (!QFile::remove(fullPath))
        return false;
    if (m_selectedShot == clean) {
        m_selectedShot.clear();
        emit selectedShotChanged();
    }
    reloadShots();
    setStatus(QStringLiteral("Deleted %1").arg(clean));
    return true;
}

void BoothBackend::openPicturesFolder() {
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_captureDir));
}

QString BoothBackend::themeAccent() const {
    return m_daemonPaletteLocked ? kDaemonCrimson : m_omarchyAccent;
}

QString BoothBackend::themeAccentForeground() const {
    return foregroundFor(themeAccent());
}

void BoothBackend::setDaemonPaletteLocked(bool locked) {
    if (m_daemonPaletteLocked == locked)
        return;
    m_daemonPaletteLocked = locked;
    emit themeChanged();
    setStatus(locked
        ? QStringLiteral("Palette: Daemonarchy Crimson")
        : QStringLiteral("Palette: Active Omarchy Theme"));
}

void BoothBackend::setStatus(const QString &msg) {
    if (m_statusText == msg)
        return;
    m_statusText = msg;
    emit statusTextChanged();
}

QString BoothBackend::accentFromColorsFile(const QString &path, const QString &fallback) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return fallback;

    QTextStream in(&file);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq < 0 || line.left(eq).trimmed() != QStringLiteral("accent"))
            continue;

        QString val = line.mid(eq + 1).trimmed();
        if (val.startsWith(QLatin1Char('"')) || val.startsWith(QLatin1Char('\''))) {
            const QChar q = val.front();
            const int end = val.indexOf(q, 1);
            if (end < 0)
                continue;
            val = val.mid(1, end - 1).trimmed();
        } else {
            const int cmt = val.indexOf(QLatin1Char('#'), val.startsWith(QLatin1Char('#')) ? 1 : 0);
            if (cmt >= 0)
                val = val.left(cmt).trimmed();
        }
        const QColor c(val);
        if (c.isValid())
            return c.name(QColor::HexRgb);
    }
    return fallback;
}

QString BoothBackend::foregroundFor(const QString &color) {
    const QColor c(color);
    if (!c.isValid())
        return QStringLiteral("#ffffff");
    const double lum = (0.299 * c.red() + 0.587 * c.green() + 0.114 * c.blue()) / 255.0;
    return lum > 0.62 ? QStringLiteral("#12080e") : QStringLiteral("#ffffff");
}

void BoothBackend::watchTheme() {
    const QStringList watched = m_themeWatcher.files() + m_themeWatcher.directories();
    if (!watched.isEmpty())
        m_themeWatcher.removePaths(watched);

    const QString cur = omarchyCurrentDir();
    if (QFileInfo::exists(cur))
        m_themeWatcher.addPath(cur);
    const QString colors = omarchyColorsPath();
    if (QFileInfo::exists(colors))
        m_themeWatcher.addPath(colors);
}

void BoothBackend::loadThemeAccent() {
    const QString next = accentFromColorsFile(omarchyColorsPath(), kDaemonCrimson);
    if (next == m_omarchyAccent)
        return;
    m_omarchyAccent = next;
    emit themeChanged();
}
