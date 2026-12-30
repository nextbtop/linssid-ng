// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/export/SnapshotSerializer.hpp"

#include "core/oui/OuiDatabase.hpp"
#include "core/parser/IeParser.hpp"

#include <QJsonArray>
#include <QJsonValue>

namespace linssid_ng {

namespace {

inline constexpr const char* kSessionFormat = "linssid-ng-session";
inline constexpr int kSessionVersion = 1;

QString escapeCsvField(const QString& value) {
    bool needsQuotes = false;
    for (QChar ch : value) {
        if (ch == u',' || ch == u'"' || ch == u'\n' || ch == u'\r') {
            needsQuotes = true;
            break;
        }
    }
    if (!needsQuotes) {
        return value;
    }
    QString escaped = value;
    escaped.replace(u'"', QStringLiteral("\"\""));
    return QStringLiteral("\"%1\"").arg(escaped);
}

QString formatHexByte(std::uint32_t value) {
    return QStringLiteral("%1").arg(value & 0xFFU, 2, 16, QLatin1Char('0')).toUpper();
}

} // namespace

QString anonymizeBssid(const QString& bssid, QHash<QString, QString>& mappingCache) {
    const QString normalized = OuiDatabase::normalizeMac(bssid);
    const QString key = normalized.isEmpty() ? bssid.trimmed().toUpper() : normalized;

    const auto existing = mappingCache.constFind(key);
    if (existing != mappingCache.cend()) {
        return existing.value();
    }

    const auto index = static_cast<std::uint32_t>(mappingCache.size() + 1);
    const QString nic =
        QStringLiteral("%1:%2:%3")
            .arg(formatHexByte(index >> 16U), formatHexByte(index >> 8U), formatHexByte(index));

    QString anonymized;
    if (normalized.size() == 17) {
        anonymized = QStringLiteral("%1:%2").arg(normalized.first(8), nic);
    } else {
        anonymized = QStringLiteral("02:00:00:%1").arg(nic);
    }

    mappingCache.insert(key, anonymized);
    return anonymized;
}

QJsonObject snapshotToJson(const ScanSnapshot& snapshot, QHash<QString, QString>* anonCache) {
    QJsonObject root;
    root.insert(QStringLiteral("timestampMs"), snapshot.timestampMs);
    root.insert(QStringLiteral("interfaceName"), snapshot.interfaceName);
    root.insert(QStringLiteral("backendName"), snapshot.backendName);
    root.insert(QStringLiteral("scanDurationMs"), snapshot.scanDurationMs);

    QJsonArray apsArray;
    for (const AccessPoint& ap : snapshot.accessPoints) {
        QJsonObject obj;
        const QString outBssid =
            (anonCache != nullptr) ? anonymizeBssid(ap.bssid, *anonCache) : ap.bssid;
        obj.insert(QStringLiteral("bssid"), outBssid);
        obj.insert(QStringLiteral("ssid"), ap.ssid);
        obj.insert(QStringLiteral("isHidden"), ap.isHidden);
        obj.insert(QStringLiteral("frequencyMHz"), ap.frequencyMHz);
        obj.insert(QStringLiteral("channel"), ap.channel);
        obj.insert(QStringLiteral("centerFreq1MHz"), ap.centerFreq1MHz);
        obj.insert(QStringLiteral("centerFreq2MHz"), ap.centerFreq2MHz);
        obj.insert(QStringLiteral("band"), bandToString(ap.band));
        obj.insert(QStringLiteral("channelWidthMHz"), static_cast<int>(ap.channelWidth));
        obj.insert(QStringLiteral("standard"), wifiStandardToString(ap.standard));
        obj.insert(QStringLiteral("signalDbm"), ap.signalDbm);
        if (ap.noiseDbm.has_value()) {
            obj.insert(QStringLiteral("noiseDbm"), *ap.noiseDbm);
        }
        obj.insert(QStringLiteral("beaconIntervalTu"), static_cast<int>(ap.beaconIntervalTu));
        obj.insert(QStringLiteral("capabilityInfo"), static_cast<int>(ap.capabilityInfo));
        obj.insert(QStringLiteral("tsfUsec"), QString::number(ap.tsfUsec));
        obj.insert(QStringLiteral("seenMsAgo"), static_cast<qint64>(ap.seenMsAgo));
        obj.insert(QStringLiteral("connected"), ap.connected);
        obj.insert(QStringLiteral("vendor"), ap.vendor);
        if (!ap.routerModel.isEmpty()) {
            obj.insert(QStringLiteral("routerModel"), ap.routerModel);
        }
        if (!ap.routerName.isEmpty()) {
            obj.insert(QStringLiteral("routerName"), ap.routerName);
        }
        if (!ap.wpsManufacturer.isEmpty()) {
            obj.insert(QStringLiteral("wpsManufacturer"), ap.wpsManufacturer);
        }
        if (!ap.wpsModelNumber.isEmpty()) {
            obj.insert(QStringLiteral("wpsModelNumber"), ap.wpsModelNumber);
        }
        obj.insert(QStringLiteral("countryCode"), ap.countryCode);
        obj.insert(QStringLiteral("spatialStreams"), ap.spatialStreams);
        obj.insert(QStringLiteral("maxPhyRateMbps"), ap.maxPhyRateMbps);
        obj.insert(QStringLiteral("securitySummary"), ap.security.summary());

        if (ap.bssLoad.present) {
            QJsonObject loadObj;
            loadObj.insert(QStringLiteral("stationCount"),
                           static_cast<int>(ap.bssLoad.stationCount));
            loadObj.insert(QStringLiteral("channelUtilizationRaw"),
                           static_cast<int>(ap.bssLoad.channelUtilizationRaw));
            loadObj.insert(QStringLiteral("availableAdmissionCapacity"),
                           static_cast<int>(ap.bssLoad.availableAdmissionCapacity));
            obj.insert(QStringLiteral("bssLoad"), loadObj);
        }

        if (!ap.rawIeBlob.isEmpty()) {
            obj.insert(QStringLiteral("rawIesHex"), QString::fromLatin1(ap.rawIeBlob.toHex()));
        }

        apsArray.append(obj);
    }

    root.insert(QStringLiteral("accessPoints"), apsArray);
    return root;
}

std::optional<ScanSnapshot> snapshotFromJson(const QJsonObject& obj, const OuiDatabase* ouiDb,
                                             QString* errorOut) {
    if (!obj.contains(QStringLiteral("accessPoints")) ||
        !obj.value(QStringLiteral("accessPoints")).isArray()) {
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("Snapshot JSON is missing 'accessPoints' array.");
        }
        return std::nullopt;
    }

