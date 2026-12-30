// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <cstdint>
#include <optional>

namespace linssid_ng {

enum class WifiBand : std::uint8_t {
    Unknown = 0,
    Band24GHz,
    Band5GHz,
    Band6GHz,
};

enum class ChannelWidth : std::uint16_t {
    Unknown = 0,
    Width20MHz = 20,
    Width40MHz = 40,
    Width80MHz = 80,
    Width160MHz = 160,
    Width80Plus80MHz = 161,
    Width320MHz = 320,
};

enum class WifiStandard : std::uint8_t {
    Unknown = 0,
    Wifi1_80211b,
    Wifi2_80211a,
    Wifi3_80211g,
    Wifi4_80211n,
    Wifi5_80211ac,
    Wifi6_80211ax,
    Wifi6E_80211ax,
    Wifi7_80211be,
};

struct FrequencyRange {
    int lowMHz = 0;
    int highMHz = 0;
    int centerMHz = 0;

    [[nodiscard]] bool isValid() const noexcept {
        return lowMHz > 0 && highMHz > lowMHz;
    }
};

[[nodiscard]] WifiBand bandFromFrequency(int freqMHz) noexcept;
[[nodiscard]] int frequencyToChannel(int freqMHz) noexcept;
[[nodiscard]] int channelToFrequency(WifiBand band, int channel) noexcept;
[[nodiscard]] bool isDfsChannel(WifiBand band, int channel) noexcept;
[[nodiscard]] bool is6GHzPscChannel(int channel) noexcept;
[[nodiscard]] int channelWidthMHz(ChannelWidth width) noexcept;

[[nodiscard]] FrequencyRange computePrimarySpan(int primaryFreqMHz, int centerFreq1MHz,
                                                ChannelWidth width) noexcept;
[[nodiscard]] std::optional<FrequencyRange> computeSecondarySpan(int centerFreq2MHz,
                                                                 ChannelWidth width) noexcept;
[[nodiscard]] bool rangesOverlap(const FrequencyRange& a, const FrequencyRange& b) noexcept;

[[nodiscard]] QString bandToString(WifiBand band);
[[nodiscard]] QString channelWidthToString(ChannelWidth width);
[[nodiscard]] QString wifiStandardToString(WifiStandard standard);
[[nodiscard]] QString wifiStandardDetailedString(WifiStandard standard);

[[nodiscard]] WifiBand bandFromString(QStringView text) noexcept;
[[nodiscard]] ChannelWidth channelWidthFromMHz(int widthMHz) noexcept;
[[nodiscard]] WifiStandard wifiStandardFromString(QStringView text) noexcept;

} // namespace linssid_ng
