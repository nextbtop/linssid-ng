// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/oui/OuiDatabase.hpp"
#include "core/parser/IeParser.hpp"

#include <QTest>
#include <cstdint>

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

void appendLe16(QByteArray& buf, std::uint16_t value) {
    buf.append(static_cast<char>(value & 0xFFU));
    buf.append(static_cast<char>((value >> 8U) & 0xFFU));
}

void appendBe16(QByteArray& buf, std::uint16_t value) {
    buf.append(static_cast<char>((value >> 8U) & 0xFFU));
    buf.append(static_cast<char>(value & 0xFFU));
}

void appendWpsTlv(QByteArray& buf, std::uint16_t type, const QByteArray& value) {
    appendBe16(buf, type);
    appendBe16(buf, static_cast<std::uint16_t>(value.size()));
    buf.append(value);
}

QByteArray makeWpsVendorIe(const QByteArray& tlvs) {
    QByteArray payload = QByteArray::fromHex("0050f204");
    payload.append(tlvs);
    return makeIe(221U, payload);
}

QByteArray makeRsn(std::uint8_t group, const QList<std::uint8_t>& pairwise,
                   const QList<std::uint8_t>& akms, std::uint16_t caps) {
    const QByteArray oui = QByteArray::fromHex("000fac");
    QByteArray body;
    appendLe16(body, 1U);
    body.append(oui);
    body.append(static_cast<char>(group));
    appendLe16(body, static_cast<std::uint16_t>(pairwise.size()));
    for (std::uint8_t p : pairwise) {
        body.append(oui);
        body.append(static_cast<char>(p));
    }
    appendLe16(body, static_cast<std::uint16_t>(akms.size()));
    for (std::uint8_t a : akms) {
        body.append(oui);
        body.append(static_cast<char>(a));
    }
    appendLe16(body, caps);
    return makeIe(48U, body);
}

QByteArray makeHeOp(bool vhtPresent, bool coHosted, bool has6GHz, std::uint8_t widthBits = 0,
                    std::uint8_t ccfs0 = 0, std::uint8_t ccfs1 = 0) {
    std::uint32_t params = 0;
    if (vhtPresent) {
        params |= 0x004000U;
    }
    if (coHosted) {
        params |= 0x008000U;
    }
    if (has6GHz) {
        params |= 0x020000U;
    }
    QByteArray body;
    body.append(static_cast<char>(params & 0xFFU));
    body.append(static_cast<char>((params >> 8U) & 0xFFU));
    body.append(static_cast<char>((params >> 16U) & 0xFFU));
    body.append(QByteArray(3, '\0'));
    if (vhtPresent) {
        body.append(QByteArray(3, '\0'));
    }
    if (coHosted) {
        body.append('\0');
    }
    if (has6GHz) {
        body.append(static_cast<char>(37U));
        body.append(static_cast<char>(widthBits));
        body.append(static_cast<char>(ccfs0));
        body.append(static_cast<char>(ccfs1));
        body.append('\0');
    }
    return makeExtIe(36U, body);
}

QByteArray makeHtOp(std::uint8_t primaryCh, std::uint8_t secOffset, bool width40) {
    QByteArray body(22, '\0');
    body[0] = static_cast<char>(primaryCh);
    body[1] = static_cast<char>((secOffset & 0x03U) | (width40 ? 0x04U : 0x00U));
    return makeIe(61U, body);
}

QByteArray makeHtCaps(int streams) {
    QByteArray body(26, '\0');
    for (int i = 0; i < streams; ++i) {
        body[3 + i] = static_cast<char>(0xFFU);
    }
    return makeIe(45U, body);
}

QByteArray makeVhtOp(std::uint8_t width, std::uint8_t ccfs0, std::uint8_t ccfs1) {
    QByteArray body(5, '\0');
    body[0] = static_cast<char>(width);
    body[1] = static_cast<char>(ccfs0);
    body[2] = static_cast<char>(ccfs1);
    return makeIe(192U, body);
}

} // namespace

class TestIeParser : public QObject {
    Q_OBJECT