    ScanSnapshot snapshot;
    snapshot.timestampMs = obj.value(QStringLiteral("timestampMs")).toInteger();
    snapshot.interfaceName = obj.value(QStringLiteral("interfaceName")).toString();
    snapshot.backendName = obj.value(QStringLiteral("backendName")).toString();
    snapshot.scanDurationMs = obj.value(QStringLiteral("scanDurationMs")).toInt();

    const QJsonArray apsArray = obj.value(QStringLiteral("accessPoints")).toArray();
    snapshot.accessPoints.reserve(static_cast<std::size_t>(apsArray.size()));

    for (const QJsonValue& value : apsArray) {
        if (!value.isObject()) {
            if (errorOut != nullptr) {
                *errorOut = QStringLiteral("Snapshot access point entry must be a JSON object.");
            }
            return std::nullopt;
        }
        const QJsonObject apObj = value.toObject();
        const QString rawHex = apObj.value(QStringLiteral("rawIesHex")).toString();
        const std::uint64_t tsfUsec =
            apObj.value(QStringLiteral("tsfUsec")).toString().toULongLong();

        AccessPoint ap;
        if (!rawHex.isEmpty()) {
            RawBssInput rawInput;
            rawInput.bssid = apObj.value(QStringLiteral("bssid")).toString();
            rawInput.frequencyMHz = apObj.value(QStringLiteral("frequencyMHz")).toInt();
            rawInput.signalDbm = apObj.value(QStringLiteral("signalDbm")).toDouble(-100.0);
            rawInput.capabilityInfo =
                static_cast<std::uint16_t>(apObj.value(QStringLiteral("capabilityInfo")).toInt());
            rawInput.beaconIntervalTu =
                static_cast<std::uint16_t>(apObj.value(QStringLiteral("beaconIntervalTu")).toInt());
            rawInput.tsfUsec = tsfUsec;
            rawInput.seenMsAgo =
                static_cast<std::uint32_t>(apObj.value(QStringLiteral("seenMsAgo")).toInteger());
            rawInput.timestampMs = snapshot.timestampMs;
            rawInput.connected = apObj.value(QStringLiteral("connected")).toBool();
            rawInput.rawIes = QByteArray::fromHex(rawHex.toLatin1());
            ap = parseBss(rawInput, ouiDb);
        } else {
            const QString rawBssid = apObj.value(QStringLiteral("bssid")).toString();
            const QString normalized = OuiDatabase::normalizeMac(rawBssid);
            ap.bssid = normalized.isEmpty() ? rawBssid.trimmed().toUpper() : normalized;
            ap.locallyAdministeredMac = OuiDatabase::isLocallyAdministered(ap.bssid);
            ap.ssid = apObj.value(QStringLiteral("ssid")).toString();
            ap.isHidden = apObj.value(QStringLiteral("isHidden")).toBool(ap.ssid.isEmpty());
            ap.frequencyMHz = apObj.value(QStringLiteral("frequencyMHz")).toInt();
            ap.band = bandFromFrequency(ap.frequencyMHz);
            if (ap.band == WifiBand::Unknown) {
                ap.band = bandFromString(apObj.value(QStringLiteral("band")).toString());
            }
            ap.channel = apObj.value(QStringLiteral("channel")).toInt();
            if (ap.channel == 0) {
                ap.channel = frequencyToChannel(ap.frequencyMHz);
            }
            ap.centerFreq1MHz =
                apObj.value(QStringLiteral("centerFreq1MHz")).toInt(ap.frequencyMHz);
            ap.centerFreq2MHz = apObj.value(QStringLiteral("centerFreq2MHz")).toInt();
            ap.channelWidth =
                channelWidthFromMHz(apObj.value(QStringLiteral("channelWidthMHz")).toInt(20));
            ap.standard =
                wifiStandardFromString(apObj.value(QStringLiteral("standard")).toString());
            ap.isDfs = isDfsChannel(ap.band, ap.channel);
            ap.isPsc = (ap.band == WifiBand::Band6GHz) && is6GHzPscChannel(ap.channel);
            ap.spatialStreams = apObj.value(QStringLiteral("spatialStreams")).toInt();
            ap.maxPhyRateMbps = apObj.value(QStringLiteral("maxPhyRateMbps")).toDouble();
            ap.signalDbm = apObj.value(QStringLiteral("signalDbm")).toDouble(-100.0);
            ap.beaconIntervalTu =
                static_cast<std::uint16_t>(apObj.value(QStringLiteral("beaconIntervalTu")).toInt());
            ap.capabilityInfo =
                static_cast<std::uint16_t>(apObj.value(QStringLiteral("capabilityInfo")).toInt());
            ap.tsfUsec = tsfUsec;
            ap.seenMsAgo =
                static_cast<std::uint32_t>(apObj.value(QStringLiteral("seenMsAgo")).toInteger());
            ap.timestampMs = snapshot.timestampMs;
            ap.connected = apObj.value(QStringLiteral("connected")).toBool();
            ap.vendor = apObj.value(QStringLiteral("vendor")).toString();
            if (ap.vendor.isEmpty() && ouiDb != nullptr) {
                ap.vendor = ouiDb->lookup(ap.bssid);
            }
            ap.routerModel = apObj.value(QStringLiteral("routerModel")).toString();
            ap.routerName = apObj.value(QStringLiteral("routerName")).toString();
            ap.wpsManufacturer = apObj.value(QStringLiteral("wpsManufacturer")).toString();
            ap.wpsModelNumber = apObj.value(QStringLiteral("wpsModelNumber")).toString();
            ap.countryCode = apObj.value(QStringLiteral("countryCode")).toString();
            ap.security.privacyBit = (ap.capabilityInfo & 0x0010U) != 0U;

            const QString secSummary = apObj.value(QStringLiteral("securitySummary")).toString();
            if (secSummary.contains(QStringLiteral("OWE Transition"))) {
                ap.security.hasOweTransition = true;
            } else if (secSummary.contains(QStringLiteral("OWE"))) {
                ap.security.hasOwe = true;
            }
            if (secSummary.contains(QStringLiteral("WPA3"))) {
                ap.security.hasWpa3 = true;
            }
            if (secSummary.contains(QStringLiteral("WPA2"))) {
                ap.security.hasWpa2 = true;
            }
            if (secSummary.contains(QStringLiteral("WPA-")) ||
                secSummary.startsWith(QStringLiteral("WPA/"))) {
                ap.security.hasWpa1 = true;
            }
            if (secSummary.contains(QStringLiteral("Enterprise"))) {
                ap.security.hasEnterprise = true;
            }
            if (secSummary == QStringLiteral("WEP")) {
                ap.security.privacyBit = true;
            }

            if (apObj.contains(QStringLiteral("bssLoad")) &&
                apObj.value(QStringLiteral("bssLoad")).isObject()) {
                const QJsonObject loadObj = apObj.value(QStringLiteral("bssLoad")).toObject();
                ap.bssLoad.present = true;
                ap.bssLoad.stationCount = static_cast<std::uint16_t>(
                    loadObj.value(QStringLiteral("stationCount")).toInt());
                ap.bssLoad.channelUtilizationRaw = static_cast<std::uint8_t>(
                    loadObj.value(QStringLiteral("channelUtilizationRaw")).toInt());
                ap.bssLoad.availableAdmissionCapacity = static_cast<std::uint16_t>(
                    loadObj.value(QStringLiteral("availableAdmissionCapacity")).toInt());
            }
        }

        if (apObj.contains(QStringLiteral("noiseDbm")) &&
            apObj.value(QStringLiteral("noiseDbm")).isDouble()) {
            ap.noiseDbm = apObj.value(QStringLiteral("noiseDbm")).toDouble();
        }
        snapshot.accessPoints.push_back(std::move(ap));
    }

