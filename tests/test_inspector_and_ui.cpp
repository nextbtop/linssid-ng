// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ApFilterProxyModel.hpp"
#include "ui/ApTableModel.hpp"
#include "ui/FilterBar.hpp"
#include "ui/InspectorDrawer.hpp"
#include "ui/MainWindow.hpp"

#include <QDir>
#include <QGroupBox>
#include <QItemSelectionModel>
#include <QLabel>
#include <QTableView>
#include <QTest>
#include <QTreeWidget>

using namespace linssid_ng;

class TestInspectorAndUi : public QObject {
    Q_OBJECT

  private slots:
    void replayFiltersSelectionAndInspectorStaySynchronized() {
        const QString fixturePath = QDir(QString::fromUtf8(LINSSID_NG_TEST_FIXTURES_DIR))
                                        .filePath(QStringLiteral("sample_triband_session.json"));

        MainWindow window(nullptr, false);
        QString error;
        QVERIFY2(window.loadReplayFile(fixturePath, &error), qPrintable(error));

        QCOMPARE(window.apTableModel()->rowCount(), 8);
        QCOMPARE(window.filterProxyModel()->rowCount(), 8);
        QVERIFY(window.summaryLabel()->text().contains(QStringLiteral("APs: 8/8")));

        // Default sort is Signal descending (-46 dBm HomeMesh-2G is strongest in snapshot 0).
        const double topSignal = window.filterProxyModel()
                                     ->index(0, static_cast<int>(ApColumn::Signal))
                                     .data(ApDataRole::SignalDbmRole)
                                     .toDouble();
        QCOMPARE(topSignal, -46.0);

        // Filter to 6 GHz only -> 3 APs.
        FilterCriteria sixG;
        sixG.show24GHz = false;
        sixG.show5GHz = false;
        sixG.show6GHz = true;
        window.filterBar()->setCriteria(sixG);
        QCOMPARE(window.filterProxyModel()->rowCount(), 3);
        QVERIFY(window.summaryLabel()->text().contains(QStringLiteral("APs: 3/8")));

        // Narrow to TriBand-WiFi7.
        sixG.searchText = QStringLiteral("TriBand");
        window.filterBar()->setCriteria(sixG);
        QCOMPARE(window.filterProxyModel()->rowCount(), 1);

        // Select row and open Inspector drawer.
        const QModelIndex row0 = window.filterProxyModel()->index(0, 0);
        window.apTableView()->selectionModel()->select(row0, QItemSelectionModel::ClearAndSelect |
                                                                 QItemSelectionModel::Rows);
        window.setInspectorVisible(true);
        QVERIFY(window.isInspectorVisible());

        InspectorDrawer* inspector = window.inspectorDrawer();
        QCOMPARE(inspector->ssidLabel()->text(), QStringLiteral("TriBand-WiFi7"));
        QCOMPARE(inspector->bssidLabel()->text(), QStringLiteral("02:AA:BB:CC:DD:EE"));
        QCOMPARE(inspector->standardValueLabel()->text(), QStringLiteral("Wi-Fi 7 (802.11be)"));
        QCOMPARE(inspector->channelWidthValueLabel()->text(), QStringLiteral("Ch 37 (320 MHz)"));
        QCOMPARE(inspector->stationsValueLabel()->text(), QStringLiteral("23"));
        QVERIFY(inspector->rawIeTree()->topLevelItemCount() > 0);

        bool foundEscapedRadioGroup = false;
        bool foundUnescapedRadioGroup = false;
        for (const QGroupBox* box : inspector->findChildren<QGroupBox*>()) {
            if (box->title() == QStringLiteral("Radio && PHY")) {
                foundEscapedRadioGroup = true;
            } else if (box->title() == QStringLiteral("Radio & PHY")) {
                foundUnescapedRadioGroup = true;
            }
        }
        QVERIFY(foundEscapedRadioGroup);
        QVERIFY(!foundUnescapedRadioGroup);

        // Column toggle hides/shows column cleanly.
        window.apTableView()->setColumnHidden(static_cast<int>(ApColumn::Vendor), true);
        QVERIFY(window.apTableView()->isColumnHidden(static_cast<int>(ApColumn::Vendor)));
    }
};

QTEST_MAIN(TestInspectorAndUi)
#include "test_inspector_and_ui.moc"
