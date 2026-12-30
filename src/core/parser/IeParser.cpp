// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/parser/IeParser.hpp"

#include "core/oui/OuiDatabase.hpp"

#include <algorithm>
#include <cstdlib>

namespace linssid_ng {

namespace {

inline std::uint8_t byteAt(const QByteArray& bytes, qsizetype index) noexcept {
    return static_cast<std::uint8_t>(bytes[index]);
}

inline std::uint16_t readLe16(const QByteArray& bytes, qsizetype offset) noexcept {
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(byteAt(bytes, offset)) |
        (static_cast<std::uint16_t>(byteAt(bytes, offset + 1)) << 8U));
}

inline std::uint16_t readBe16(const QByteArray& bytes, qsizetype offset) noexcept {
    return static_cast<std::uint16_t>((static_cast<unsigned>(byteAt(bytes, offset)) << 8U) |
                                      static_cast<unsigned>(byteAt(bytes, offset + 1)));
}

QString decodeSanitizedText(const QByteArray& raw) {
    qsizetype end = raw.size();
    while (end > 0 && raw[end - 1] == '\0') {
        --end;
    }
    const QString decoded = QString::fromUtf8(raw.constData(), end);
    QString cleaned;
    cleaned.reserve(decoded.size());
    for (QChar ch : decoded) {
        if (ch.category() != QChar::Other_Control) {
            cleaned.append(ch);
        }
    }
    return cleaned.trimmed();
}

void parseWpsIe(AccessPoint& ap, const QByteArray& wpsPayload) {
    qsizetype off = 0;
    while (off + 4 <= wpsPayload.size()) {
        const std::uint16_t attrType = readBe16(wpsPayload, off);
        const auto attrLen = static_cast<qsizetype>(readBe16(wpsPayload, off + 2));
        off += 4;
        if (off + attrLen > wpsPayload.size()) {
            break;
        }
        const QByteArray val = wpsPayload.mid(off, attrLen);
        off += attrLen;

        switch (attrType) {
        case 0x1021U: // Manufacturer
            if (ap.wpsManufacturer.isEmpty()) {
                ap.wpsManufacturer = decodeSanitizedText(val);
            }
            break;
        case 0x1023U: // Model Name
            if (ap.routerModel.isEmpty()) {
                ap.routerModel = decodeSanitizedText(val);
            }
            break;
        case 0x1024U: // Model Number
            if (ap.wpsModelNumber.isEmpty()) {
                ap.wpsModelNumber = decodeSanitizedText(val);
            }
            break;
        case 0x1011U: // Device Name
            if (ap.routerName.isEmpty()) {
                ap.routerName = decodeSanitizedText(val);
            }
            break;
        default:
            break;
        }
    }
}

inline std::uint32_t readLe24(const QByteArray& bytes, qsizetype offset) noexcept {
    return static_cast<std::uint32_t>(byteAt(bytes, offset)) |
           (static_cast<std::uint32_t>(byteAt(bytes, offset + 1)) << 8U) |
           (static_cast<std::uint32_t>(byteAt(bytes, offset + 2)) << 16U);
}

void appendUnique(QStringList& list, const QString& value) {
    if (!value.isEmpty() && !list.contains(value)) {
        list.append(value);
    }
}

QString cipherSuiteName(std::uint8_t b0, std::uint8_t b1, std::uint8_t b2, std::uint8_t type) {
    const bool isRsnOui = (b0 == 0x00U && b1 == 0x0FU && b2 == 0xACU);
    const bool isWpaOui = (b0 == 0x00U && b1 == 0x50U && b2 == 0xF2U);
    if (!isRsnOui && !isWpaOui) {
        return QStringLiteral("Vendor-%1").arg(type);
    }
    switch (type) {
    case 0:
        return QStringLiteral("Use Group");
    case 1:
        return QStringLiteral("WEP-40");
    case 2:
        return QStringLiteral("TKIP");
    case 4:
        return QStringLiteral("CCMP-128");
    case 5:
        return QStringLiteral("WEP-104");
    case 6:
        return QStringLiteral("BIP-CMAC-128");
    case 8:
        return QStringLiteral("GCMP-128");
    case 9:
        return QStringLiteral("GCMP-256");
    case 10:
        return QStringLiteral("CCMP-256");
    case 11:
        return QStringLiteral("BIP-GMAC-128");
    case 12:
        return QStringLiteral("BIP-GMAC-256");
    case 13:
        return QStringLiteral("BIP-CMAC-256");
    default:
        return QStringLiteral("Unknown-%1").arg(type);
    }
}

void applyRsnAkmSuite(SecurityInfo& sec, std::uint8_t b0, std::uint8_t b1, std::uint8_t b2,
                      std::uint8_t type) {
    const bool isRsnOui = (b0 == 0x00U && b1 == 0x0FU && b2 == 0xACU);
    if (!isRsnOui) {
        appendUnique(sec.akmSuites, QStringLiteral("Vendor-%1").arg(type));
        return;
    }

    switch (type) {
    case 1:
        appendUnique(sec.akmSuites, QStringLiteral("802.1X"));
        sec.hasWpa2 = true;
        sec.hasEnterprise = true;
        break;
    case 2:
        appendUnique(sec.akmSuites, QStringLiteral("PSK"));
        sec.hasWpa2 = true;
        break;
    case 3:
        appendUnique(sec.akmSuites, QStringLiteral("FT-802.1X"));
        sec.hasWpa2 = true;
        sec.hasEnterprise = true;
        sec.hasFastTransition = true;
        break;
    case 4:
        appendUnique(sec.akmSuites, QStringLiteral("FT-PSK"));
        sec.hasWpa2 = true;
        sec.hasFastTransition = true;
        break;
    case 5:
        appendUnique(sec.akmSuites, QStringLiteral("802.1X-SHA256"));
        sec.hasWpa2 = true;
        sec.hasEnterprise = true;
        break;
    case 6:
        appendUnique(sec.akmSuites, QStringLiteral("PSK-SHA256"));
        sec.hasWpa2 = true;
        break;
    case 8:
        appendUnique(sec.akmSuites, QStringLiteral("SAE"));
        sec.hasWpa3 = true;
        break;
    case 9:
        appendUnique(sec.akmSuites, QStringLiteral("FT-SAE"));
        sec.hasWpa3 = true;
        sec.hasFastTransition = true;
        break;
    case 11:
        appendUnique(sec.akmSuites, QStringLiteral("802.1X-SuiteB"));
        sec.hasWpa3 = true;
        sec.hasEnterprise = true;
        break;
    case 12:
        appendUnique(sec.akmSuites, QStringLiteral("802.1X-SuiteB-192"));
        sec.hasWpa3 = true;
        sec.hasEnterprise = true;
        break;
    case 13:
        appendUnique(sec.akmSuites, QStringLiteral("FT-802.1X-SHA384"));
        sec.hasWpa3 = true;
        sec.hasEnterprise = true;
        sec.hasFastTransition = true;
        break;
    case 18:
        appendUnique(sec.akmSuites, QStringLiteral("OWE"));
        sec.hasOwe = true;
        break;
    case 24:
        appendUnique(sec.akmSuites, QStringLiteral("SAE-EXT-KEY"));
        sec.hasWpa3 = true;
        break;
    case 25:
        appendUnique(sec.akmSuites, QStringLiteral("FT-SAE-EXT-KEY"));
        sec.hasWpa3 = true;
        sec.hasFastTransition = true;
        break;
    default:
        appendUnique(sec.akmSuites, QStringLiteral("AKM-%1").arg(type));
        break;
    }
}

void applyWpa1AkmSuite(SecurityInfo& sec, std::uint8_t b0, std::uint8_t b1, std::uint8_t b2,
                       std::uint8_t type) {
    const bool isWpaOui = (b0 == 0x00U && b1 == 0x50U && b2 == 0xF2U);
    if (!isWpaOui) {
        appendUnique(sec.akmSuites, QStringLiteral("WPA-Vendor-%1").arg(type));
        return;
    }
    switch (type) {
    case 1:
        appendUnique(sec.akmSuites, QStringLiteral("WPA-802.1X"));
        sec.hasEnterprise = true;
        break;
    case 2:
        appendUnique(sec.akmSuites, QStringLiteral("WPA-PSK"));
        break;
    default:
        appendUnique(sec.akmSuites, QStringLiteral("WPA-AKM-%1").arg(type));
        break;
    }
}

int countTwoBitStreams(std::uint16_t mcsMap) noexcept {
    int streams = 0;
    const auto bits = static_cast<unsigned>(mcsMap);
    for (int i = 0; i < 8; ++i) {
        const auto code =
            static_cast<std::uint16_t>((bits >> static_cast<unsigned>(i * 2)) & 0x03U);
        if (code != 0x03U) {
            streams = i + 1;
        }
    }
    return streams;
}

void parseRsnOrWpaBody(SecurityInfo& sec, const QByteArray& body, bool isRsn) {
    if (body.size() < 2) {
        return;
    }
    const std::uint16_t version = readLe16(body, 0);
    if (version != 1U) {
        return;
    }

    qsizetype offset = 2;
    if (offset + 4 > body.size()) {
        return;
    }
    const QString groupName = cipherSuiteName(byteAt(body, offset), byteAt(body, offset + 1),
                                              byteAt(body, offset + 2), byteAt(body, offset + 3));
    if (sec.groupCipher.isEmpty() || isRsn) {
        sec.groupCipher = groupName;
    }
    offset += 4;

    if (offset + 2 > body.size()) {
        return;
    }
    const auto pairwiseCount = static_cast<qsizetype>(readLe16(body, offset));
    offset += 2;
    if (offset + pairwiseCount * 4 > body.size()) {
        return;
    }
    for (qsizetype i = 0; i < pairwiseCount; ++i) {
        const qsizetype suiteOff = offset + i * 4;
        appendUnique(sec.pairwiseCiphers,
                     cipherSuiteName(byteAt(body, suiteOff), byteAt(body, suiteOff + 1),
                                     byteAt(body, suiteOff + 2), byteAt(body, suiteOff + 3)));
    }
    offset += pairwiseCount * 4;

    if (offset + 2 > body.size()) {
        return;
    }
    const auto akmCount = static_cast<qsizetype>(readLe16(body, offset));
    offset += 2;
    if (offset + akmCount * 4 > body.size()) {
        return;
    }
    for (qsizetype i = 0; i < akmCount; ++i) {
        const qsizetype suiteOff = offset + i * 4;
        if (isRsn) {
            applyRsnAkmSuite(sec, byteAt(body, suiteOff), byteAt(body, suiteOff + 1),
                             byteAt(body, suiteOff + 2), byteAt(body, suiteOff + 3));
        } else {
            applyWpa1AkmSuite(sec, byteAt(body, suiteOff), byteAt(body, suiteOff + 1),
                              byteAt(body, suiteOff + 2), byteAt(body, suiteOff + 3));
        }
    }
    offset += akmCount * 4;

    if (isRsn && offset + 2 <= body.size()) {
        const std::uint16_t caps = readLe16(body, offset);
        if ((caps & 0x0040U) != 0U) {
            sec.pmfRequired = true;
            sec.pmfCapable = true;
        }
        if ((caps & 0x0080U) != 0U) {
            sec.pmfCapable = true;
        }
    }
}

double estimateMaxPhyRateMbps(WifiStandard standard, ChannelWidth width, int streams,
                              double maxLegacyRateMbps) noexcept {
    const int nss = std::clamp(streams, 1, 8);
    switch (standard) {
    case WifiStandard::Wifi7_80211be: {
        // Approximate 1-stream peak rates (4096-QAM, 0.8 us GI).
        double perStream = 172.1;
        switch (width) {
        case ChannelWidth::Width20MHz:
        case ChannelWidth::Unknown:
            perStream = 172.1;
            break;
        case ChannelWidth::Width40MHz:
            perStream = 344.1;
            break;
        case ChannelWidth::Width80MHz:
            perStream = 720.6;
            break;
        case ChannelWidth::Width160MHz:
        case ChannelWidth::Width80Plus80MHz:
            perStream = 1441.2;
            break;
        case ChannelWidth::Width320MHz:
            perStream = 2882.4;
            break;
        }
        return perStream * static_cast<double>(nss);
    }
    case WifiStandard::Wifi6_80211ax:
    case WifiStandard::Wifi6E_80211ax: {
        // Approximate 1-stream HE peak rates (1024-QAM, 0.8 us GI).
        double perStream = 143.4;
        switch (width) {
        case ChannelWidth::Width20MHz:
        case ChannelWidth::Unknown:
            perStream = 143.4;
            break;
        case ChannelWidth::Width40MHz:
            perStream = 286.8;
            break;
        case ChannelWidth::Width80MHz:
            perStream = 600.5;
            break;
        case ChannelWidth::Width160MHz:
        case ChannelWidth::Width80Plus80MHz:
        case ChannelWidth::Width320MHz:
            perStream = 1201.0;
            break;
        }
        return perStream * static_cast<double>(nss);
    }
    case WifiStandard::Wifi5_80211ac: {
        // Approximate 1-stream VHT peak rates (256-QAM, SGI).
        double perStream = 86.7;
        switch (width) {
        case ChannelWidth::Width20MHz:
        case ChannelWidth::Unknown:
            perStream = 86.7;
            break;
        case ChannelWidth::Width40MHz:
            perStream = 200.0;
            break;
        case ChannelWidth::Width80MHz:
            perStream = 433.3;
            break;
        case ChannelWidth::Width160MHz:
        case ChannelWidth::Width80Plus80MHz:
        case ChannelWidth::Width320MHz:
            perStream = 866.7;
            break;
        }
        return perStream * static_cast<double>(nss);
    }
    case WifiStandard::Wifi4_80211n: {
        const double perStream = (width == ChannelWidth::Width40MHz) ? 150.0 : 72.2;
        return perStream * static_cast<double>(nss);
    }
    case WifiStandard::Wifi3_80211g:
    case WifiStandard::Wifi2_80211a:
    case WifiStandard::Wifi1_80211b:
    case WifiStandard::Unknown:
        return maxLegacyRateMbps;
    }
    return maxLegacyRateMbps;
}

} // namespace

