// SPDX-License-Identifier: GPL-3.0-or-later
#include "backend/ReplayBackend.hpp"
#include "core/export/SnapshotSerializer.hpp"
#include "core/oui/OuiDatabase.hpp"

#include <QDir>
#include <QElapsedTimer>
#include <QSignalSpy>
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

const AccessPoint* findByBssid(const ScanSnapshot& snapshot, const QString& bssid) {
    for (const AccessPoint& ap : snapshot.accessPoints) {
        if (ap.bssid == bssid) {
            return &ap;
        }
    }
    return nullptr;
}

} // namespace

class TestReplayAndExport : public QObject {
    Q_OBJECT

  private slots:
    void loadsFixtureAndDecodesTriBandAps() {
        const QString fixturePath = QDir(QString::fromUtf8(LINSSID_NG_TEST_FIXTURES_DIR))
                                        .filePath(QStringLiteral("sample_triband_session.json"));

        ReplayBackend backend(&OuiDatabase::instance());
        QString error;
        QVERIFY2(backend.loadFromFile(fixturePath, &error), qPrintable(error));
        QCOMPARE(backend.snapshotCount(), static_cast<std::size_t>(3));
        QCOMPARE(backend.listInterfaces().size(), static_cast<std::size_t>(1));

        QSignalSpy spy(&backend, &IScanBackend::snapshotReady);
        backend.triggerSingleScan(QStringLiteral("replay0"));
        QCOMPARE(spy.count(), 1);

        const auto snap = qvariant_cast<ScanSnapshot>(spy.at(0).at(0));
        QCOMPARE(snap.accessPoints.size(), static_cast<std::size_t>(8));

        const AccessPoint* wifi4 = findByBssid(snap, QStringLiteral("E8:0A:B9:11:22:33"));
        QVERIFY(wifi4 != nullptr);
        QCOMPARE(wifi4->standard, WifiStandard::Wifi4_80211n);
        QVERIFY(wifi4->vendor.contains(QStringLiteral("Cisco")));
        QCOMPARE(wifi4->security.summary(), QStringLiteral("WPA2-PSK"));

        const AccessPoint* mesh2g = findByBssid(snap, QStringLiteral("28:6F:B9:44:55:66"));
        QVERIFY(mesh2g != nullptr);
        QCOMPARE(mesh2g->standard, WifiStandard::Wifi6_80211ax);
        QCOMPARE(mesh2g->channelWidth, ChannelWidth::Width40MHz);
        QCOMPARE(mesh2g->security.summary(), QStringLiteral("WPA2/WPA3"));
        QVERIFY(mesh2g->bssLoad.present);
        QCOMPARE(mesh2g->bssLoad.stationCount, static_cast<std::uint16_t>(12));
        QVERIFY(mesh2g->connected);

        const AccessPoint* hidden = findByBssid(snap, QStringLiteral("20:F8:3B:77:88:99"));
        QVERIFY(hidden != nullptr);
        QVERIFY(hidden->isHidden);
        QCOMPARE(hidden->standard, WifiStandard::Wifi3_80211g);
        QCOMPARE(hidden->security.summary(), QStringLiteral("Open"));

        const AccessPoint* vht5g = findByBssid(snap, QStringLiteral("E8:0A:B9:AA:BB:CC"));
        QVERIFY(vht5g != nullptr);
        QCOMPARE(vht5g->ssid, QStringLiteral("Lab \"Alpha\", 5G"));
        QCOMPARE(vht5g->standard, WifiStandard::Wifi5_80211ac);
        QCOMPARE(vht5g->channelWidth, ChannelWidth::Width80MHz);
        QCOMPARE(vht5g->security.summary(), QStringLiteral("WPA2-Enterprise"));

        const AccessPoint* dfs = findByBssid(snap, QStringLiteral("28:6F:B9:DD:EE:FF"));
        QVERIFY(dfs != nullptr);
        QVERIFY(dfs->isDfs);
        QCOMPARE(dfs->standard, WifiStandard::Wifi6_80211ax);
        QCOMPARE(dfs->channelWidth, ChannelWidth::Width160MHz);
        QCOMPARE(dfs->security.summary(), QStringLiteral("WPA3-SAE"));
        QVERIFY(dfs->security.pmfRequired);

        const AccessPoint* wifi6e = findByBssid(snap, QStringLiteral("E8:0A:B9:01:02:03"));
        QVERIFY(wifi6e != nullptr);
        QCOMPARE(wifi6e->band, WifiBand::Band6GHz);
        QCOMPARE(wifi6e->standard, WifiStandard::Wifi6E_80211ax);
        QCOMPARE(wifi6e->channelWidth, ChannelWidth::Width160MHz);
        QCOMPARE(wifi6e->centerFreq1MHz, 6185);
        QVERIFY(wifi6e->isPsc);
        QVERIFY(wifi6e->security.saeH2e);
        QCOMPARE(wifi6e->countryCode, QStringLiteral("FR"));

        const AccessPoint* wifi7 = findByBssid(snap, QStringLiteral("02:AA:BB:CC:DD:EE"));
        QVERIFY(wifi7 != nullptr);
        QCOMPARE(wifi7->standard, WifiStandard::Wifi7_80211be);
        QCOMPARE(wifi7->channelWidth, ChannelWidth::Width320MHz);
        QCOMPARE(wifi7->centerFreq1MHz, 6105);
        QVERIFY(wifi7->locallyAdministeredMac);
        QVERIFY(wifi7->security.hasOweTransition);
        QCOMPARE(wifi7->bssLoad.stationCount, static_cast<std::uint16_t>(23));

        const AccessPoint* owe = findByBssid(snap, QStringLiteral("28:6F:B9:04:05:06"));
        QVERIFY(owe != nullptr);
        QCOMPARE(owe->standard, WifiStandard::Wifi6E_80211ax);
        QCOMPARE(owe->channelWidth, ChannelWidth::Width80MHz);
        QCOMPARE(owe->security.summary(), QStringLiteral("OWE"));
    }

