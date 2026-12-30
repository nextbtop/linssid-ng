// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ApFilterProxyModel.hpp"
#include "ui/ApTableModel.hpp"

#include <QTest>

using namespace linssid_ng;

namespace {

AccessPoint makeAp(int index, WifiBand band, int channel, double signalDbm, bool wpa3,
                   bool enterprise, bool open) {
    AccessPoint ap;
    ap.bssid = QStringLiteral("E8:0A:B9:00:00:%1").arg(index, 2, 16, QLatin1Char('0')).toUpper();
    ap.ssid = QStringLiteral("Net-%1").arg(index);
    ap.band = band;
    ap.channel = channel;
    ap.frequencyMHz = channelToFrequency(band, channel);
    ap.centerFreq1MHz = ap.frequencyMHz;
    ap.channelWidth = ChannelWidth::Width20MHz;
    ap.standard =
        (band == WifiBand::Band6GHz) ? WifiStandard::Wifi6E_80211ax : WifiStandard::Wifi6_80211ax;
    ap.signalDbm = signalDbm;
    ap.vendor = QStringLiteral("Cisco");
    if (!open) {
        if (wpa3) {
            ap.security.hasWpa3 = true;
        } else {
            ap.security.hasWpa2 = true;
        }
        ap.security.hasEnterprise = enterprise;
    }
    return ap;
}

} // namespace

class TestApTableModel : public QObject {
    Q_OBJECT

  private slots:
    void ingestsInPlaceAndTracksHistoryAndStaleness() {
        ApTableModel model;

        ScanSnapshot snap1;
        snap1.timestampMs = 10000;
        for (int i = 0; i < 120; ++i) {
            const WifiBand band = (i % 3 == 0)
                                      ? WifiBand::Band24GHz
                                      : ((i % 3 == 1) ? WifiBand::Band5GHz : WifiBand::Band6GHz);
            const int ch =
                (band == WifiBand::Band24GHz) ? 6 : (band == WifiBand::Band5GHz ? 36 : 37);
            snap1.accessPoints.push_back(makeAp(i, band, ch, -40.0 - static_cast<double>(i % 45),
                                                (i % 5 == 0), (i % 7 == 0), (i % 11 == 0)));
        }

        model.ingestSnapshot(snap1);
        QCOMPARE(model.rowCount(), 120);

        const QString firstBssid = model.entryAt(0)->ap.bssid;
        QVERIFY(model.setData(model.index(0, static_cast<int>(ApColumn::Plot)), Qt::Unchecked,
                              Qt::CheckStateRole));
        QVERIFY(!model.findByBssid(firstBssid)->plotEnabled);

        // Second snapshot omits AP 1 and updates AP 0 signal.
        ScanSnapshot snap2;
        snap2.timestampMs = 12000;
        snap2.accessPoints.push_back(makeAp(0, WifiBand::Band24GHz, 6, -35.0, true, true, false));
        model.ingestSnapshot(snap2);
        QCOMPARE(model.rowCount(), 120);

        const TrackedAccessPoint* ap0 = model.findByBssid(firstBssid);
        QVERIFY(ap0 != nullptr);
        QVERIFY(!ap0->plotEnabled);
        QCOMPARE(ap0->history.size(), static_cast<std::size_t>(2));
        QCOMPARE(ap0->minSignalDbm, -40.0);
        QCOMPARE(ap0->maxSignalDbm, -35.0);
        QVERIFY(!model.findByBssid(QStringLiteral("E8:0A:B9:00:00:01"))->stale);

        // Third snapshot also omits AP 1 -> now stale after 2 missed scans.
        ScanSnapshot snap3;
        snap3.timestampMs = 14000;
        snap3.accessPoints.push_back(makeAp(0, WifiBand::Band24GHz, 6, -50.0, true, true, false));
        model.ingestSnapshot(snap3);
        QVERIFY(model.findByBssid(QStringLiteral("E8:0A:B9:00:00:01"))->stale);

        // Re-appearing clears stale flag.
        ScanSnapshot snap4;
        snap4.timestampMs = 16000;
        snap4.accessPoints.push_back(makeAp(1, WifiBand::Band5GHz, 36, -60.0, false, false, false));
        model.ingestSnapshot(snap4);
        QVERIFY(!model.findByBssid(QStringLiteral("E8:0A:B9:00:00:01"))->stale);
    }

