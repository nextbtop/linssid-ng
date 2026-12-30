// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/models/AccessPoint.hpp"

#include <QMetaType>
#include <QString>
#include <cstdint>
#include <vector>

namespace linssid_ng {

struct InterfaceInfo {
    QString name;
    std::uint32_t ifIndex = 0;
    QString macAddress;
    QString driver;
    bool supports24GHz = false;
    bool supports5GHz = false;
    bool supports6GHz = false;
};

struct ScanSnapshot {
    qint64 timestampMs = 0;
    QString interfaceName;
    QString backendName;
    int scanDurationMs = 0;
    std::vector<AccessPoint> accessPoints;
};

} // namespace linssid_ng

Q_DECLARE_METATYPE(linssid_ng::ScanSnapshot)
Q_DECLARE_METATYPE(linssid_ng::InterfaceInfo)
