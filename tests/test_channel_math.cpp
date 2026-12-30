// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/models/ChannelMath.hpp"

#include <QTest>

using namespace linssid_ng;

class TestChannelMath : public QObject {
    Q_OBJECT

  private slots:
    void bandDetection() {
        QCOMPARE(bandFromFrequency(2412), WifiBand::Band24GHz);
        QCOMPARE(bandFromFrequency(2484), WifiBand::Band24GHz);
        QCOMPARE(bandFromFrequency(5180), WifiBand::Band5GHz);
        QCOMPARE(bandFromFrequency(5885), WifiBand::Band5GHz);
        QCOMPARE(bandFromFrequency(5935), WifiBand::Band6GHz);
        QCOMPARE(bandFromFrequency(6135), WifiBand::Band6GHz);
        QCOMPARE(bandFromFrequency(7115), WifiBand::Band6GHz);
        QCOMPARE(bandFromFrequency(0), WifiBand::Unknown);
        QCOMPARE(bandFromFrequency(4900), WifiBand::Unknown);
    }

    void channelFrequencyConversions() {
        QCOMPARE(frequencyToChannel(2412), 1);
        QCOMPARE(frequencyToChannel(2437), 6);
        QCOMPARE(frequencyToChannel(2472), 13);
        QCOMPARE(frequencyToChannel(2484), 14);
        QCOMPARE(channelToFrequency(WifiBand::Band24GHz, 1), 2412);
        QCOMPARE(channelToFrequency(WifiBand::Band24GHz, 14), 2484);
        QCOMPARE(channelToFrequency(WifiBand::Band24GHz, 15), 0);

        QCOMPARE(frequencyToChannel(5180), 36);
        QCOMPARE(frequencyToChannel(5500), 100);
        QCOMPARE(frequencyToChannel(5745), 149);
        QCOMPARE(channelToFrequency(WifiBand::Band5GHz, 36), 5180);
        QCOMPARE(channelToFrequency(WifiBand::Band5GHz, 165), 5825);
        QCOMPARE(channelToFrequency(WifiBand::Band5GHz, 5), 0);

        QCOMPARE(frequencyToChannel(5935), 2);
        QCOMPARE(frequencyToChannel(5955), 1);
        QCOMPARE(frequencyToChannel(6135), 37);
        QCOMPARE(frequencyToChannel(7115), 233);
        QCOMPARE(channelToFrequency(WifiBand::Band6GHz, 2), 5935);
        QCOMPARE(channelToFrequency(WifiBand::Band6GHz, 1), 5955);
        QCOMPARE(channelToFrequency(WifiBand::Band6GHz, 31), 6105);
        QCOMPARE(channelToFrequency(WifiBand::Band6GHz, 233), 7115);
        QCOMPARE(channelToFrequency(WifiBand::Band6GHz, 237), 0);
    }

    void dfsAndPscFlags() {
        QVERIFY(!isDfsChannel(WifiBand::Band5GHz, 36));
        QVERIFY(isDfsChannel(WifiBand::Band5GHz, 52));
        QVERIFY(isDfsChannel(WifiBand::Band5GHz, 64));
        QVERIFY(isDfsChannel(WifiBand::Band5GHz, 100));
        QVERIFY(isDfsChannel(WifiBand::Band5GHz, 144));
        QVERIFY(!isDfsChannel(WifiBand::Band5GHz, 149));
        QVERIFY(!isDfsChannel(WifiBand::Band6GHz, 52));

        QVERIFY(is6GHzPscChannel(5));
        QVERIFY(is6GHzPscChannel(21));
        QVERIFY(is6GHzPscChannel(37));
        QVERIFY(is6GHzPscChannel(69));
        QVERIFY(is6GHzPscChannel(229));
        QVERIFY(!is6GHzPscChannel(1));
        QVERIFY(!is6GHzPscChannel(2));
        QVERIFY(!is6GHzPscChannel(33));
        QVERIFY(!is6GHzPscChannel(233));
    }

    void spansAndOverlap() {
        const FrequencyRange ch1 = computePrimarySpan(2412, 0, ChannelWidth::Width20MHz);
        QCOMPARE(ch1.lowMHz, 2402);
        QCOMPARE(ch1.highMHz, 2422);

        const FrequencyRange ch6 = computePrimarySpan(2437, 0, ChannelWidth::Width20MHz);
        QVERIFY(!rangesOverlap(ch1, ch6));

        const FrequencyRange ch3 = computePrimarySpan(2422, 0, ChannelWidth::Width20MHz);
        QVERIFY(rangesOverlap(ch1, ch3));

        const FrequencyRange eht320 = computePrimarySpan(6135, 6105, ChannelWidth::Width320MHz);
        QCOMPARE(eht320.lowMHz, 5945);
        QCOMPARE(eht320.highMHz, 6265);
        QCOMPARE(eht320.centerMHz, 6105);

        const auto sec = computeSecondarySpan(5775, ChannelWidth::Width80Plus80MHz);
        QVERIFY(sec.has_value());
        QCOMPARE(sec->lowMHz, 5735);
        QCOMPARE(sec->highMHz, 5815);
        QVERIFY(!computeSecondarySpan(5775, ChannelWidth::Width80MHz).has_value());
    }

    void formattersAndRoundTrips() {
        QCOMPARE(bandToString(WifiBand::Band24GHz), QStringLiteral("2.4 GHz"));
        QCOMPARE(bandToString(WifiBand::Band5GHz), QStringLiteral("5 GHz"));
        QCOMPARE(bandToString(WifiBand::Band6GHz), QStringLiteral("6 GHz"));
        QCOMPARE(bandFromString(u"6 GHz"), WifiBand::Band6GHz);

        QCOMPARE(channelWidthToString(ChannelWidth::Width320MHz), QStringLiteral("320 MHz"));
        QCOMPARE(channelWidthMHz(ChannelWidth::Width80Plus80MHz), 160);
        QCOMPARE(channelWidthFromMHz(160), ChannelWidth::Width160MHz);

        QCOMPARE(wifiStandardToString(WifiStandard::Wifi7_80211be), QStringLiteral("Wi-Fi 7"));
        QCOMPARE(wifiStandardDetailedString(WifiStandard::Wifi6E_80211ax),
                 QStringLiteral("Wi-Fi 6E (802.11ax)"));
        QCOMPARE(wifiStandardFromString(u"Wi-Fi 6E"), WifiStandard::Wifi6E_80211ax);
    }
};

QTEST_MAIN(TestChannelMath)
#include "test_channel_math.moc"
