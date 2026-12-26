#include "boothbackend.h"
#include "effects.h"
#include "previewprovider.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class BackendTest : public QObject {
    Q_OBJECT

private slots:
    void realCamera() {
        if (qgetenv("OMABOOTH_TEST_CAMERA") != "1")
            QSKIP("Set OMABOOTH_TEST_CAMERA=1 on a camera-equipped test host");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        qputenv("OMABOOTH_PICTURES_DIR", dir.path().toUtf8());
        PreviewProvider provider;
        BoothBackend backend(&provider, false);
        QVERIFY2(backend.hasHardwareCamera(), "No camera enumerated by Qt Multimedia");
        QVERIFY(!backend.demoStage());
        auto *camera = backend.findChild<QCamera *>();
        QVERIFY(camera);
        QVERIFY(camera->captureSession());
        auto *sink = camera->captureSession()->videoSink();
        QVERIFY(sink);
        for (const auto &format : camera->cameraDevice().videoFormats())
            qInfo() << "Camera format:" << format.resolution() << format.pixelFormat()
                    << format.minFrameRate() << format.maxFrameRate();
        QSignalSpy frames(sink, &QVideoSink::videoFrameChanged);
        QTRY_VERIFY_WITH_TIMEOUT(frames.size() >= 5 || camera->error() != QCamera::NoError, 15000);
        QVERIFY2(frames.size() >= 5, qPrintable(camera->errorString()));
        const QImage live = qvariant_cast<QVideoFrame>(frames.last().first()).toImage();
        QVERIFY2(!live.isNull(), qPrintable(camera->errorString()));
        qInfo() << "Real camera frames:" << frames.size() << "resolution:" << live.size();

        backend.setActiveEffect(omabooth::EffectNormal);
        backend.setMirrorEnabled(false);
        backend.setTimerEnabled(false);
        QSignalSpy saved(&backend, &BoothBackend::shotSaved);
        backend.triggerShutter();
        QCOMPARE(saved.size(), 1);
        const QImage photo(QDir(dir.path()).filePath(saved.last().first().toString()));
        QCOMPARE(photo.convertToFormat(QImage::Format_ARGB32), live.convertToFormat(QImage::Format_ARGB32));

        backend.setCaptureMode(BoothBackend::ModeStrip4);
        backend.triggerShutter();
        QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 2, 15000);
        const QImage strip(QDir(dir.path()).filePath(saved.last().first().toString()));
        QVERIFY(!strip.isNull());
        QCOMPARE(strip.size(), QSize(1204, 1016));
        QVERIFY(!backend.busy());
    }

    void effectsAndMirror() {
        const QImage frame = omabooth::renderStageTestFrame(160, 120, 0.0);
        QVERIFY(!frame.isNull());
        QCOMPARE(omabooth::effectCatalog().size(), omabooth::EffectCount);
        for (int effect = 0; effect < omabooth::EffectCount; ++effect) {
            const QImage image = omabooth::applyEffect(frame, effect, false);
            QCOMPARE(image.size(), frame.size());
            QVERIFY(!image.isNull());
            if (effect != omabooth::EffectNormal)
                QVERIFY(image != frame);
        }
        QCOMPARE(omabooth::applyEffect(frame, omabooth::EffectNormal, false), frame);
        QCOMPARE(omabooth::applyEffect(frame, omabooth::EffectNormal, true), frame.mirrored(true, false));
        QVERIFY(omabooth::applyEffect(QImage(), omabooth::EffectNormal, false).isNull());
    }

    void captureAndReload() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        qputenv("OMABOOTH_PICTURES_DIR", dir.path().toUtf8());
        PreviewProvider provider;
        BoothBackend backend(&provider, true);
        QVERIFY(backend.demoStage());
        QSignalSpy saved(&backend, &BoothBackend::shotSaved);
        backend.setTimerEnabled(false);
        backend.triggerShutter();
        QCOMPARE(saved.size(), 1);
        QCOMPARE(backend.shots().size(), 1);
        QVERIFY(!backend.busy());
        const QString singleName = saved.first().first().toString();
        const QImage single(QDir(dir.path()).filePath(singleName));
        QCOMPARE(single.size(), QSize(640, 480));

        backend.setCaptureMode(BoothBackend::ModeStrip4);
        backend.triggerShutter();
        QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 2, 10000);
        QVERIFY(!backend.busy());
        const QString stripName = saved.last().first().toString();
        const QImage strip(QDir(dir.path()).filePath(stripName));
        QVERIFY(!strip.isNull());
        QVERIFY(strip.width() > single.width());
        QVERIFY(strip.height() > single.height());
        QCOMPARE(backend.shots().size(), 2);

        PreviewProvider reloadedProvider;
        BoothBackend reloaded(&reloadedProvider, true);
        QCOMPARE(reloaded.shots().size(), 2);
        QVERIFY(reloaded.deleteShot(singleName));
        QVERIFY(!QFile::exists(QDir(dir.path()).filePath(singleName)));
        QCOMPARE(reloaded.shots().size(), 1);
        QVERIFY(!reloaded.deleteShot(QStringLiteral("missing.png")));
    }

    void cancelCountdown() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        qputenv("OMABOOTH_PICTURES_DIR", dir.path().toUtf8());
        PreviewProvider provider;
        BoothBackend backend(&provider, true);
        backend.setTimerEnabled(true);
        backend.triggerShutter();
        QVERIFY(backend.busy());
        QCOMPARE(backend.countdownValue(), 3);
        backend.cancelCapture();
        QVERIFY(!backend.busy());
        QCOMPARE(backend.countdownValue(), 0);
        QTest::qWait(900);
        QVERIFY(backend.shots().isEmpty());
    }
};

QTEST_MAIN(BackendTest)
#include "backend_test.moc"
