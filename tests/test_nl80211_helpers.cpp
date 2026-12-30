// SPDX-License-Identifier: GPL-3.0-or-later
#include "backend/HybridScanBackend.hpp"
#include "backend/Nl80211Reader.hpp"
#include "core/parser/IeParser.hpp"

#include <QSignalSpy>
#include <QTest>
#include <array>

using namespace linssid_ng;

namespace {

QByteArray makeIe(std::uint8_t id, const QByteArray& payload) {
    QByteArray out;
    out.append(static_cast<char>(id));
    out.append(static_cast<char>(payload.size()));
    out.append(payload);
    return out;
}

QByteArray makeExtIe(std::uint8_t extId, const QByteArray& payload) {
    QByteArray body;
    body.append(static_cast<char>(extId));
    body.append(payload);
    return makeIe(255U, body);
}

} // namespace

class TestNl80211Helpers : public QObject {
    Q_OBJECT

  private slots:
    void formatMacHandlesValidAndInvalidInputs() {
        const std::array<std::uint8_t, 6> mac = {0xE8, 0x0A, 0xB9, 0x01, 0x0F, 0xFF};
        QCOMPARE(Nl80211Reader::formatMacBytes(mac.data(), mac.size()),
                 QStringLiteral("E8:0A:B9:01:0F:FF"));
        QVERIFY(Nl80211Reader::formatMacBytes(nullptr, 6U).isEmpty());
        QVERIFY(Nl80211Reader::formatMacBytes(mac.data(), 5U).isEmpty());
    }

    void mergeIeBlobsCombinesProbeAndBeaconProperly() {
        const QByteArray probe = makeIe(0U, "ProbeSSID") + makeExtIe(35U, QByteArray(21, '\0')) +
                                 makeIe(221U, QByteArray::fromHex("0050f2040000")); // WPS

        const QByteArray beacon =
            makeIe(0U, "BeaconShouldNotOverride") + makeIe(7U, QByteArray("FR \x01\x0d\x14", 6)) +
            makeIe(11U, QByteArray::fromHex("0500331000")) +       // BSS Load (5 stations)
            makeExtIe(35U, QByteArray(21, '\x01')) +               // Duplicate ext 35 ignored
            makeExtIe(36U, QByteArray(6, '\0')) +                  // Distinct ext 36 appended
            makeIe(221U, QByteArray::fromHex("506f9a1c02112233")); // Distinct vendor IE appended

        const QByteArray merged = Nl80211Reader::mergeIeBlobs(probe, beacon);
        RawBssInput input;
        input.bssid = QStringLiteral("E8:0A:B9:11:22:33");
        input.frequencyMHz = 5180;
        input.rawIes = merged;

        const AccessPoint ap = parseBss(input);
        QCOMPARE(ap.ssid, QStringLiteral("ProbeSSID"));
        QCOMPARE(ap.countryCode, QStringLiteral("FR"));
        QVERIFY(ap.bssLoad.present);
        QCOMPARE(ap.bssLoad.stationCount, static_cast<std::uint16_t>(5));
        QVERIFY(ap.security.hasWps);
        QVERIFY(ap.security.hasOweTransition);
        QCOMPARE(ap.standard, WifiStandard::Wifi6_80211ax);
    }

    void mergeIeBlobsHandlesMalformedInputSafely() {
        const QByteArray probe = QByteArray::fromHex("00036162630b0901"); // truncated tail
        const QByteArray beacon = QByteArray::fromHex("0706465220010d14ff01");
        const QByteArray merged = Nl80211Reader::mergeIeBlobs(probe, beacon);
        QVERIFY(!merged.isEmpty());
        QCOMPARE(Nl80211Reader::mergeIeBlobs(probe, {}), probe);
        QCOMPARE(Nl80211Reader::mergeIeBlobs({}, beacon), beacon);
    }

    void hybridBackendDegradesGracefullyWithoutInterface() {
        HybridScanBackend backend;
        backend.setTriggerMode(ScanTriggerMode::PassiveOnly);
        QCOMPARE(backend.triggerMode(), ScanTriggerMode::PassiveOnly);
        QCOMPARE(backend.backendName(), QStringLiteral("nl80211 (Passive)"));
        QVERIFY(!backend.isRunning());

        QSignalSpy errSpy(&backend, &IScanBackend::errorOccurred);
        backend.start(QStringLiteral("definitely_nonexistent_wlan99"), 2000);
        QCOMPARE(errSpy.count(), 1);
        QVERIFY(!backend.isRunning());
    }
};

QTEST_MAIN(TestNl80211Helpers)
#include "test_nl80211_helpers.moc"
