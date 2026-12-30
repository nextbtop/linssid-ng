// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/models/AccessPoint.hpp"

namespace linssid_ng {

QString SecurityInfo::summary() const {
    if (hasOwe && !hasWpa2 && !hasWpa3) {
        return hasOweTransition ? QStringLiteral("OWE Transition") : QStringLiteral("OWE");
    }
    if (hasWpa3 && hasWpa2) {
        return hasEnterprise ? QStringLiteral("WPA2/WPA3-Enterprise") : QStringLiteral("WPA2/WPA3");
    }
    if (hasWpa3) {
        return hasEnterprise ? QStringLiteral("WPA3-Enterprise") : QStringLiteral("WPA3-SAE");
    }
    if (hasWpa2 && hasWpa1) {
        return hasEnterprise ? QStringLiteral("WPA/WPA2-Enterprise")
                             : QStringLiteral("WPA/WPA2-PSK");
    }
    if (hasWpa2) {
        return hasEnterprise ? QStringLiteral("WPA2-Enterprise") : QStringLiteral("WPA2-PSK");
    }
    if (hasWpa1) {
        return hasEnterprise ? QStringLiteral("WPA-Enterprise") : QStringLiteral("WPA-PSK");
    }
    if (hasOweTransition) {
        return QStringLiteral("OWE Transition");
    }
    if (privacyBit) {
        return QStringLiteral("WEP");
    }
    return QStringLiteral("Open");
}

FrequencyRange AccessPoint::primaryFrequencyRange() const noexcept {
    return computePrimarySpan(frequencyMHz, centerFreq1MHz, channelWidth);
}

QString AccessPoint::displaySsid() const {
    if (isHidden || ssid.isEmpty()) {
        return QStringLiteral("<Hidden>");
    }
    return ssid;
}

QString AccessPoint::formattedChannel() const {
    const int widthMHz = channelWidthMHz(channelWidth);
    const QString base = QString::number(channel);
    if (widthMHz <= 0) {
        return isDfs ? QStringLiteral("%1 (DFS)").arg(base) : base;
    }
    const QString widthText = channelWidth == ChannelWidth::Width80Plus80MHz
                                  ? QStringLiteral("80+80 MHz")
                                  : QStringLiteral("%1 MHz").arg(widthMHz);
    if (isDfs) {
        return QStringLiteral("%1 (%2, DFS)").arg(base, widthText);
    }
    return QStringLiteral("%1 (%2)").arg(base, widthText);
}

} // namespace linssid_ng
