// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/models/ChannelMath.hpp"

namespace linssid_ng {

WifiBand bandFromFrequency(int freqMHz) noexcept {
    if (freqMHz >= 2400 && freqMHz <= 2500) {
        return WifiBand::Band24GHz;
    }
    if (freqMHz >= 5000 && freqMHz <= 5920) {
        return WifiBand::Band5GHz;
    }
    if (freqMHz >= 5925 && freqMHz <= 7125) {
        return WifiBand::Band6GHz;
    }
    return WifiBand::Unknown;
}

int frequencyToChannel(int freqMHz) noexcept {
    const WifiBand band = bandFromFrequency(freqMHz);
    switch (band) {
    case WifiBand::Band24GHz:
        if (freqMHz == 2484) {
            return 14;
        }
        if (freqMHz >= 2412 && freqMHz <= 2472 && ((freqMHz - 2407) % 5) == 0) {
            return (freqMHz - 2407) / 5;
        }
        return 0;
    case WifiBand::Band5GHz:
        if (freqMHz >= 5035 && freqMHz <= 5895 && ((freqMHz - 5000) % 5) == 0) {
            return (freqMHz - 5000) / 5;
        }
        return 0;
    case WifiBand::Band6GHz:
        if (freqMHz == 5935) {
            return 2;
        }
        if (freqMHz >= 5955 && freqMHz <= 7115 && ((freqMHz - 5950) % 5) == 0) {
            return (freqMHz - 5950) / 5;
        }
        return 0;
    case WifiBand::Unknown:
        return 0;
    }
    return 0;
}

int channelToFrequency(WifiBand band, int channel) noexcept {
    switch (band) {
    case WifiBand::Band24GHz:
        if (channel == 14) {
            return 2484;
        }
        if (channel >= 1 && channel <= 13) {
            return 2407 + (channel * 5);
        }
        return 0;
    case WifiBand::Band5GHz:
        if (channel >= 7 && channel <= 179) {
            return 5000 + (channel * 5);
        }
        return 0;
    case WifiBand::Band6GHz:
        if (channel == 2) {
            return 5935;
        }
        if (channel >= 1 && channel <= 233) {
            return 5950 + (channel * 5);
        }
        return 0;
    case WifiBand::Unknown:
        return 0;
    }
    return 0;
}

bool isDfsChannel(WifiBand band, int channel) noexcept {
    if (band != WifiBand::Band5GHz) {
        return false;
    }
    return (channel >= 52 && channel <= 64) || (channel >= 100 && channel <= 144);
}

bool is6GHzPscChannel(int channel) noexcept {
    return channel >= 5 && channel <= 229 && ((channel - 5) % 16) == 0;
}

int channelWidthMHz(ChannelWidth width) noexcept {
    switch (width) {
    case ChannelWidth::Width20MHz:
        return 20;
    case ChannelWidth::Width40MHz:
        return 40;
    case ChannelWidth::Width80MHz:
        return 80;
    case ChannelWidth::Width160MHz:
    case ChannelWidth::Width80Plus80MHz:
        return 160;
    case ChannelWidth::Width320MHz:
        return 320;
    case ChannelWidth::Unknown:
        return 0;
    }
    return 0;
}

FrequencyRange computePrimarySpan(int primaryFreqMHz, int centerFreq1MHz,
                                  ChannelWidth width) noexcept {
    const int center = centerFreq1MHz > 0 ? centerFreq1MHz : primaryFreqMHz;
    if (center <= 0) {
        return {};
    }

    int halfWidth = 10;
    switch (width) {
    case ChannelWidth::Unknown:
    case ChannelWidth::Width20MHz:
        halfWidth = 10;
        break;
    case ChannelWidth::Width40MHz:
        halfWidth = 20;
        break;
    case ChannelWidth::Width80MHz:
    case ChannelWidth::Width80Plus80MHz:
        halfWidth = 40;
        break;
    case ChannelWidth::Width160MHz:
        halfWidth = 80;
        break;
    case ChannelWidth::Width320MHz:
        halfWidth = 160;
        break;
    }

    return FrequencyRange{
        .lowMHz = center - halfWidth,
        .highMHz = center + halfWidth,
        .centerMHz = center,
    };
}

std::optional<FrequencyRange> computeSecondarySpan(int centerFreq2MHz,
                                                   ChannelWidth width) noexcept {
    if (width != ChannelWidth::Width80Plus80MHz || centerFreq2MHz <= 0) {
        return std::nullopt;
    }
    return FrequencyRange{
        .lowMHz = centerFreq2MHz - 40,
        .highMHz = centerFreq2MHz + 40,
        .centerMHz = centerFreq2MHz,
    };
}

bool rangesOverlap(const FrequencyRange& a, const FrequencyRange& b) noexcept {
    return a.isValid() && b.isValid() && a.lowMHz < b.highMHz && b.lowMHz < a.highMHz;
}

QString bandToString(WifiBand band) {
    switch (band) {
    case WifiBand::Band24GHz:
        return QStringLiteral("2.4 GHz");
    case WifiBand::Band5GHz:
        return QStringLiteral("5 GHz");
    case WifiBand::Band6GHz:
        return QStringLiteral("6 GHz");
    case WifiBand::Unknown:
        return QStringLiteral("Unknown");
    }
    return QStringLiteral("Unknown");
}

QString channelWidthToString(ChannelWidth width) {
    switch (width) {
    case ChannelWidth::Width20MHz:
        return QStringLiteral("20 MHz");
    case ChannelWidth::Width40MHz:
        return QStringLiteral("40 MHz");
    case ChannelWidth::Width80MHz:
        return QStringLiteral("80 MHz");
    case ChannelWidth::Width160MHz:
        return QStringLiteral("160 MHz");
    case ChannelWidth::Width80Plus80MHz:
        return QStringLiteral("80+80 MHz");
    case ChannelWidth::Width320MHz:
        return QStringLiteral("320 MHz");
    case ChannelWidth::Unknown:
        return QStringLiteral("Unknown");
    }
    return QStringLiteral("Unknown");
}

QString wifiStandardToString(WifiStandard standard) {
    switch (standard) {
    case WifiStandard::Wifi7_80211be:
        return QStringLiteral("Wi-Fi 7");
    case WifiStandard::Wifi6E_80211ax:
        return QStringLiteral("Wi-Fi 6E");
    case WifiStandard::Wifi6_80211ax:
        return QStringLiteral("Wi-Fi 6");
    case WifiStandard::Wifi5_80211ac:
        return QStringLiteral("Wi-Fi 5");
    case WifiStandard::Wifi4_80211n:
        return QStringLiteral("Wi-Fi 4");
    case WifiStandard::Wifi3_80211g:
        return QStringLiteral("802.11g");
    case WifiStandard::Wifi2_80211a:
        return QStringLiteral("802.11a");
    case WifiStandard::Wifi1_80211b:
        return QStringLiteral("802.11b");
    case WifiStandard::Unknown:
        return QStringLiteral("Unknown");
    }
    return QStringLiteral("Unknown");
}

QString wifiStandardDetailedString(WifiStandard standard) {
    switch (standard) {
    case WifiStandard::Wifi7_80211be:
        return QStringLiteral("Wi-Fi 7 (802.11be)");
    case WifiStandard::Wifi6E_80211ax:
        return QStringLiteral("Wi-Fi 6E (802.11ax)");
    case WifiStandard::Wifi6_80211ax:
        return QStringLiteral("Wi-Fi 6 (802.11ax)");
    case WifiStandard::Wifi5_80211ac:
        return QStringLiteral("Wi-Fi 5 (802.11ac)");
    case WifiStandard::Wifi4_80211n:
        return QStringLiteral("Wi-Fi 4 (802.11n)");
    case WifiStandard::Wifi3_80211g:
        return QStringLiteral("802.11g");
    case WifiStandard::Wifi2_80211a:
        return QStringLiteral("802.11a");
    case WifiStandard::Wifi1_80211b:
        return QStringLiteral("802.11b");
    case WifiStandard::Unknown:
        return QStringLiteral("Unknown");
    }
    return QStringLiteral("Unknown");
}

WifiBand bandFromString(QStringView text) noexcept {
    if (text == u"2.4 GHz" || text == u"2.4GHz") {
        return WifiBand::Band24GHz;
    }
    if (text == u"5 GHz" || text == u"5GHz") {
        return WifiBand::Band5GHz;
    }
    if (text == u"6 GHz" || text == u"6GHz") {
        return WifiBand::Band6GHz;
    }
    return WifiBand::Unknown;
}

ChannelWidth channelWidthFromMHz(int widthMHz) noexcept {
    switch (widthMHz) {
    case 20:
        return ChannelWidth::Width20MHz;
    case 40:
        return ChannelWidth::Width40MHz;
    case 80:
        return ChannelWidth::Width80MHz;
    case 160:
        return ChannelWidth::Width160MHz;
    case 161:
        return ChannelWidth::Width80Plus80MHz;
    case 320:
        return ChannelWidth::Width320MHz;
    default:
        return ChannelWidth::Unknown;
    }
}

WifiStandard wifiStandardFromString(QStringView text) noexcept {
    if (text == u"Wi-Fi 7" || text == u"802.11be") {
        return WifiStandard::Wifi7_80211be;
    }
    if (text == u"Wi-Fi 6E") {
        return WifiStandard::Wifi6E_80211ax;
    }
    if (text == u"Wi-Fi 6" || text == u"802.11ax") {
        return WifiStandard::Wifi6_80211ax;
    }
    if (text == u"Wi-Fi 5" || text == u"802.11ac") {
        return WifiStandard::Wifi5_80211ac;
    }
    if (text == u"Wi-Fi 4" || text == u"802.11n") {
        return WifiStandard::Wifi4_80211n;
    }
    if (text == u"802.11g") {
        return WifiStandard::Wifi3_80211g;
    }
    if (text == u"802.11a") {
        return WifiStandard::Wifi2_80211a;
    }
    if (text == u"802.11b") {
        return WifiStandard::Wifi1_80211b;
    }
    return WifiStandard::Unknown;
}

} // namespace linssid_ng
