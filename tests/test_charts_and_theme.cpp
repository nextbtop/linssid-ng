// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ApTableModel.hpp"
#include "ui/InspectorDrawer.hpp"
#include "ui/MainWindow.hpp"
#include "ui/ThemeManager.hpp"
#include "ui/charts/ChannelGraphWidget.hpp"
#include "ui/charts/TimeGraphWidget.hpp"

#include <QDir>
#include <QLabel>
#include <QPixmap>
#include <QTest>

using namespace linssid_ng;

class TestChartsAndTheme : public QObject {
    Q_OBJECT

  private slots:
    void chartsRenderZoomHitTestSyncAndSwitchThemes() {
        const QString fixturePath = QDir(QString::fromUtf8(LINSSID_NG_TEST_FIXTURES_DIR))
                                        .filePath(QStringLiteral("sample_triband_session.json"));

        MainWindow window(nullptr, false);
        window.resize(1280, 820);

        QString error;
        QVERIFY2(window.loadReplayFile(fixturePath, &error), qPrintable(error));

        ChannelGraphWidget* g24 = window.channelGraph(WifiBand::Band24GHz);
        ChannelGraphWidget* g5 = window.channelGraph(WifiBand::Band5GHz);
        ChannelGraphWidget* g6 = window.channelGraph(WifiBand::Band6GHz);
        TimeGraphWidget* gTime = window.timeGraph();
        QVERIFY(g24 != nullptr);
        QVERIFY(g5 != nullptr);
        QVERIFY(g6 != nullptr);
        QVERIFY(gTime != nullptr);

        QCOMPARE(g24->plottedCount(), 3);
        QCOMPARE(g5->plottedCount(), 2);
        QCOMPARE(g6->plottedCount(), 3);
        QCOMPARE(gTime->plottedCount(), 8);

        // Render all 3 spectrum graphs offscreen.
        g24->resize(900, 320);
        g5->resize(900, 320);
        g6->resize(900, 320);
        QVERIFY(!g24->grab().isNull());
        QVERIFY(!g5->grab().isNull());
        QVERIFY(!g6->grab().isNull());

        // Zoom in & reset zoom on 6 GHz chart.
        const double origMin = g6->viewMinMHz();
        const double origMax = g6->viewMaxMHz();
        QCOMPARE(origMin, 5925.0);
        QCOMPARE(origMax, 7125.0);

        g6->zoomBy(0.5, 6135.0);
        QVERIFY((g6->viewMaxMHz() - g6->viewMinMHz()) < (origMax - origMin));
        g6->resetZoom();
        QCOMPARE(g6->viewMinMHz(), 5925.0);
        QCOMPARE(g6->viewMaxMHz(), 7125.0);

        // Hit-test TriBand-WiFi7 on 6 GHz (center 6105 MHz, -54 dBm; plot rect margins: L=54, R=18,
        // T=26, B=38).
        QVERIFY(!g6->grab().isNull());
        const double plotW = 900.0 - 54.0 - 18.0;
        const double plotH = 320.0 - 26.0 - 38.0;
        const double x6020 = 54.0 + ((6020.0 - 5925.0) / (7125.0 - 5925.0)) * plotW;
        const double yMinus70 = 26.0 + ((-20.0 - (-70.0)) / 80.0) * plotH;
        const QString hit = g6->bssidAtPoint(QPointF(x6020, yMinus70));
        QCOMPARE(hit, QStringLiteral("02:AA:BB:CC:DD:EE"));

        // Bidirectional sync: emitting accessPointClicked updates InspectorDrawer.
        emit g6->accessPointClicked(hit);
        QCOMPARE(window.inspectorDrawer()->ssidLabel()->text(), QStringLiteral("TriBand-WiFi7"));
        QCOMPARE(gTime->selectedBssid(), hit);

        // Ingest 2 more snapshots so TimeGraphWidget renders multi-point curves.
        QVERIFY(window.apTableModel()->findByBssid(hit) != nullptr);
        ScanSnapshot extra = {};
        extra.timestampMs = 1767090006000;
        AccessPoint ap = window.apTableModel()->findByBssid(hit)->ap;
        ap.signalDbm = -58.0;
        extra.accessPoints.push_back(ap);
        window.apTableModel()->ingestSnapshot(extra);

        gTime->resize(900, 320);
        gTime->setTimeWindowSeconds(120);
        QVERIFY(!gTime->grab().isNull());
        gTime->setTimeWindowSeconds(300);
        gTime->setShowLabels(false);
        QVERIFY(!gTime->grab().isNull());
        gTime->setTimeWindowSeconds(900);
        gTime->setShowLabels(true);
        QVERIFY(!gTime->grab().isNull());

        // Unchecking Plot reduces plottedCount().
        window.apTableModel()->setPlotEnabledForBssids({hit}, false);
        QCOMPARE(g6->plottedCount(), 2);
        QCOMPARE(gTime->plottedCount(), 7);

        // Verify ThemeManager round-trip across Dark -> Light -> System.
        applyTheme(AppTheme::Dark);
        QCOMPARE(currentTheme(), AppTheme::Dark);
        QVERIFY(!g6->grab().isNull());
        QVERIFY(!gTime->grab().isNull());

        applyTheme(AppTheme::Light);
        QCOMPARE(currentTheme(), AppTheme::Light);
        QVERIFY(!g6->grab().isNull());

        applyTheme(AppTheme::System);
        QCOMPARE(currentTheme(), AppTheme::System);
    }
};

QTEST_MAIN(TestChartsAndTheme)
#include "test_charts_and_theme.moc"
