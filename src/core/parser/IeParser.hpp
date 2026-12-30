// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/models/AccessPoint.hpp"

#include <QByteArray>
#include <QString>
#include <cstdint>
#include <optional>

namespace linssid_ng {

class OuiDatabase;

struct RawBssInput {
    QString bssid;
    int frequencyMHz = 0;
    double signalDbm = -100.0;
    std::uint16_t capabilityInfo = 0;
    std::uint16_t beaconIntervalTu = 0;
    std::uint64_t tsfUsec = 0;
    std::uint32_t seenMsAgo = 0;
    qint64 timestampMs = 0;
    bool connected = false;
    QByteArray rawIes;
};

[[nodiscard]] AccessPoint parseBss(const RawBssInput& input, const OuiDatabase* ouiDb = nullptr);
[[nodiscard]] QString ieElementName(std::uint8_t id,
                                    std::optional<std::uint8_t> extId = std::nullopt);

} // namespace linssid_ng
