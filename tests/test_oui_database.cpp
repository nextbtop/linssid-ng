// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/oui/OuiDatabase.hpp"

#include <QTest>

using namespace linssid_ng;

class TestOuiDatabase : public QObject {
    Q_OBJECT

  private slots:
    void embeddedDatabaseLoadsAndResolvesRealVendors() {
        const OuiDatabase& db = OuiDatabase::instance();
        QVERIFY2(db.size() > 35000, "Embedded IEEE OUI database should contain >35k entries");

        QVERIFY(db.lookup(u"E8:0A:B9:11:22:33").contains(QStringLiteral("Cisco")));
        QVERIFY(db.lookup(u"28-6f-b9-44-55-66").contains(QStringLiteral("Nokia")));
        QVERIFY(db.lookup(u"20f8.3b77.8899").contains(QStringLiteral("Nabu Casa")));
        QVERIFY(db.lookup(u"02:AA:BB:CC:DD:EE").isEmpty());
    }

    void macNormalizationAndLocalAdminBit() {
        QCOMPARE(OuiDatabase::normalizeMac(u"e8-0a-b9-11-22-33"),
                 QStringLiteral("E8:0A:B9:11:22:33"));
        QCOMPARE(OuiDatabase::normalizeMac(u"e80a.b911.2233"), QStringLiteral("E8:0A:B9:11:22:33"));
        QCOMPARE(OuiDatabase::normalizeMac(u"e80ab9112233"), QStringLiteral("E8:0A:B9:11:22:33"));
        QVERIFY(OuiDatabase::normalizeMac(u"not-a-mac").isEmpty());
        QVERIFY(OuiDatabase::normalizeMac(u"E8:0A:B9:11:22").isEmpty());

        QVERIFY(OuiDatabase::isLocallyAdministered(u"02:11:22:33:44:55"));
        QVERIFY(OuiDatabase::isLocallyAdministered(u"DA:A1:19:00:00:01"));
        QVERIFY(!OuiDatabase::isLocallyAdministered(u"E8:0A:B9:11:22:33"));
        QVERIFY(!OuiDatabase::isLocallyAdministered(u"invalid"));
    }

    void parsesBothTsvAndIeeeFormats() {
        OuiDatabase tsvDb;
        QVERIFY(
            tsvDb.loadFromBytes("AABBCC\tAcme Wireless\n112233\tBeta Labs\nAABBCC\tAcme New\n"));
        QCOMPARE(tsvDb.size(), static_cast<std::size_t>(2));
        QCOMPARE(tsvDb.lookup(u"aa:bb:cc:de:ad:be"), QStringLiteral("Acme New"));
        QCOMPARE(tsvDb.lookup(u"11:22:33:44:55:66"), QStringLiteral("Beta Labs"));

        OuiDatabase ieeeDb;
        QVERIFY(ieeeDb.loadFromBytes("E8-0A-B9   (hex)\t\tCisco Systems, Inc\n"
                                     "E80AB9     (base 16)\t\tCisco Systems, Inc\n"
                                     "20F83B     (base 16)\t\tNabu Casa, Inc.\n"));
        QCOMPARE(ieeeDb.size(), static_cast<std::size_t>(2));
        QCOMPARE(ieeeDb.lookup(u"E8:0A:B9:00:00:01"), QStringLiteral("Cisco Systems, Inc"));
        QCOMPARE(ieeeDb.lookup(u"20:F8:3B:00:00:01"), QStringLiteral("Nabu Casa, Inc."));
    }
};

QTEST_MAIN(TestOuiDatabase)
#include "test_oui_database.moc"
