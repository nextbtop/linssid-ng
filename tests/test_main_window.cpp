// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/MainWindow.hpp"
#include "ui/ScanToggleButton.hpp"
#include "ui/UiIcons.hpp"

#include <QPixmap>
#include <QSplitter>
#include <QTabWidget>
#include <QTest>

class TestMainWindow : public QObject {
    Q_OBJECT

  private slots:
    void shellHasExpectedStructureAndTabs() {
        linssid_ng::MainWindow window(nullptr, false);

        QCOMPARE(window.windowTitle(), QStringLiteral("LinSSID-NG"));
        QVERIFY(!linssid_ng::makeAppIcon().isNull());
        QVERIFY(window.mainSplitter() != nullptr);
        QVERIFY(window.graphTabs() != nullptr);
        QCOMPARE(window.graphTabs()->count(), 4);

        QCOMPARE(window.graphTabs()->tabText(0), QStringLiteral("2.4 GHz"));
        QCOMPARE(window.graphTabs()->tabText(1), QStringLiteral("5 GHz"));
        QCOMPARE(window.graphTabs()->tabText(2), QStringLiteral("6 GHz"));
        QCOMPARE(window.graphTabs()->tabText(3), QStringLiteral("Signal over Time"));
    }

    void scanToggleButtonTransitionsAndRendersCleanly() {
        linssid_ng::ScanToggleButton button;
        QVERIFY(!button.isChecked());
        QCOMPARE(button.text(), QStringLiteral("Start"));
        QVERIFY(!button.grab().isNull());

        button.setChecked(true);
        QVERIFY(button.isChecked());
        QCOMPARE(button.text(), QStringLiteral("Stop"));
        QVERIFY(!button.grab().isNull());

        button.setEnabled(false);
        QVERIFY(!button.grab().isNull());

        linssid_ng::MainWindow window(nullptr, false);
        QVERIFY(window.scanToggleButton() != nullptr);
        QCOMPARE(window.scanToggleButton()->text(), QStringLiteral("Start"));
    }
};

QTEST_MAIN(TestMainWindow)
#include "test_main_window.moc"