AccessPoint parseBss(const RawBssInput& input, const OuiDatabase* ouiDb) {
    AccessPoint ap;
    const QString normalizedBssid = OuiDatabase::normalizeMac(input.bssid);
    ap.bssid = normalizedBssid.isEmpty() ? input.bssid.trimmed().toUpper() : normalizedBssid;
    ap.locallyAdministeredMac = OuiDatabase::isLocallyAdministered(ap.bssid);
    if (ouiDb != nullptr) {
        ap.vendor = ouiDb->lookup(ap.bssid);
    }

    ap.frequencyMHz = input.frequencyMHz;
    ap.band = bandFromFrequency(input.frequencyMHz);
    ap.channel = frequencyToChannel(input.frequencyMHz);
    ap.centerFreq1MHz = input.frequencyMHz;
    ap.isDfs = isDfsChannel(ap.band, ap.channel);
    ap.isPsc = (ap.band == WifiBand::Band6GHz) && is6GHzPscChannel(ap.channel);

    ap.signalDbm = input.signalDbm;
    ap.capabilityInfo = input.capabilityInfo;
    ap.beaconIntervalTu = input.beaconIntervalTu;
    ap.tsfUsec = input.tsfUsec;
    ap.seenMsAgo = input.seenMsAgo;
    ap.timestampMs = input.timestampMs;
    ap.connected = input.connected;
    ap.security.privacyBit = (input.capabilityInfo & 0x0010U) != 0U;
    ap.rawIeBlob = input.rawIes;

    bool hasHt = false;
    bool hasVht = false;
    bool hasHe = false;
    bool hasEht = false;
    bool hasRsn = false;

    int htStreams = 0;
    int vhtStreams = 0;
    int heStreams = 0;
    double maxLegacyRateMbps = 0.0;

    ChannelWidth htWidth = ChannelWidth::Unknown;
    int htCenter1 = 0;
    ChannelWidth vhtWidth = ChannelWidth::Unknown;
    int vhtCenter1 = 0;
    int vhtCenter2 = 0;
    ChannelWidth he6Width = ChannelWidth::Unknown;
    int he6Center1 = 0;
    int he6Center2 = 0;
    ChannelWidth ehtWidth = ChannelWidth::Unknown;
    int ehtCenter1 = 0;
    int ehtCenter2 = 0;

    const QByteArray& raw = input.rawIes;
    qsizetype pos = 0;
    while (pos + 2 <= raw.size()) {
        const std::uint8_t id = byteAt(raw, pos);
        const auto len = static_cast<qsizetype>(byteAt(raw, pos + 1));
        pos += 2;
        if (pos + len > raw.size()) {
            break;
        }

        const QByteArray payload = raw.mid(pos, len);
        pos += len;

        if (id == 255U) {
            if (payload.isEmpty()) {
                ap.rawIes.push_back(RawInformationElement{
                    .id = id,
                    .extId = std::nullopt,
                    .payload = {},
                });
                continue;
            }
            const std::uint8_t extId = byteAt(payload, 0);
            const QByteArray extPayload = payload.mid(1);
            ap.rawIes.push_back(RawInformationElement{
                .id = id,
                .extId = extId,
                .payload = extPayload,
            });

            if (extId == 35U && extPayload.size() >= 21) {
                hasHe = true;
                heStreams = std::max(heStreams, countTwoBitStreams(readLe16(extPayload, 17)));
            } else if (extId == 36U && extPayload.size() >= 6) {
                hasHe = true;
                const std::uint32_t params = readLe24(extPayload, 0);
                const bool vhtOpPresent = (params & 0x004000U) != 0U;
                const bool coHostedPresent = (params & 0x008000U) != 0U;
                const bool sixGHzOpPresent = (params & 0x020000U) != 0U;

                qsizetype off = 6;
                if (vhtOpPresent) {
                    off += 3;
                }
                if (coHostedPresent) {
                    off += 1;
                }
                if (sixGHzOpPresent && off + 5 <= extPayload.size()) {
                    const std::uint8_t widthBits = byteAt(extPayload, off + 1) & 0x03U;
                    const int ccfs0 = static_cast<int>(byteAt(extPayload, off + 2));
                    const int ccfs1 = static_cast<int>(byteAt(extPayload, off + 3));
                    const int freq0 = channelToFrequency(WifiBand::Band6GHz, ccfs0);
                    const int freq1 = channelToFrequency(WifiBand::Band6GHz, ccfs1);

                    switch (widthBits) {
                    case 0:
                        he6Width = ChannelWidth::Width20MHz;
                        he6Center1 = freq0 > 0 ? freq0 : input.frequencyMHz;
                        break;
                    case 1:
                        he6Width = ChannelWidth::Width40MHz;
                        he6Center1 = freq0 > 0 ? freq0 : input.frequencyMHz;
                        break;
                    case 2:
                        he6Width = ChannelWidth::Width80MHz;
                        he6Center1 = freq0 > 0 ? freq0 : input.frequencyMHz;
                        break;
                    case 3:
                        if (ccfs1 > 0 && std::abs(ccfs1 - ccfs0) == 8 && freq1 > 0) {
                            he6Width = ChannelWidth::Width160MHz;
                            he6Center1 = freq1;
                        } else if (ccfs1 > 0 && std::abs(ccfs1 - ccfs0) > 16 && freq0 > 0 &&
                                   freq1 > 0) {
                            he6Width = ChannelWidth::Width80Plus80MHz;
                            he6Center1 = freq0;
                            he6Center2 = freq1;
                        } else if (freq0 > 0) {
                            he6Width = ChannelWidth::Width160MHz;
                            he6Center1 = freq0;
                        }
                        break;
                    default:
                        break;
                    }
                }
            } else if (extId == 108U) {
                hasEht = true;
            } else if (extId == 106U && extPayload.size() >= 5) {
                hasEht = true;
                const bool opInfoPresent = (byteAt(extPayload, 0) & 0x01U) != 0U;
                if (opInfoPresent && extPayload.size() >= 8) {
                    const std::uint8_t widthBits = byteAt(extPayload, 5) & 0x07U;
                    const int ccfs0 = static_cast<int>(byteAt(extPayload, 6));
                    const int ccfs1 = static_cast<int>(byteAt(extPayload, 7));
                    const int freq0 = channelToFrequency(ap.band, ccfs0);
                    const int freq1 = channelToFrequency(ap.band, ccfs1);

                    switch (widthBits) {
                    case 0:
                        ehtWidth = ChannelWidth::Width20MHz;
                        ehtCenter1 = freq0 > 0 ? freq0 : input.frequencyMHz;
                        break;
                    case 1:
                        if (freq0 > 0) {
                            ehtWidth = ChannelWidth::Width40MHz;
                            ehtCenter1 = freq0;
                        }
                        break;
                    case 2:
                        if (freq0 > 0) {
                            ehtWidth = ChannelWidth::Width80MHz;
                            ehtCenter1 = freq0;
                        }
                        break;
                    case 3: {
                        const int chosen = freq1 > 0 ? freq1 : freq0;
                        if (chosen > 0) {
                            ehtWidth = ChannelWidth::Width160MHz;
                            ehtCenter1 = chosen;
                        }
                        break;
                    }
                    case 4: {
                        const int chosen = freq1 > 0 ? freq1 : freq0;
                        if (chosen > 0) {
                            ehtWidth = ChannelWidth::Width320MHz;
                            ehtCenter1 = chosen;
                        }
                        break;
                    }
                    default:
                        break;
                    }
                }
            }
            continue;
        }

        ap.rawIes.push_back(RawInformationElement{
            .id = id,
            .extId = std::nullopt,
            .payload = payload,
        });

        switch (id) {
        case 0U: { // SSID
            bool allZero = true;
            for (qsizetype i = 0; i < payload.size(); ++i) {
                if (byteAt(payload, i) != 0x00U) {
                    allZero = false;
                    break;
                }
            }
            if (payload.isEmpty() || allZero) {
                ap.isHidden = true;
                ap.ssid.clear();
            } else {
                ap.isHidden = false;
                ap.ssid = QString::fromUtf8(payload);
            }
            break;
        }
        case 1U:  // Supported Rates
        case 50U: // Extended Supported Rates
            for (qsizetype i = 0; i < payload.size(); ++i) {
                const std::uint8_t rateCode = byteAt(payload, i) & 0x7FU;
                if (rateCode < 120U) {
                    const double mbps = static_cast<double>(rateCode) * 0.5;
                    maxLegacyRateMbps = std::max(maxLegacyRateMbps, mbps);
                }
            }
            break;
        case 7U: // Country
            if (payload.size() >= 3) {
                const unsigned char c0 = byteAt(payload, 0);
                const unsigned char c1 = byteAt(payload, 1);
                if (((c0 >= 'A' && c0 <= 'Z') || (c0 >= 'a' && c0 <= 'z')) &&
                    ((c1 >= 'A' && c1 <= 'Z') || (c1 >= 'a' && c1 <= 'z'))) {
                    ap.countryCode = QString::fromLatin1(payload.constData(), 2).toUpper();
                }
            }
            break;
        case 11U: // BSS Load
            if (payload.size() >= 5) {
                ap.bssLoad.present = true;
                ap.bssLoad.stationCount = readLe16(payload, 0);
                ap.bssLoad.channelUtilizationRaw = byteAt(payload, 2);
                ap.bssLoad.availableAdmissionCapacity = readLe16(payload, 3);
            }
            break;
        case 45U: // HT Capabilities
            if (payload.size() >= 26) {
                hasHt = true;
                int streams = 0;
                for (qsizetype i = 0; i < 4; ++i) {
                    if (byteAt(payload, 3 + i) != 0U) {
                        streams = static_cast<int>(i + 1);
                    }
                }
                htStreams = std::max(htStreams, streams);
            }
            break;
        case 61U: // HT Operation
            if (payload.size() >= 22) {
                hasHt = true;
                const std::uint8_t opByte1 = byteAt(payload, 1);
                const std::uint8_t secondaryOffset = opByte1 & 0x03U;
                const std::uint8_t staChanWidth = (opByte1 >> 2U) & 0x01U;
                if (staChanWidth == 1U && secondaryOffset == 1U) {
                    htWidth = ChannelWidth::Width40MHz;
                    htCenter1 = input.frequencyMHz + 10;
                } else if (staChanWidth == 1U && secondaryOffset == 3U) {
                    htWidth = ChannelWidth::Width40MHz;
                    htCenter1 = input.frequencyMHz - 10;
                } else if (htWidth == ChannelWidth::Unknown) {
                    htWidth = ChannelWidth::Width20MHz;
                    htCenter1 = input.frequencyMHz;
                }
            }
            break;
        case 133U: // Cisco CCX1 (Aironet) AP Name
            if (payload.size() >= 26 && ap.routerName.isEmpty()) {
                const QString ciscoName = decodeSanitizedText(payload.mid(10, 16));
                if (!ciscoName.isEmpty()) {
                    ap.routerName = ciscoName;
                }
            }
            break;
        case 191U: // VHT Capabilities
            if (payload.size() >= 12) {
                hasVht = true;
                vhtStreams = std::max(vhtStreams, countTwoBitStreams(readLe16(payload, 4)));
            }
            break;
        case 192U: // VHT Operation
            if (payload.size() >= 5) {
                hasVht = true;
                const std::uint8_t w = byteAt(payload, 0);
                const int ccfs0 = static_cast<int>(byteAt(payload, 1));
                const int ccfs1 = static_cast<int>(byteAt(payload, 2));
                const int freq0 = channelToFrequency(ap.band, ccfs0);
                const int freq1 = channelToFrequency(ap.band, ccfs1);

                if (w == 1U) {
                    if (ccfs1 == 0 && freq0 > 0) {
                        vhtWidth = ChannelWidth::Width80MHz;
                        vhtCenter1 = freq0;
                    } else if (ccfs1 > 0 && std::abs(ccfs1 - ccfs0) == 8 && freq1 > 0) {
                        vhtWidth = ChannelWidth::Width160MHz;
                        vhtCenter1 = freq1;
                    } else if (ccfs1 > 0 && std::abs(ccfs1 - ccfs0) > 16 && freq0 > 0 &&
                               freq1 > 0) {
                        vhtWidth = ChannelWidth::Width80Plus80MHz;
                        vhtCenter1 = freq0;
                        vhtCenter2 = freq1;
                    }
                } else if (w == 2U && freq0 > 0) {
                    vhtWidth = ChannelWidth::Width160MHz;
                    vhtCenter1 = freq0;
                } else if (w == 3U && freq0 > 0 && freq1 > 0) {
                    vhtWidth = ChannelWidth::Width80Plus80MHz;
                    vhtCenter1 = freq0;
                    vhtCenter2 = freq1;
                }
            }
            break;
        case 48U: // RSN
            hasRsn = true;
            parseRsnOrWpaBody(ap.security, payload, true);
            break;
        case 244U: // RSN Extension
            if (!payload.isEmpty() && (byteAt(payload, 0) & 0x20U) != 0U) {
                ap.security.saeH2e = true;
            }
            break;
        case 221U: // Vendor Specific
            if (payload.size() >= 4) {
                const std::uint8_t o0 = byteAt(payload, 0);
                const std::uint8_t o1 = byteAt(payload, 1);
                const std::uint8_t o2 = byteAt(payload, 2);
                const std::uint8_t type = byteAt(payload, 3);
                if (o0 == 0x00U && o1 == 0x50U && o2 == 0xF2U && type == 0x01U) {
                    ap.security.hasWpa1 = true;
                    parseRsnOrWpaBody(ap.security, payload.mid(4), false);
                } else if (o0 == 0x00U && o1 == 0x50U && o2 == 0xF2U && type == 0x04U) {
                    ap.security.hasWps = true;
                    parseWpsIe(ap, payload.mid(4));
                } else if (o0 == 0x50U && o1 == 0x6FU && o2 == 0x9AU && type == 0x1CU) {
                    ap.security.hasOweTransition = true;
                }
            }
            break;
        default:
            break;
        }
    }

    if (ap.routerModel.isEmpty() && !ap.wpsModelNumber.isEmpty()) {
        ap.routerModel = ap.wpsModelNumber;
    }

    if (hasRsn && !ap.security.hasWpa2 && !ap.security.hasWpa3 && !ap.security.hasOwe) {
        ap.security.hasWpa2 = true;
    }

    // Resolve channel width and center frequencies in descending generation priority.
    if (ehtWidth != ChannelWidth::Unknown) {
        ap.channelWidth = ehtWidth;
        ap.centerFreq1MHz = ehtCenter1;
        ap.centerFreq2MHz = ehtCenter2;
    } else if (he6Width != ChannelWidth::Unknown) {
        ap.channelWidth = he6Width;
        ap.centerFreq1MHz = he6Center1;
        ap.centerFreq2MHz = he6Center2;
    } else if (vhtWidth != ChannelWidth::Unknown) {
        ap.channelWidth = vhtWidth;
        ap.centerFreq1MHz = vhtCenter1;
        ap.centerFreq2MHz = vhtCenter2;
    } else if (htWidth != ChannelWidth::Unknown) {
        ap.channelWidth = htWidth;
        ap.centerFreq1MHz = htCenter1;
    } else if (input.frequencyMHz > 0) {
        ap.channelWidth = ChannelWidth::Width20MHz;
        ap.centerFreq1MHz = input.frequencyMHz;
    }

    // Resolve Wi-Fi generation.
    if (hasEht) {
        ap.standard = WifiStandard::Wifi7_80211be;
    } else if (hasHe) {
        ap.standard = (ap.band == WifiBand::Band6GHz) ? WifiStandard::Wifi6E_80211ax
                                                      : WifiStandard::Wifi6_80211ax;
    } else if (hasVht) {
        ap.standard = WifiStandard::Wifi5_80211ac;
    } else if (hasHt) {
        ap.standard = WifiStandard::Wifi4_80211n;
    } else if (ap.band == WifiBand::Band5GHz || ap.band == WifiBand::Band6GHz) {
        ap.standard = WifiStandard::Wifi2_80211a;
    } else if (maxLegacyRateMbps > 11.0) {
        ap.standard = WifiStandard::Wifi3_80211g;
    } else if (maxLegacyRateMbps > 0.0) {
        ap.standard = WifiStandard::Wifi1_80211b;
    } else {
        ap.standard = WifiStandard::Unknown;
    }

    ap.spatialStreams = std::max({htStreams, vhtStreams, heStreams});
    ap.maxPhyRateMbps =
        estimateMaxPhyRateMbps(ap.standard, ap.channelWidth, ap.spatialStreams, maxLegacyRateMbps);

    return ap;
}

