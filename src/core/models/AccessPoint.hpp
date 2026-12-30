// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/models/ChannelMath.hpp"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <cstdint>
#include <optional>
#include <vector>

namespace linssid_ng {

struct RawInformationElement {
    std::uint8_t id = 0;
    std::optional<std::uint8_t> extId;
    QByteArray payload;
};

struct SecurityInfo {
    bool privacyBit = false;
    bool hasWpa1 = false;
    bool hasWpa2 = false;
    bool hasWpa3 = false;
    bool hasOwe = false;
    bool hasOweTransition = false;
    bool hasWps = false;
    bool hasEnterprise = false;
    bool hasFastTransition = false;
    bool pmfCapable = false;
    bool pmfRequired = false;
    bool saeH2e = false;

    QStringList akmSuites;
    QStringList pairwiseCiphers;
    QString groupCipher;

    [[nodiscard]] QString summary() const;
};

struct BssLoadInfo {
    bool present = false;
    std::uint16_t stationCount = 0;
    std::uint8_t channelUtilizationRaw = 0;
    std::uint16_t availableAdmissionCapacity = 0;

    [[nodiscard]] double channelUtilizationPercent() const noexcept {
        return (static_cast<double>(channelUtilizationRaw) * 100.0) / 255.0;
    }
};

struct AccessPoint {
    QString bssid;
    QString ssid;
    bool isHidden = false;
    QString vendor;
    QString routerModel;
    QString routerName;
    QString wpsManufacturer;
    QString wpsModelNumber;
    bool locallyAdministeredMac = false;
    QString countryCode;
    bool connected = false;

    int frequencyMHz = 0;
    int channel = 0;
    int centerFreq1MHz = 0;
    int centerFreq2MHz = 0;
    WifiBand band = WifiBand::Unknown;
    ChannelWidth channelWidth = ChannelWidth::Unknown;
    WifiStandard standard = WifiStandard::Unknown;
    bool isDfs = false;
    bool isPsc = false;
    int spatialStreams = 0;
    double maxPhyRateMbps = 0.0;

    double signalDbm = -100.0;
    std::optional<double> noiseDbm;
    std::uint16_t beaconIntervalTu = 0;
    std::uint16_t capabilityInfo = 0;
    std::uint64_t tsfUsec = 0;
    std::uint32_t seenMsAgo = 0;
    qint64 timestampMs = 0;

    SecurityInfo security;
    BssLoadInfo bssLoad;
    QByteArray rawIeBlob;
    std::vector<RawInformationElement> rawIes;

    [[nodiscard]] FrequencyRange primaryFrequencyRange() const noexcept;
    [[nodiscard]] QString displaySsid() const;
    [[nodiscard]] QString formattedChannel() const;
};

} // namespace linssid_ng
