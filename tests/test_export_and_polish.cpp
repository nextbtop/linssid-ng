// SPDX-License-Identifier: GPL-3.0-or-later
#include "backend/ReplayBackend.hpp"
#include "backend/WifiDiagnostics.hpp"
#include "core/export/SnapshotSerializer.hpp"
#include "core/oui/OuiDatabase.hpp"
#include "ui/FilterBar.hpp"
#include "ui/MainWindow.hpp"
#include "ui/NoticeBanner.hpp"
#include "ui/ThemeManager.hpp"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QPushButton>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>

using namespace linssid_ng;

namespace {

void writeRfkillEntry(const QDir& root, const QString& name, const QString& type, int soft,
                      int hard) {
    QVERIFY(root.mkdir(name));
    QDir entry(root.filePath(name));

    auto writeText = [&entry](const QString& fileName, const QByteArray& content) {
        QFile f(entry.filePath(fileName));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(content);
    };
    writeText(QStringLiteral("type"), type.toUtf8() + '\n');
    writeText(QStringLiteral("soft"), QByteArray::number(soft) + '\n');
    writeText(QStringLiteral("hard"), QByteArray::number(hard) + '\n');
}

} // namespace

class TestExportAndPolish : public QObject {
    Q_OBJECT

  private slots:
    void rfkillSysfsDetection() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QDir root(tempDir.path());

        // Empty directory -> Unknown.
        QCOMPARE(checkWifiRfkillState(root.path()), RfkillState::Unknown);
        QVERIFY(rfkillWarningMessage(RfkillState::Unknown).isEmpty());

        // Bluetooth blocked + WLAN unblocked -> Unblocked.
        writeRfkillEntry(root, QStringLiteral("rfkill0"), QStringLiteral("bluetooth"), 1, 1);
        writeRfkillEntry(root, QStringLiteral("rfkill1"), QStringLiteral("wlan"), 0, 0);
        QCOMPARE(checkWifiRfkillState(root.path()), RfkillState::Unblocked);
        QVERIFY(rfkillWarningMessage(RfkillState::Unblocked).isEmpty());

        // Soft-blocked WLAN only.
        QTemporaryDir softDir;
        QVERIFY(softDir.isValid());
        writeRfkillEntry(QDir(softDir.path()), QStringLiteral("rfkill0"), QStringLiteral("wlan"), 1,
                         0);
        QCOMPARE(checkWifiRfkillState(softDir.path()), RfkillState::SoftBlocked);
        QVERIFY(!rfkillWarningMessage(RfkillState::SoftBlocked).isEmpty());

