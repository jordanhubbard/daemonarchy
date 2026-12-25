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
