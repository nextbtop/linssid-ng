// SPDX-License-Identifier: GPL-3.0-or-later
#include "backend/WifiDiagnostics.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace linssid_ng {

namespace {

QString readTrimmedFile(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromUtf8(file.readAll()).trimmed();
}

} // namespace

RfkillState checkWifiRfkillState(const QString& sysfsDir) {
    const QDir root(sysfsDir);
    if (!root.exists()) {
        return RfkillState::Unknown;
    }

    const QStringList entries =
        root.entryList({QStringLiteral("rfkill*")}, QDir::Dirs | QDir::NoDotAndDotDot);

    bool foundWlan = false;
    bool anyUnblocked = false;
    bool anyHardBlocked = false;

    for (const QString& name : entries) {
        const QDir entryDir(root.filePath(name));
        const QString type = readTrimmedFile(entryDir.filePath(QStringLiteral("type")));
        if (type != QLatin1String("wlan")) {
            continue;
        }
        foundWlan = true;
        const bool soft = (readTrimmedFile(entryDir.filePath(QStringLiteral("soft"))) == u"1");
        const bool hard = (readTrimmedFile(entryDir.filePath(QStringLiteral("hard"))) == u"1");
        if (!soft && !hard) {
            anyUnblocked = true;
        } else if (hard) {
            anyHardBlocked = true;
        }
    }

    if (!foundWlan) {
        return RfkillState::Unknown;
    }
    if (anyUnblocked) {
        return RfkillState::Unblocked;
    }
    if (anyHardBlocked) {
        return RfkillState::HardBlocked;
    }
    return RfkillState::SoftBlocked;
}

QString rfkillWarningMessage(RfkillState state) {
    switch (state) {
    case RfkillState::HardBlocked:
        return QStringLiteral(
            "Wi-Fi radio is hardware-blocked (rfkill). Check your laptop's physical Wi-Fi switch.");
    case RfkillState::SoftBlocked:
        return QStringLiteral(
            "Wi-Fi radio is disabled by software (rfkill). Re-enable Wi-Fi or run 'rfkill unblock "
            "wifi'.");
    case RfkillState::Unblocked:
    case RfkillState::Unknown:
        return {};
    }
    return {};
}

} // namespace linssid_ng
