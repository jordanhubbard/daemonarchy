// omabooth — Daemonarchy's homage to classic Photo Booth.
// Qt Quick (QML) + QtMultimedia V4L2/PipeWire camera booth with 9 live effects
// and 4-pose photo strips.

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>

#include "boothbackend.h"
#include "previewprovider.h"

int main(int argc, char *argv[]) {
    if (!qEnvironmentVariableIsSet("QT_FFMPEG_DECODING_HW_DEVICE_TYPES"))
        qputenv("QT_FFMPEG_DECODING_HW_DEVICE_TYPES", "vaapi,cuda");

    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("omabooth"));
    app.setApplicationDisplayName(QStringLiteral("Omabooth"));
    app.setDesktopFileName(QStringLiteral("omabooth"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("omabooth")));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Daemonarchy Photo Booth — live camera effects and 4-pose strips"));
    parser.addHelpOption();

    QCommandLineOption demoOpt(
        QStringList{QStringLiteral("d"), QStringLiteral("demo")},
        QStringLiteral("Start with the animated Daemonarchy Stage Curtain camera feed."));
    QCommandLineOption showcaseOpt(
        QStringLiteral("showcase-dir"),
        QStringLiteral("Render stage, 3x3 effects matrix, and 4-pose strip PNGs into <dir> and exit."),
        QStringLiteral("dir"));
    parser.addOption(demoOpt);
    parser.addOption(showcaseOpt);
    parser.process(app);

    const QString showcaseDir = parser.value(showcaseOpt);
    const bool startDemo = parser.isSet(demoOpt) || !showcaseDir.isEmpty();

    if (!showcaseDir.isEmpty() && !qEnvironmentVariableIsSet("OMABOOTH_PICTURES_DIR"))
        qputenv("OMABOOTH_PICTURES_DIR", QDir(showcaseDir).filePath(QStringLiteral("shots")).toUtf8());

    QQuickStyle::setStyle(QStringLiteral("Material"));

    auto *provider = new PreviewProvider();
    BoothBackend backend(provider, startDemo, &app);

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("booth"), provider);
    engine.rootContext()->setContextProperty(QStringLiteral("booth"), &backend);

    engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;

    if (!showcaseDir.isEmpty()) {
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        if (!win)
            return 2;

        QDir outDir(showcaseDir);
        if (!outDir.mkpath(QStringLiteral(".")))
            return 3;

        // Populate two filmstrip items first (one 1-up, one 4-pose strip), then return to live stage.
        backend.setActiveEffect(0); // Daemon Glow shot in tray
        backend.setCaptureMode(BoothBackend::ModeSingle);
        backend.captureImmediateNow();

        backend.setActiveEffect(4); // Normal + multi-effect 4-pose strip in tray
        backend.setCaptureMode(BoothBackend::ModeStrip4);
        backend.captureImmediateNow();

        // Copy the generated 4-pose strip to <showcaseDir>/omabooth-strip.png
        if (!backend.shots().isEmpty()) {
            const QVariantMap newest = backend.shots().first().toMap();
            QFile::remove(outDir.filePath(QStringLiteral("omabooth-strip.png")));
            if (!QFile::copy(newest.value(QStringLiteral("path")).toString(),
                             outDir.filePath(QStringLiteral("omabooth-strip.png"))))
                return 3;
        } else {
            return 3;
        }

        backend.returnToLive();
        backend.setActiveEffect(4);
        backend.refreshAllTiles();

        QTimer::singleShot(180, &app, [win, outDir, &backend, &app]() {
            const QImage stageImg = win->grabWindow();
            if (!stageImg.save(outDir.filePath(QStringLiteral("omabooth-stage.png")))) {
                app.exit(3);
                return;
            }

            backend.setEffectsGridOpen(true);
            backend.refreshAllTiles();

            QTimer::singleShot(180, &app, [win, outDir, &app]() {
                const QImage gridImg = win->grabWindow();
                app.exit(gridImg.save(outDir.filePath(QStringLiteral("omabooth-effects.png"))) ? 0 : 3);
            });
        });
    }

    return app.exec();
}