    void filteringAndNumericSortingWork() {
        ApTableModel model;
        ScanSnapshot snap;
        snap.timestampMs = 20000;
        snap.accessPoints.push_back(makeAp(1, WifiBand::Band24GHz, 1, -72.0, false, false, true));
        snap.accessPoints.push_back(makeAp(2, WifiBand::Band24GHz, 6, -48.0, false, false, false));
        snap.accessPoints.push_back(makeAp(3, WifiBand::Band5GHz, 36, -55.0, false, true, false));
        snap.accessPoints.push_back(makeAp(4, WifiBand::Band5GHz, 44, -66.0, true, false, false));
        snap.accessPoints.push_back(makeAp(5, WifiBand::Band6GHz, 37, -50.0, true, false, false));
        model.ingestSnapshot(snap);

        const SummaryStats stats = model.summaryStats();
        QCOMPARE(stats.total, 5);
        QCOMPARE(stats.open, 1);
        QCOMPARE(stats.band24, 2);
        QCOMPARE(stats.band5, 2);
        QCOMPARE(stats.band6, 1);

        ApFilterProxyModel proxy;
        proxy.setSourceModel(&model);
        proxy.sort(static_cast<int>(ApColumn::Signal), Qt::DescendingOrder);
        QCOMPARE(proxy.index(0, static_cast<int>(ApColumn::Signal))
                     .data(ApDataRole::SignalDbmRole)
                     .toDouble(),
                 -48.0);

        FilterCriteria c;
        c.show24GHz = false;
        c.show5GHz = true;
        c.show6GHz = false;
        proxy.setCriteria(c);
        QCOMPARE(proxy.rowCount(), 2);

        c = FilterCriteria{};
        c.security = SecurityFilter::Open;
        proxy.setCriteria(c);
        QCOMPARE(proxy.rowCount(), 1);

        c = FilterCriteria{};
        c.security = SecurityFilter::Wpa3OrOwe;
        proxy.setCriteria(c);
        QCOMPARE(proxy.rowCount(), 2);

        c = FilterCriteria{};
        c.security = SecurityFilter::Enterprise;
        proxy.setCriteria(c);
        QCOMPARE(proxy.rowCount(), 1);

        c = FilterCriteria{};
        c.channelSpec = QStringLiteral("1, 36-44");
        proxy.setCriteria(c);
        QCOMPARE(proxy.rowCount(), 4);

        c = FilterCriteria{};
        c.searchText = QStringLiteral("Net-5");
        proxy.setCriteria(c);
        QCOMPARE(proxy.rowCount(), 1);
    }

    void routerModelAndNameColumnsAndSearchWork() {
        ApTableModel model;
        ScanSnapshot snap;
        snap.timestampMs = 30000;

        AccessPoint withModel = makeAp(1, WifiBand::Band5GHz, 36, -50.0, true, false, false);
        withModel.routerModel = QStringLiteral("MR62X");
        withModel.routerName = QStringLiteral("AX1500 Wi-Fi 6 Router");
        withModel.wpsManufacturer = QStringLiteral("MERCUSYS");
        withModel.wpsModelNumber = QStringLiteral("1.0");
        snap.accessPoints.push_back(withModel);

        AccessPoint withoutModel = makeAp(2, WifiBand::Band24GHz, 6, -60.0, false, false, false);
        snap.accessPoints.push_back(withoutModel);

        model.ingestSnapshot(snap);

        QCOMPARE(model.data(model.index(0, static_cast<int>(ApColumn::RouterModel))).toString(),
                 QStringLiteral("MR62X"));
        QCOMPARE(model.data(model.index(0, static_cast<int>(ApColumn::RouterName))).toString(),
                 QStringLiteral("AX1500 Wi-Fi 6 Router"));
        QCOMPARE(model.data(model.index(1, static_cast<int>(ApColumn::RouterModel))).toString(),
                 QStringLiteral("-"));
        QCOMPARE(model.data(model.index(1, static_cast<int>(ApColumn::RouterName))).toString(),
                 QStringLiteral("-"));

        const QString tip =
            model.data(model.index(0, static_cast<int>(ApColumn::RouterModel)), Qt::ToolTipRole)
                .toString();
        QVERIFY(tip.contains(QStringLiteral("MR62X")));
        QVERIFY(tip.contains(QStringLiteral("MERCUSYS")));

        ApFilterProxyModel proxy;
        proxy.setSourceModel(&model);

        FilterCriteria byModel;
        byModel.searchText = QStringLiteral("mr62x");
        proxy.setCriteria(byModel);
        QCOMPARE(proxy.rowCount(), 1);

        FilterCriteria byName;
        byName.searchText = QStringLiteral("AX1500");
        proxy.setCriteria(byName);
        QCOMPARE(proxy.rowCount(), 1);
    }
};

QTEST_MAIN(TestApTableModel)
#include "test_ap_table_model.moc"
