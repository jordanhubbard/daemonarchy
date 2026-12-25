#pragma once

#include <QCamera>
#include <QCameraDevice>
#include <QElapsedTimer>
#include <QFileSystemWatcher>
#include <QImage>
#include <QList>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVideoFrame>
#include <QVideoSink>

class PreviewProvider;

class BoothBackend : public QObject {
    Q_OBJECT
    Q_PROPERTY(int frameSeq READ frameSeq NOTIFY frameSeqChanged)
    Q_PROPERTY(int activeEffect READ activeEffect WRITE setActiveEffect NOTIFY activeEffectChanged)
    Q_PROPERTY(QString activeEffectName READ activeEffectName NOTIFY activeEffectChanged)
    Q_PROPERTY(QVariantList effects READ effects CONSTANT)
    Q_PROPERTY(bool effectsGridOpen READ effectsGridOpen WRITE setEffectsGridOpen NOTIFY effectsGridOpenChanged)
    Q_PROPERTY(bool mirrorEnabled READ mirrorEnabled WRITE setMirrorEnabled NOTIFY mirrorEnabledChanged)
    Q_PROPERTY(bool flashEnabled READ flashEnabled WRITE setFlashEnabled NOTIFY flashEnabledChanged)
    Q_PROPERTY(bool timerEnabled READ timerEnabled WRITE setTimerEnabled NOTIFY timerEnabledChanged)
    Q_PROPERTY(int captureMode READ captureMode WRITE setCaptureMode NOTIFY captureModeChanged)
    Q_PROPERTY(bool demoStage READ demoStage WRITE setDemoStage NOTIFY demoStageChanged)
    Q_PROPERTY(bool hasHardwareCamera READ hasHardwareCamera NOTIFY camerasChanged)
    Q_PROPERTY(QVariantList cameras READ cameras NOTIFY camerasChanged)
    Q_PROPERTY(int activeCameraIndex READ activeCameraIndex WRITE setActiveCameraIndex NOTIFY camerasChanged)
    Q_PROPERTY(QString activeSourceLabel READ activeSourceLabel NOTIFY camerasChanged)
    Q_PROPERTY(QString resolutionLabel READ resolutionLabel NOTIFY resolutionChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY captureStateChanged)
    Q_PROPERTY(int countdownValue READ countdownValue NOTIFY captureStateChanged)
    Q_PROPERTY(int stripPoseIndex READ stripPoseIndex NOTIFY captureStateChanged)
    Q_PROPERTY(int stripPoseTotal READ stripPoseTotal NOTIFY captureStateChanged)
    Q_PROPERTY(bool flashActive READ flashActive NOTIFY flashActiveChanged)
    Q_PROPERTY(QVariantList shots READ shots NOTIFY shotsChanged)
    Q_PROPERTY(QString selectedShot READ selectedShot WRITE setSelectedShot NOTIFY selectedShotChanged)
    Q_PROPERTY(QString captureDir READ captureDir CONSTANT)
    Q_PROPERTY(QString themeAccent READ themeAccent NOTIFY themeChanged)
    Q_PROPERTY(QString themeAccentForeground READ themeAccentForeground NOTIFY themeChanged)
    Q_PROPERTY(bool daemonPaletteLocked READ daemonPaletteLocked WRITE setDaemonPaletteLocked NOTIFY themeChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)

public:
    enum CaptureMode : int {
        ModeSingle = 0,
        ModeStrip4 = 1
    };
    Q_ENUM(CaptureMode)

    explicit BoothBackend(PreviewProvider *provider,
                          bool startInDemoStage = false,
                          QObject *parent = nullptr);
    ~BoothBackend() override;

    int frameSeq() const { return m_frameSeq; }
    int activeEffect() const { return m_activeEffect; }
    void setActiveEffect(int effectId);
    QString activeEffectName() const;
    QVariantList effects() const;

    bool effectsGridOpen() const { return m_effectsGridOpen; }
    void setEffectsGridOpen(bool open);

    bool mirrorEnabled() const { return m_mirrorEnabled; }
    void setMirrorEnabled(bool enabled);

    bool flashEnabled() const { return m_flashEnabled; }
    void setFlashEnabled(bool enabled);

    bool timerEnabled() const { return m_timerEnabled; }
    void setTimerEnabled(bool enabled);