QString ieElementName(std::uint8_t id, std::optional<std::uint8_t> extId) {
    if (id == 255U && extId.has_value()) {
        switch (*extId) {
        case 35U:
            return QStringLiteral("HE Capabilities");
        case 36U:
            return QStringLiteral("HE Operation");
        case 38U:
            return QStringLiteral("MU EDCA Parameters");
        case 39U:
            return QStringLiteral("Spatial Reuse");
        case 59U:
            return QStringLiteral("HE 6 GHz Band Capabilities");
        case 106U:
            return QStringLiteral("EHT Operation");
        case 107U:
            return QStringLiteral("Multi-Link");
        case 108U:
            return QStringLiteral("EHT Capabilities");
        default:
            return QStringLiteral("Extension (%1)").arg(*extId);
        }
    }

    switch (id) {
    case 0U:
        return QStringLiteral("SSID");
    case 1U:
        return QStringLiteral("Supported Rates");
    case 3U:
        return QStringLiteral("DS Parameter Set");
    case 5U:
        return QStringLiteral("TIM");
    case 7U:
        return QStringLiteral("Country");
    case 11U:
        return QStringLiteral("BSS Load");
    case 32U:
        return QStringLiteral("Power Constraint");
    case 35U:
        return QStringLiteral("TPC Report");
    case 42U:
        return QStringLiteral("ERP");
    case 45U:
        return QStringLiteral("HT Capabilities");
    case 48U:
        return QStringLiteral("RSN");
    case 50U:
        return QStringLiteral("Extended Supported Rates");
    case 54U:
        return QStringLiteral("Mobility Domain");
    case 59U:
        return QStringLiteral("Supported Operating Classes");
    case 61U:
        return QStringLiteral("HT Operation");
    case 70U:
        return QStringLiteral("RM Enabled Capabilities");
    case 127U:
        return QStringLiteral("Extended Capabilities");
    case 133U:
        return QStringLiteral("Cisco CCX1 (AP Name)");
    case 191U:
        return QStringLiteral("VHT Capabilities");
    case 192U:
        return QStringLiteral("VHT Operation");
    case 195U:
        return QStringLiteral("Transmit Power Envelope");
    case 221U:
        return QStringLiteral("Vendor Specific");
    case 244U:
        return QStringLiteral("RSN Extension");
    case 255U:
        return QStringLiteral("Extension");
    default:
        return QStringLiteral("Element %1").arg(id);
    }
}

} // namespace linssid_ng
