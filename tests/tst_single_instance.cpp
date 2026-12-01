#include "app/single_instance.h"

#include "test_isolation.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

#include <cstdio>

#ifdef Q_OS_UNIX
#include <sys/stat.h>
#endif

using bx::SingleInstance;

namespace {

void startHolder(QProcess &child, const QString &home)
{
    auto env = QProcessEnvironment::systemEnvironment();
    const QString config = QDir(home).filePath(QStringLiteral("config"));
    QVERIFY(QDir().mkpath(config));
    env.insert(QStringLiteral("HOME"), home);
    env.insert(QStringLiteral("XDG_CONFIG_HOME"), config);
    child.setProcessEnvironment(env);
    child.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--hold")});
    QVERIFY(child.waitForStarted(-1));
    while (!child.canReadLine())
        QVERIFY(child.waitForReadyRead(-1));
    QCOMPARE(child.readLine().trimmed(), QByteArray("locked"));
}

} // namespace

class SingleInstanceTest : public QObject {
    Q_OBJECT

private slots:
    void lifetime()
    {
        {
            SingleInstance first;
            QCOMPARE(first.status(), SingleInstance::First);
            SingleInstance second;
            QCOMPARE(second.status(), SingleInstance::AlreadyRunning);
        }
        QCOMPARE(SingleInstance().status(), SingleInstance::First);
    }

    void isolatedProfilesAndDeadHolder()
    {
        QTemporaryDir otherHome;
        QVERIFY(otherHome.isValid());
        QProcess holder, otherHolder;
        startHolder(holder, qEnvironmentVariable("HOME"));
        startHolder(otherHolder, otherHome.path());
        QCOMPARE(SingleInstance().status(), SingleInstance::AlreadyRunning);
        holder.kill();
        QVERIFY(holder.waitForFinished(-1));
        QCOMPARE(SingleInstance().status(), SingleInstance::First);
        otherHolder.closeWriteChannel();
        QVERIFY(otherHolder.waitForFinished(-1));
        QCOMPARE(otherHolder.exitStatus(), QProcess::NormalExit);
        QCOMPARE(otherHolder.exitCode(), 0);
    }

    void filesystemError_data()
    {
        QTest::addColumn<QString>("obstacle");
        QTest::newRow("settings directory is a file") << QStringLiteral("parent");
        QTest::newRow("lock file has no owner information") << QStringLiteral("empty");
#ifdef Q_OS_UNIX
        QTest::newRow("lock path is a FIFO") << QStringLiteral("fifo");
#endif
    }

    void filesystemError()
    {
        QFETCH(QString, obstacle);
        QTemporaryDir home;
        QVERIFY(home.isValid());
        const auto directory = home.filePath(QStringLiteral("config/bitrix24-client"));
        const auto path = obstacle == QStringLiteral("parent") ? directory : directory + "/client-instance.lock";
        QVERIFY(QDir().mkpath(QFileInfo(path).path()));
#ifdef Q_OS_UNIX
        if (obstacle == QStringLiteral("fifo")) {
            QCOMPARE(mkfifo(QFile::encodeName(path).constData(), S_IRUSR | S_IWUSR), 0);
        } else
#endif
        {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
        }

        auto env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("HOME"), home.path());
        env.insert(QStringLiteral("XDG_CONFIG_HOME"), home.filePath(QStringLiteral("config")));
        QProcess child;
        child.setProcessEnvironment(env);
        child.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--expect-error")});
        QVERIFY(child.waitForFinished(-1));
        QCOMPARE(child.exitStatus(), QProcess::NormalExit);
        QCOMPARE(child.exitCode(), 0);
    }
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.contains(QStringLiteral("--expect-error")))
        return SingleInstance().status() == SingleInstance::Error ? 0 : 1;
    if (args.contains(QStringLiteral("--hold"))) {
        SingleInstance instance;
        if (instance.status() != SingleInstance::First)
            return 1;
        std::puts("locked");
        std::fflush(stdout);
        std::getchar();
        return 0;
    }
    // The helper modes above run with the temporary home their parent gave them; the test
    // itself takes the lock in the CTest home, never in the owner's own configuration.
    test_isolation::requireIsolatedHome("tst_single_instance");
    SingleInstanceTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_single_instance.moc"