    int captureMode() const { return m_captureMode; }
    void setCaptureMode(int mode);

    bool demoStage() const { return m_demoStage; }
    void setDemoStage(bool demo);

    bool hasHardwareCamera() const { return !m_cameraDevices.isEmpty(); }
    QVariantList cameras() const;
    int activeCameraIndex() const { return m_activeCameraIndex; }
    void setActiveCameraIndex(int index);
    QString activeSourceLabel() const;
    QString resolutionLabel() const { return m_resolutionLabel; }

    bool busy() const { return m_busy; }
    int countdownValue() const { return m_countdownValue; }
    int stripPoseIndex() const { return m_stripPoseIndex; }
    int stripPoseTotal() const { return m_captureMode == ModeStrip4 ? 4 : 1; }
    bool flashActive() const { return m_flashActive; }

    QVariantList shots() const { return m_shots; }
    QString selectedShot() const { return m_selectedShot; }
    void setSelectedShot(const QString &fileName);

    QString captureDir() const { return m_captureDir; }
    QString themeAccent() const;
    QString themeAccentForeground() const;
    bool daemonPaletteLocked() const { return m_daemonPaletteLocked; }
    void setDaemonPaletteLocked(bool locked);
    QString statusText() const { return m_statusText; }

    Q_INVOKABLE void triggerShutter();
    Q_INVOKABLE void cancelCapture();
    Q_INVOKABLE void captureImmediateNow();
    Q_INVOKABLE bool copyShotToClipboard(const QString &fileName);
    Q_INVOKABLE bool deleteShot(const QString &fileName);
    Q_INVOKABLE void openPicturesFolder();
    Q_INVOKABLE void returnToLive();

    // Renders all 9 effect tiles immediately (useful on opening the 3x3 matrix or tests).
    void refreshAllTiles();

    static QString accentFromColorsFile(const QString &path, const QString &fallback);
    static QString foregroundFor(const QString &color);
    static QString resolveCaptureDir();

signals:
    void frameSeqChanged();
    void activeEffectChanged();
    void effectsGridOpenChanged();
    void mirrorEnabledChanged();
    void flashEnabledChanged();
    void timerEnabledChanged();
    void captureModeChanged();
    void demoStageChanged();
    void camerasChanged();
    void resolutionChanged();
    void captureStateChanged();
    void flashActiveChanged();
    void shotsChanged();
    void selectedShotChanged();
    void themeChanged();
    void statusTextChanged();
    void shotSaved(const QString &fileName);

private:
    void refreshCameras();
    void startHardwareCamera();
    void stopHardwareCamera();
    void ingestRawFrame(const QImage &raw);
    void onDemoTick();
    void onCountdownTick();
    void performSnap();
    QString writeImageAtomically(const QImage &image, const QString &prefix);
    void reloadShots();
    void setStatus(const QString &msg);
    void watchTheme();
    void loadThemeAccent();

    PreviewProvider *m_provider;
    QMediaDevices m_mediaDevices;
    QList<QCameraDevice> m_cameraDevices;
    QMediaCaptureSession m_session;
    QVideoSink m_sink;
    QCamera *m_camera = nullptr;

    QTimer m_demoTimer;
    QTimer m_countdownTimer;
    QTimer m_flashOffTimer;
    QElapsedTimer m_clock;
    qint64 m_lastHardwareFrameMs = 0;

    QImage m_lastRawFrame;
    QList<QImage> m_stripFrames;

    int m_frameSeq = 0;
    int m_activeEffect = 4; // EffectNormal (center of 3x3 grid)
    bool m_effectsGridOpen = false;
    bool m_mirrorEnabled = true;
    bool m_flashEnabled = true;
    bool m_timerEnabled = true;
    int m_captureMode = ModeSingle;
    bool m_demoStage = false;
    int m_activeCameraIndex = 0;
    QString m_resolutionLabel = QStringLiteral("640×480");

    bool m_busy = false;
    int m_countdownValue = 0;
    int m_stripPoseIndex = 0;
    bool m_flashActive = false;

    QString m_captureDir;
    QVariantList m_shots;
    QString m_selectedShot;

    QString m_omarchyAccent;
    bool m_daemonPaletteLocked = true;
    QString m_statusText;
    QFileSystemWatcher m_themeWatcher;
};