    return snapshot;
}

QJsonDocument sessionToJson(const std::vector<ScanSnapshot>& snapshots, bool anonymizeBssids) {
    QHash<QString, QString> anonCache;
    QJsonArray snapshotsArray;
    for (const ScanSnapshot& snapshot : snapshots) {
        snapshotsArray.append(snapshotToJson(snapshot, anonymizeBssids ? &anonCache : nullptr));
    }

    QJsonObject root;
    root.insert(QStringLiteral("format"), QString::fromLatin1(kSessionFormat));
    root.insert(QStringLiteral("version"), kSessionVersion);
    root.insert(QStringLiteral("snapshots"), snapshotsArray);
    return QJsonDocument(root);
}

std::optional<std::vector<ScanSnapshot>>
sessionFromJson(const QJsonDocument& doc, const OuiDatabase* ouiDb, QString* errorOut) {
    if (!doc.isObject()) {
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("Session JSON root must be an object.");
        }
        return std::nullopt;
    }

    const QJsonObject root = doc.object();
    const QString format = root.value(QStringLiteral("format")).toString();
    if (format != QString::fromLatin1(kSessionFormat)) {
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("Unexpected session format: '%1'.").arg(format);
        }
        return std::nullopt;
    }

    const int version = root.value(QStringLiteral("version")).toInt();
    if (version != kSessionVersion) {
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("Unsupported session version: %1.").arg(version);
        }
        return std::nullopt;
    }

    if (!root.contains(QStringLiteral("snapshots")) ||
        !root.value(QStringLiteral("snapshots")).isArray()) {
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("Session JSON is missing 'snapshots' array.");
        }
        return std::nullopt;
    }

    const QJsonArray snapshotsArray = root.value(QStringLiteral("snapshots")).toArray();
    std::vector<ScanSnapshot> snapshots;
    snapshots.reserve(static_cast<std::size_t>(snapshotsArray.size()));

    for (const QJsonValue& value : snapshotsArray) {
        if (!value.isObject()) {
            if (errorOut != nullptr) {
                *errorOut = QStringLiteral("Each session snapshot must be a JSON object.");
            }
            return std::nullopt;
        }
        auto parsed = snapshotFromJson(value.toObject(), ouiDb, errorOut);
        if (!parsed.has_value()) {
            return std::nullopt;
        }
        snapshots.push_back(std::move(*parsed));
    }

    return snapshots;
}

