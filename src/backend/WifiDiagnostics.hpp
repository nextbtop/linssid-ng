// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <cstdint>

namespace linssid_ng {

enum class RfkillState : std::uint8_t {
    Unknown = 0,
    Unblocked,
    SoftBlocked,
    HardBlocked,
};

[[nodiscard]] RfkillState
checkWifiRfkillState(const QString& sysfsDir = QStringLiteral("/sys/class/rfkill"));
[[nodiscard]] QString rfkillWarningMessage(RfkillState state);

} // namespace linssid_ng
