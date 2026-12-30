// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/AppInfo.hpp"
#include "linssid_ng/Version.hpp"

#include <QTest>

class TestAppInfo : public QObject {
    Q_OBJECT

  private slots:
    void constantsMatchExpectedIdentity() {
        QCOMPARE(QString::fromLatin1(linssid_ng::kAppName), QStringLiteral("LinSSID-NG"));
        QCOMPARE(QString::fromLatin1(linssid_ng::kBinaryName), QStringLiteral("linssid-ng"));
    }

    void helpersReturnExpectedStrings() {
        QCOMPARE(linssid_ng::appDisplayTitle(), QStringLiteral("LinSSID-NG"));
        QCOMPARE(linssid_ng::appVersionString(), QString::fromLatin1(linssid_ng::kAppVersion));
        QCOMPARE(linssid_ng::appVersionString().count(u'.'), 2);

        const QString summary = linssid_ng::buildSummary();
        QVERIFY(summary.contains(QStringLiteral("LinSSID-NG")));
        QVERIFY(summary.contains(QStringLiteral("Qt ")));
    }
};

QTEST_MAIN(TestAppInfo)
#include "test_app_info.moc"