QString snapshotToCsv(const ScanSnapshot& snapshot) {
    QStringList lines;
    lines.reserve(static_cast<qsizetype>(snapshot.accessPoints.size()) + 1);
    lines.append(QStringLiteral(
        "SSID,BSSID,Vendor,Router_Model,Router_Name,Signal_dBm,Band,Channel,Width_MHz,"
        "Frequency_MHz,Standard,Security,BSS_Load_Pct,Stations,Max_Rate_Mbps,Country,Connected"));

    for (const AccessPoint& ap : snapshot.accessPoints) {
        const QString loadPct =
            ap.bssLoad.present ? QString::number(ap.bssLoad.channelUtilizationPercent(), 'f', 1)
                               : QString();
        const QString stations =
            ap.bssLoad.present ? QString::number(ap.bssLoad.stationCount) : QString();
        const QString widthStr = ap.channelWidth == ChannelWidth::Width80Plus80MHz
                                     ? QStringLiteral("80+80")
                                     : QString::number(channelWidthMHz(ap.channelWidth));

        const QStringList cols = {
            escapeCsvField(ap.displaySsid()),
            escapeCsvField(ap.bssid),
            escapeCsvField(ap.vendor),
            escapeCsvField(ap.routerModel),
            escapeCsvField(ap.routerName),
            QString::number(ap.signalDbm, 'f', 1),
            escapeCsvField(bandToString(ap.band)),
            QString::number(ap.channel),
            widthStr,
            QString::number(ap.frequencyMHz),
            escapeCsvField(wifiStandardToString(ap.standard)),
            escapeCsvField(ap.security.summary()),
            loadPct,
            stations,
            QString::number(ap.maxPhyRateMbps, 'f', 1),
            escapeCsvField(ap.countryCode),
            ap.connected ? QStringLiteral("true") : QStringLiteral("false"),
        };
        lines.append(cols.join(u','));
    }

    return lines.join(u'\n') + u'\n';
}

} // namespace linssid_ng