  private slots:
    void legacyAndHiddenSsidAndSecurity() {
        RawBssInput openInput;
        openInput.bssid = QStringLiteral("aa-bb-cc-11-22-33");
        openInput.frequencyMHz = 2412;
        openInput.rawIes = makeIe(0U, QByteArray(4, '\0')) +
                           makeIe(1U, QByteArray::fromHex("82848b96")) + // max 11 Mbps -> 802.11b
                           makeIe(7U, QByteArray("fr \x01\x0d\x14", 6));

        const AccessPoint openAp = parseBss(openInput);
        QCOMPARE(openAp.bssid, QStringLiteral("AA:BB:CC:11:22:33"));
        QVERIFY(openAp.isHidden);
        QCOMPARE(openAp.displaySsid(), QStringLiteral("<Hidden>"));
        QCOMPARE(openAp.standard, WifiStandard::Wifi1_80211b);
        QCOMPARE(openAp.security.summary(), QStringLiteral("Open"));
        QCOMPARE(openAp.countryCode, QStringLiteral("FR"));

        RawBssInput wepInput;
        wepInput.bssid = QStringLiteral("00:11:22:33:44:55");
        wepInput.frequencyMHz = 2437;
        wepInput.capabilityInfo = 0x0010U;
        wepInput.rawIes = makeIe(0U, "Café-Legacy") + makeIe(1U, QByteArray::fromHex("0c18306c"));
        const AccessPoint wepAp = parseBss(wepInput);
        QCOMPARE(wepAp.ssid, QStringLiteral("Café-Legacy"));
        QCOMPARE(wepAp.standard, WifiStandard::Wifi3_80211g);
        QCOMPARE(wepAp.security.summary(), QStringLiteral("WEP"));

        RawBssInput wpa1Input;
        wpa1Input.bssid = QStringLiteral("00:11:22:33:44:66");
        wpa1Input.frequencyMHz = 5180;
        QByteArray wpa1Payload =
            QByteArray::fromHex("0050f20101000050f20201000050f20201000050f202");
        wpa1Input.rawIes = makeIe(0U, "OldWPA") + makeIe(221U, wpa1Payload) +
                           makeIe(221U, QByteArray::fromHex("0050f2040000"));
        const AccessPoint wpa1Ap = parseBss(wpa1Input);
        QCOMPARE(wpa1Ap.standard, WifiStandard::Wifi2_80211a);
        QVERIFY(wpa1Ap.security.hasWpa1);
        QVERIFY(wpa1Ap.security.hasWps);
        QCOMPARE(wpa1Ap.security.summary(), QStringLiteral("WPA-PSK"));
    }

    void ht40PlusAndMinus() {
        RawBssInput plus;
        plus.frequencyMHz = 2412;
        plus.rawIes = makeIe(0U, "HT40+") + makeHtCaps(2) + makeHtOp(1, 1, true);
        const AccessPoint apPlus = parseBss(plus);
        QCOMPARE(apPlus.standard, WifiStandard::Wifi4_80211n);
        QCOMPARE(apPlus.channelWidth, ChannelWidth::Width40MHz);
        QCOMPARE(apPlus.centerFreq1MHz, 2422);
        QCOMPARE(apPlus.spatialStreams, 2);

        RawBssInput minus;
        minus.frequencyMHz = 2462;
        minus.rawIes = makeIe(0U, "HT40-") + makeHtCaps(3) + makeHtOp(11, 3, true);
        const AccessPoint apMinus = parseBss(minus);
        QCOMPARE(apMinus.channelWidth, ChannelWidth::Width40MHz);
        QCOMPARE(apMinus.centerFreq1MHz, 2452);
        QCOMPARE(apMinus.spatialStreams, 3);
    }

    void vhtWidthsAndBssLoad() {
        // 80 MHz on ch 36 (ccfs0=42)
        RawBssInput vht80;
        vht80.frequencyMHz = 5180;
        vht80.rawIes = makeIe(0U, "VHT80") + makeVhtOp(1, 42, 0) +
                       makeIe(11U, QByteArray::fromHex("0c006b2000"));
        const AccessPoint ap80 = parseBss(vht80);
        QCOMPARE(ap80.standard, WifiStandard::Wifi5_80211ac);
        QCOMPARE(ap80.channelWidth, ChannelWidth::Width80MHz);
        QCOMPARE(ap80.centerFreq1MHz, 5210);
        QVERIFY(ap80.bssLoad.present);
        QCOMPARE(ap80.bssLoad.stationCount, static_cast<std::uint16_t>(12));
        QCOMPARE(ap80.bssLoad.channelUtilizationRaw, static_cast<std::uint8_t>(0x6B));

        // 160 MHz 2016 signaling (w=1, ccfs0=106, ccfs1=114)
        RawBssInput vht160New;
        vht160New.frequencyMHz = 5500;
        vht160New.rawIes = makeIe(0U, "VHT160N") + makeVhtOp(1, 106, 114);
        const AccessPoint ap160New = parseBss(vht160New);
        QCOMPARE(ap160New.channelWidth, ChannelWidth::Width160MHz);
        QCOMPARE(ap160New.centerFreq1MHz, 5570);
        QVERIFY(ap160New.isDfs);

        // 160 MHz legacy signaling (w=2, ccfs0=50)
        RawBssInput vht160Old;
        vht160Old.frequencyMHz = 5180;
        vht160Old.rawIes = makeIe(0U, "VHT160O") + makeVhtOp(2, 50, 0);
        const AccessPoint ap160Old = parseBss(vht160Old);
        QCOMPARE(ap160Old.channelWidth, ChannelWidth::Width160MHz);
        QCOMPARE(ap160Old.centerFreq1MHz, 5250);

        // 80+80 MHz (w=1, ccfs0=42, ccfs1=155)
        RawBssInput vht8080;
        vht8080.frequencyMHz = 5180;
        vht8080.rawIes = makeIe(0U, "VHT80+80") + makeVhtOp(1, 42, 155);
        const AccessPoint ap8080 = parseBss(vht8080);
        QCOMPARE(ap8080.channelWidth, ChannelWidth::Width80Plus80MHz);
        QCOMPARE(ap8080.centerFreq1MHz, 5210);
        QCOMPARE(ap8080.centerFreq2MHz, 5775);
    }

