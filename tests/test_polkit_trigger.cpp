// SPDX-License-Identifier: GPL-3.0-or-later
#include "backend/PolkitScanTrigger.hpp"

#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace linssid_ng;

namespace {

bool waitForSpyCount(QSignalSpy& spy, int expected, int timeoutMs) {
    QElapsedTimer timer;
    timer.start();
    while (spy.count() < expected && timer.elapsed() < timeoutMs) {
        QTest::qWait(10);
    }
    return spy.count() >= expected;
}

} // namespace

class TestPolkitTrigger : public QObject {
    Q_OBJECT

  private slots:
    void mockHelperProtocolAndErrorHandling() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        const QString scriptPath = tempDir.filePath(QStringLiteral("mock_helper.py"));
        QFile script(scriptPath);
        QVERIFY(script.open(QIODevice::WriteOnly | QIODevice::Truncate));
        script.write("#!/usr/bin/env python3\n"
                     "import sys\n"
                     "print('READY', flush=True)\n"
                     "for line in sys.stdin:\n"
                     "    cmd = line.strip()\n"
                     "    if cmd == 'SCAN 3':\n"
                     "        print('OK', flush=True)\n"
                     "    elif cmd == 'SCAN 4':\n"
                     "        print('BUSY', flush=True)\n"
                     "    elif cmd == 'SCAN 99':\n"
                     "        print('ERR NOT_WIRELESS', flush=True)\n"
                     "    elif cmd == 'QUIT':\n"
                     "        print('BYE', flush=True)\n"
                     "        break\n");
        script.close();
        QVERIFY(script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                      QFileDevice::ExeOwner));

        PolkitScanTrigger trigger;
        trigger.setHelperOverride(scriptPath, false);
        QVERIFY(trigger.isHelperAvailable());

        QSignalSpy readySpy(&trigger, &PolkitScanTrigger::sessionReady);
        QSignalSpy okSpy(&trigger, &PolkitScanTrigger::scanTriggered);
        QSignalSpy busySpy(&trigger, &PolkitScanTrigger::scanBusy);
        QSignalSpy errSpy(&trigger, &PolkitScanTrigger::triggerError);

        trigger.requestScan(3U);
        QVERIFY(waitForSpyCount(okSpy, 1, 2000));
        QCOMPARE(okSpy.count(), 1);
        QCOMPARE(readySpy.count(), 1);
        QCOMPARE(okSpy.at(0).at(0).toUInt(), 3U);

        trigger.requestScan(4U);
        QVERIFY(waitForSpyCount(busySpy, 1, 2000));
        QCOMPARE(busySpy.count(), 1);
        QCOMPARE(busySpy.at(0).at(0).toUInt(), 4U);

        trigger.requestScan(99U);
        QVERIFY(waitForSpyCount(errSpy, 1, 2000));
        QCOMPARE(errSpy.count(), 1);
        QVERIFY(errSpy.at(0).at(0).toString().contains(QStringLiteral("NOT_WIRELESS")));

        trigger.stopSession();
        QVERIFY(!trigger.isSessionActive());
    }

#ifdef LINSSID_NG_HELPER_BIN_PATH
    void realHelperBinaryValidatesProtocol() {
        QProcess proc;
        proc.start(QString::fromUtf8(LINSSID_NG_HELPER_BIN_PATH), {});
        QVERIFY2(proc.waitForStarted(2000), "Failed to launch linssid-ng-scan-helper");

        auto readLineBlocking = [&proc]() -> QByteArray {
            if (!proc.canReadLine()) {
                if (!proc.waitForReadyRead(2000)) {
                    return {};
                }
            }
            return proc.readLine().trimmed();
        };

        QCOMPARE(readLineBlocking(), QByteArray("READY"));

        proc.write("PING\n");
        QVERIFY(proc.waitForBytesWritten(1000));
        QCOMPARE(readLineBlocking(), QByteArray("PONG"));

        proc.write("SCAN abc\n");
        QVERIFY(proc.waitForBytesWritten(1000));
        QCOMPARE(readLineBlocking(), QByteArray("ERR INVALID_IFINDEX"));

        proc.write("SCAN 0\n");
        QVERIFY(proc.waitForBytesWritten(1000));
        QCOMPARE(readLineBlocking(), QByteArray("ERR INVALID_IFINDEX"));

        proc.write("SCAN 999999\n");
        QVERIFY(proc.waitForBytesWritten(1000));
        QCOMPARE(readLineBlocking(), QByteArray("ERR INVALID_IFINDEX"));

        proc.write("BOGUS\n");
        QVERIFY(proc.waitForBytesWritten(1000));
        QCOMPARE(readLineBlocking(), QByteArray("ERR UNKNOWN_COMMAND"));

        proc.write("QUIT\n");
        QVERIFY(proc.waitForBytesWritten(1000));
        QCOMPARE(readLineBlocking(), QByteArray("BYE"));
        QVERIFY(proc.waitForFinished(2000));
        QCOMPARE(proc.exitCode(), 0);
    }
#endif
};

QTEST_MAIN(TestPolkitTrigger)
#include "test_polkit_trigger.moc"