        // Hard-blocked WLAN only.
        QTemporaryDir hardDir;
        QVERIFY(hardDir.isValid());
        writeRfkillEntry(QDir(hardDir.path()), QStringLiteral("rfkill0"), QStringLiteral("wlan"), 0,
                         1);
        QCOMPARE(checkWifiRfkillState(hardDir.path()), RfkillState::HardBlocked);
        QVERIFY(!rfkillWarningMessage(RfkillState::HardBlocked).isEmpty());
    }

    void filteredCsvJsonAndReplayExports() {
        const QString fixturePath = QDir(QString::fromUtf8(LINSSID_NG_TEST_FIXTURES_DIR))
                                        .filePath(QStringLiteral("sample_triband_session.json"));

        MainWindow window(nullptr, false);
        QString error;
        QVERIFY2(window.loadReplayFile(fixturePath, &error), qPrintable(error));
        QCOMPARE(window.recordedSnapshotCount(), static_cast<std::size_t>(1));

        // Capture 2 more replay frames -> 3 recorded snapshots.
        QAction* scanOnceAction = nullptr;
        for (QAction* act : window.findChildren<QAction*>()) {
            if (act->text() == QLatin1String("Scan Once")) {
                scanOnceAction = act;
                break;
            }
        }
        QVERIFY(scanOnceAction != nullptr);
        scanOnceAction->trigger();
        QCOMPARE(window.recordedSnapshotCount(), static_cast<std::size_t>(2));
        scanOnceAction->trigger();
        QCOMPARE(window.recordedSnapshotCount(), static_cast<std::size_t>(3));

        QTemporaryDir outDir;
        QVERIFY(outDir.isValid());

        // Filter to 6 GHz only -> 3 APs.
        FilterCriteria sixG;
        sixG.show24GHz = false;
        sixG.show5GHz = false;
        sixG.show6GHz = true;
        window.filterBar()->setCriteria(sixG);

        const QString csvPath = outDir.filePath(QStringLiteral("filtered.csv"));
        QVERIFY2(window.exportFilteredCsvToFile(csvPath, &error), qPrintable(error));
        QFile csvFile(csvPath);
        QVERIFY(csvFile.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString csvText = QString::fromUtf8(csvFile.readAll());
        const QStringList csvLines = csvText.split(u'\n', Qt::SkipEmptyParts);
        QCOMPARE(csvLines.size(), 4); // header + 3 6 GHz APs
        QVERIFY(csvText.contains(QStringLiteral("Core-6E")));
        QVERIFY(csvText.contains(QStringLiteral("TriBand-WiFi7")));
        QVERIFY(csvText.contains(QStringLiteral("Guest-6G-OWE")));
        QVERIFY(!csvText.contains(QStringLiteral("Cafe-WiFi")));

        // Anonymized filtered JSON snapshot.
        const QString jsonPath = outDir.filePath(QStringLiteral("snapshot_anon.json"));
        QVERIFY2(window.exportSnapshotJsonToFile(jsonPath, true, &error), qPrintable(error));
        QFile jsonFile(jsonPath);
        QVERIFY(jsonFile.open(QIODevice::ReadOnly));
        const QJsonDocument snapDoc = QJsonDocument::fromJson(jsonFile.readAll());
        auto parsedSnap = snapshotFromJson(snapDoc.object(), &OuiDatabase::instance(), &error);
        QVERIFY2(parsedSnap.has_value(), qPrintable(error));
        QCOMPARE(parsedSnap->accessPoints.size(), static_cast<std::size_t>(3));

        bool foundAnonCisco = false;
        for (const AccessPoint& ap : parsedSnap->accessPoints) {
            if (ap.ssid == QLatin1String("Core-6E")) {
                foundAnonCisco = ap.bssid.startsWith(QLatin1String("E8:0A:B9:")) &&
                                 ap.bssid != QLatin1String("E8:0A:B9:01:02:03");
            }
        }
        QVERIFY(foundAnonCisco);

        // Anonymized full replay session round-trip.
        const QString sessionPath = outDir.filePath(QStringLiteral("session_anon.json"));
        QVERIFY2(window.saveReplaySessionToFile(sessionPath, true, &error), qPrintable(error));
        ReplayBackend replayCheck(&OuiDatabase::instance());
        QVERIFY2(replayCheck.loadFromFile(sessionPath, &error), qPrintable(error));
        QCOMPARE(replayCheck.snapshotCount(), static_cast<std::size_t>(3));
    }

    void noticeBannerAndThemeRefresh() {
        NoticeBanner banner;
        QVERIFY(banner.isHidden());

        bool actionRan = false;
        banner.showNotice(NoticeSeverity::Warning, QStringLiteral("Test warning"),
                          QStringLiteral("Fix It"), [&actionRan]() { actionRan = true; });
        QVERIFY(!banner.isHidden());
        QCOMPARE(banner.severity(), NoticeSeverity::Warning);
        QCOMPARE(banner.message(), QStringLiteral("Test warning"));
        QVERIFY(!banner.actionButton()->isHidden());

        banner.actionButton()->click();
        QVERIFY(actionRan);

        applyTheme(AppTheme::Dark);
        banner.refreshTheme();
        applyTheme(AppTheme::Light);
        banner.refreshTheme();
        applyTheme(AppTheme::System);

        banner.dismiss();
        QVERIFY(banner.isHidden());
    }
};

QTEST_MAIN(TestExportAndPolish)
#include "test_export_and_polish.moc"