    void he6GHzOptionalOffsetsAndEht320() {
        // Test VHT Op Info + Co-Hosted optional offsets before 6 GHz Op Info (160 MHz).
        RawBssInput he6;
        he6.frequencyMHz = 6135;
        he6.rawIes = makeIe(0U, "HE6E") + makeHeOp(true, true, true, 3, 39, 47) +
                     makeRsn(8, {8}, {8}, 0x00C0) + makeIe(244U, QByteArray(1, '\x20'));
        const AccessPoint apHe = parseBss(he6);
        QCOMPARE(apHe.standard, WifiStandard::Wifi6E_80211ax);
        QCOMPARE(apHe.channelWidth, ChannelWidth::Width160MHz);
        QCOMPARE(apHe.centerFreq1MHz, 6185);
        QVERIFY(apHe.isPsc);
        QVERIFY(apHe.security.pmfRequired);
        QVERIFY(apHe.security.saeH2e);
        QCOMPARE(apHe.security.summary(), QStringLiteral("WPA3-SAE"));

        // EHT 320 MHz (width=4, ccfs0=47, ccfs1=31 -> center 6105 MHz)
        RawBssInput eht320;
        eht320.frequencyMHz = 6135;
        QByteArray ehtOpBody(8, '\0');
        ehtOpBody[0] = 0x01;
        ehtOpBody[5] = 0x04;
        ehtOpBody[6] = 47;
        ehtOpBody[7] = 31;
        eht320.rawIes = makeIe(0U, "EHT320") + makeHeOp(false, false, true, 3, 39, 47) +
                        makeExtIe(106U, ehtOpBody) + makeRsn(9, {9}, {24}, 0x00C0) +
                        makeIe(221U, QByteArray::fromHex("506f9a1c021122334455"));
        const AccessPoint apEht = parseBss(eht320);
        QCOMPARE(apEht.standard, WifiStandard::Wifi7_80211be);
        QCOMPARE(apEht.channelWidth, ChannelWidth::Width320MHz);
        QCOMPARE(apEht.centerFreq1MHz, 6105);
        QVERIFY(apEht.security.hasOweTransition);
        QVERIFY(apEht.security.akmSuites.contains(QStringLiteral("SAE-EXT-KEY")));
    }

    void malformedAndTruncatedIesDoNotCrash() {
        const QList<QByteArray> badBlobs = {
            QByteArray::fromHex("00"),
            QByteArray::fromHex("0005ab"),
            QByteArray::fromHex("300101"),
            QByteArray::fromHex("300a0100000fac04ffff"),
            QByteArray::fromHex("ff00"),
            QByteArray::fromHex("ff0124"),
            QByteArray::fromHex("ff072400000207fcff"),
            QByteArray::fromHex("ff056a01000000"),
            QByteArray::fromHex("0b020100"),
            QByteArray::fromHex("dd020050"),
            QByteArray::fromHex("3d050105"),
            QByteArray::fromHex("c002012a"),
        };

        for (const QByteArray& blob : badBlobs) {
            RawBssInput input;
            input.bssid = QStringLiteral("02:11:22:33:44:55");
            input.frequencyMHz = 5180;
            input.rawIes = blob;
            const AccessPoint ap = parseBss(input);
            QVERIFY(ap.locallyAdministeredMac);
            QCOMPARE(ap.channel, 36);
        }
    }

