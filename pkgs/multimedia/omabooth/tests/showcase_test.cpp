// Runs the real QML application without a camera and validates its PNG outputs.
// usage: omabooth_showcase_test /path/to/omabooth
#include <QtTest>

#include <QDir>
#include <QFile>
#include <QImage>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSet>
#include <QTemporaryDir>

namespace {

QString g_binary;

QProcessEnvironment testEnvironment()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
    env.insert(QStringLiteral("QT_QUICK_BACKEND"), QStringLiteral("software"));
    return env;
}

// A decodable PNG larger than 100x100 with more than 16 distinct pixel values.
bool checkPng(const QString &path, QString *why)
{
    QImage image;
    if (!image.load(path, "PNG")) {
        *why = QStringLiteral("not a valid PNG: ") + path;
        return false;
    }
    if (image.width() <= 100 || image.height() <= 100) {
        *why = QStringLiteral("too small: ") + path;
        return false;
    }
    const QImage rgb = image.convertToFormat(QImage::Format_RGB32);
    QSet<QRgb> colors;
    for (int y = 0; y < rgb.height() && colors.size() <= 16; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(rgb.constScanLine(y));
        for (int x = 0; x < rgb.width() && colors.size() <= 16; ++x)
            colors.insert(line[x]);
    }
    if (colors.size() <= 16) {
        *why = QStringLiteral("blank image: ") + path;
        return false;
    }
    return true;
}

QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

} // namespace

class ShowcaseTest : public QObject
{
    Q_OBJECT
private slots:
    void rendersEffectsAndCaptures()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString out = QDir(tmp.path()).filePath(QStringLiteral("showcase"));
        QProcessEnvironment env = testEnvironment();
        env.insert(QStringLiteral("OMABOOTH_PICTURES_DIR"), QDir(out).filePath(QStringLiteral("shots")));

        QProcess p;
        p.setProcessEnvironment(env);
        p.start(g_binary, {QStringLiteral("--showcase-dir"), out});
        QVERIFY2(p.waitForFinished(30000), "showcase run timed out");
        const QString err = QString::fromLocal8Bit(p.readAllStandardError());
        qInfo().noquote() << err;
        QCOMPARE(p.exitStatus(), QProcess::NormalExit);
        QCOMPARE(p.exitCode(), 0);
        for (const char *diag : {"ReferenceError", "TypeError", "Binding loop", "failed to load component"})
            QVERIFY2(!err.contains(QLatin1String(diag)), qPrintable(err));

        QString why;
        for (const char *name : {"stage", "effects", "strip"}) {
            const QString path = QDir(out).filePath(QStringLiteral("omabooth-%1.png").arg(QLatin1String(name)));
            QVERIFY2(checkPng(path, &why), qPrintable(why));
        }
        QVERIFY(readAll(QDir(out).filePath(QStringLiteral("omabooth-stage.png")))
                != readAll(QDir(out).filePath(QStringLiteral("omabooth-effects.png"))));

        const QStringList shots = QDir(QDir(out).filePath(QStringLiteral("shots")))
                                      .entryList({QStringLiteral("*.png")}, QDir::Files);
        QCOMPARE(shots.size(), 2);
        for (const QString &s : shots)
            QVERIFY2(checkPng(QDir(out).filePath(QStringLiteral("shots/") + s), &why), qPrintable(why));
    }

    void unwritableOutputFails()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString blocked = QDir(tmp.path()).filePath(QStringLiteral("blocked"));
        QFile f(blocked);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("Not a directory\n");
        f.close();

        QProcess p;
        p.setProcessEnvironment(testEnvironment());
        p.start(g_binary, {QStringLiteral("--showcase-dir"), blocked});
        QVERIFY2(p.waitForFinished(30000), "showcase run timed out");
        QCOMPARE(p.exitCode(), 3);
    }
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc < 2) {
        fprintf(stderr, "usage: %s /path/to/omabooth\n", argv[0]);
        return 2;
    }
    g_binary = QFileInfo(QString::fromLocal8Bit(argv[1])).absoluteFilePath();
    char *args[] = {argv[0], nullptr};
    int n = 1;
    ShowcaseTest t;
    return QTest::qExec(&t, n, args);
}

#include "showcase_test.moc"