    void timerPlaybackAndLoopStop() {
        const QString fixturePath = QDir(QString::fromUtf8(LINSSID_NG_TEST_FIXTURES_DIR))
                                        .filePath(QStringLiteral("sample_triband_session.json"));

        ReplayBackend backend;
        QVERIFY(backend.loadFromFile(fixturePath));
        backend.setLoop(false);

        QSignalSpy readySpy(&backend, &IScanBackend::snapshotReady);
        QSignalSpy runningSpy(&backend, &IScanBackend::runningChanged);
        backend.start(QStringLiteral("replay0"), 15);
        QVERIFY(backend.isRunning());
        QVERIFY(waitForSpyCount(readySpy, 3, 1000));
        QCOMPARE(readySpy.count(), 3);
        QVERIFY(!backend.isRunning());
        QCOMPARE(runningSpy.count(), 2);
    }

    void jsonRoundTripAnonymizationAndCsv() {
        const QString fixturePath = QDir(QString::fromUtf8(LINSSID_NG_TEST_FIXTURES_DIR))
                                        .filePath(QStringLiteral("sample_triband_session.json"));

        QFile file(fixturePath);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QJsonDocument originalDoc = QJsonDocument::fromJson(file.readAll());
        auto parsed = sessionFromJson(originalDoc, &OuiDatabase::instance());
        QVERIFY(parsed.has_value());

        const QJsonDocument anonymizedDoc = sessionToJson(*parsed, true);
        auto anonParsed = sessionFromJson(anonymizedDoc, &OuiDatabase::instance());
        QVERIFY(anonParsed.has_value());
        QCOMPARE(anonParsed->size(), static_cast<std::size_t>(3));

        // Same AP keeps the same anonymized BSSID across snapshots and preserves OUI prefix.
        const QString b0 = (*anonParsed)[0].accessPoints[0].bssid;
        const QString b1 = (*anonParsed)[1].accessPoints[0].bssid;
        QCOMPARE(b0, b1);
        QVERIFY(b0.startsWith(QStringLiteral("E8:0A:B9:")));
        QVERIFY(b0 != (*parsed)[0].accessPoints[0].bssid);

        // RFC 4180 CSV escaping check for SSID containing comma and quotes.
        const QString csv = snapshotToCsv((*parsed)[0]);
        QVERIFY(csv.startsWith(QStringLiteral("SSID,BSSID,Vendor,Router_Model,Router_Name,")));
        QVERIFY(csv.contains(QStringLiteral("\"Lab \"\"Alpha\"\", 5G\"")));
        QVERIFY(csv.contains(QStringLiteral("<Hidden>")));
    }

    void routerModelFieldsRoundTripInJsonAndCsv() {
        ScanSnapshot snap;
        snap.timestampMs = 40000;
        snap.interfaceName = QStringLiteral("wlan0");
        snap.backendName = QStringLiteral("Test");

        AccessPoint ap;
        ap.bssid = QStringLiteral("E8:0A:B9:11:22:33");
        ap.ssid = QStringLiteral("LittleMarco");
        ap.frequencyMHz = 5180;
        ap.band = WifiBand::Band5GHz;
        ap.channel = 36;
        ap.routerModel = QStringLiteral("MR62X");
        ap.routerName = QStringLiteral("AX1500 Wi-Fi 6 Router");
        ap.wpsManufacturer = QStringLiteral("MERCUSYS");
        ap.wpsModelNumber = QStringLiteral("1.0");
        snap.accessPoints.push_back(ap);

        const QJsonObject json = snapshotToJson(snap);
        auto parsed = snapshotFromJson(json, &OuiDatabase::instance());
        QVERIFY(parsed.has_value());
        QCOMPARE(parsed->accessPoints.size(), static_cast<std::size_t>(1));
        const AccessPoint& out = parsed->accessPoints.front();
        QCOMPARE(out.routerModel, QStringLiteral("MR62X"));
        QCOMPARE(out.routerName, QStringLiteral("AX1500 Wi-Fi 6 Router"));
        QCOMPARE(out.wpsManufacturer, QStringLiteral("MERCUSYS"));
        QCOMPARE(out.wpsModelNumber, QStringLiteral("1.0"));

        const QString csv = snapshotToCsv(*parsed);
        QVERIFY(csv.contains(QStringLiteral("MR62X,AX1500 Wi-Fi 6 Router")));
    }
};

QTEST_MAIN(TestReplayAndExport)
#include "test_replay_and_export.moc"