    void securitySummariesAndElementNames() {
        RawBssInput mixed;
        mixed.frequencyMHz = 2437;
        mixed.rawIes = makeRsn(4, {4}, {2, 8}, 0x0080);
        QCOMPARE(parseBss(mixed).security.summary(), QStringLiteral("WPA2/WPA3"));

        RawBssInput eap;
        eap.frequencyMHz = 5180;
        eap.rawIes = makeRsn(4, {4}, {1}, 0x0080);
        QCOMPARE(parseBss(eap).security.summary(), QStringLiteral("WPA2-Enterprise"));

        RawBssInput suiteB;
        suiteB.frequencyMHz = 5180;
        suiteB.rawIes = makeRsn(9, {9}, {12}, 0x00C0);
        QCOMPARE(parseBss(suiteB).security.summary(), QStringLiteral("WPA3-Enterprise"));

        RawBssInput owe;
        owe.frequencyMHz = 6295;
        owe.rawIes = makeRsn(8, {8}, {18}, 0x00C0);
        QCOMPARE(parseBss(owe).security.summary(), QStringLiteral("OWE"));

        QCOMPARE(ieElementName(48U), QStringLiteral("RSN"));
        QCOMPARE(ieElementName(133U), QStringLiteral("Cisco CCX1 (AP Name)"));
        QCOMPARE(ieElementName(255U, 106U), QStringLiteral("EHT Operation"));
        QCOMPARE(ieElementName(255U, 36U), QStringLiteral("HE Operation"));
    }

    void wpsRouterModelNameAndCiscoCcx() {
        QByteArray tlvs;
        appendWpsTlv(tlvs, 0x1021U, "MERCUSYS");
        appendWpsTlv(tlvs, 0x1023U, "MR62X\0");
        appendWpsTlv(tlvs, 0x1024U, "1.0");
        appendWpsTlv(tlvs, 0x1011U, "AX1500 Wi-Fi 6 Router");

        RawBssInput wpsInput;
        wpsInput.bssid = QStringLiteral("00:11:22:33:44:77");
        wpsInput.frequencyMHz = 5180;
        wpsInput.rawIes = makeIe(0U, "LittleMarco") + makeWpsVendorIe(tlvs);
        const AccessPoint wpsAp = parseBss(wpsInput);
        QVERIFY(wpsAp.security.hasWps);
        QCOMPARE(wpsAp.wpsManufacturer, QStringLiteral("MERCUSYS"));
        QCOMPARE(wpsAp.routerModel, QStringLiteral("MR62X"));
        QCOMPARE(wpsAp.wpsModelNumber, QStringLiteral("1.0"));
        QCOMPARE(wpsAp.routerName, QStringLiteral("AX1500 Wi-Fi 6 Router"));

        // Fallback to WPS Model Number (0x1024) when Model Name (0x1023) is omitted.
        QByteArray numOnlyTlvs;
        appendWpsTlv(numOnlyTlvs, 0x1024U, "DAP-1665");
        RawBssInput fallbackInput;
        fallbackInput.frequencyMHz = 2462;
        fallbackInput.rawIes = makeIe(0U, "DLINKAP") + makeWpsVendorIe(numOnlyTlvs);
        const AccessPoint fallbackAp = parseBss(fallbackInput);
        QCOMPARE(fallbackAp.routerModel, QStringLiteral("DAP-1665"));
        QCOMPARE(fallbackAp.wpsModelNumber, QStringLiteral("DAP-1665"));

        // Cisco CCX1 IE (133): AP Name sits at bytes 10..25.
        QByteArray ccxPayload(26, '\0');
        const QByteArray apName("HQ-3F-EAST");
        ccxPayload.replace(10, apName.size(), apName);
        RawBssInput ccxInput;
        ccxInput.frequencyMHz = 5220;
        ccxInput.rawIes = makeIe(0U, "Corp") + makeIe(133U, ccxPayload);
        const AccessPoint ccxAp = parseBss(ccxInput);
        QCOMPARE(ccxAp.routerName, QStringLiteral("HQ-3F-EAST"));

        // Truncated/malformed WPS IE must not crash and leaves fields empty.
        RawBssInput badWps;
        badWps.frequencyMHz = 2412;
        badWps.rawIes = makeWpsVendorIe(QByteArray::fromHex("102300104142"));
        const AccessPoint badAp = parseBss(badWps);
        QVERIFY(badAp.security.hasWps);
        QVERIFY(badAp.routerModel.isEmpty());
        QVERIFY(badAp.routerName.isEmpty());
    }
};

QTEST_MAIN(TestIeParser)
#include "test_ie_parser.moc"
