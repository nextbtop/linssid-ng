// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/models/ScanSnapshot.hpp"

#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <optional>
#include <vector>

namespace linssid_ng {

class OuiDatabase;

[[nodiscard]] QString anonymizeBssid(const QString& bssid, QHash<QString, QString>& mappingCache);

[[nodiscard]] QJsonObject snapshotToJson(const ScanSnapshot& snapshot,
                                         QHash<QString, QString>* anonCache = nullptr);
[[nodiscard]] std::optional<ScanSnapshot> snapshotFromJson(const QJsonObject& obj,
                                                           const OuiDatabase* ouiDb = nullptr,
                                                           QString* errorOut = nullptr);

[[nodiscard]] QJsonDocument sessionToJson(const std::vector<ScanSnapshot>& snapshots,
                                          bool anonymizeBssids = false);
[[nodiscard]] std::optional<std::vector<ScanSnapshot>>
sessionFromJson(const QJsonDocument& doc, const OuiDatabase* ouiDb = nullptr,
                QString* errorOut = nullptr);

[[nodiscard]] QString snapshotToCsv(const ScanSnapshot& snapshot);

} // namespace linssid_ng
