// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ApTableModel.hpp"

#include "ui/ApColorPalette.hpp"

#include <QDateTime>
#include <QFont>
#include <QFontDatabase>
#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QSet>
#include <algorithm>

namespace linssid_ng {

namespace {

inline constexpr qint64 kMaxHistoryWindowMs = 15LL * 60LL * 1000LL;
inline constexpr std::size_t kMaxHistorySamples = 900U;
inline constexpr int kStaleMissedScansThreshold = 2;

QString formatTimestamp(qint64 epochMs) {
    if (epochMs <= 0) {
        return QStringLiteral("-");
    }
    return QDateTime::fromMSecsSinceEpoch(epochMs).toString(QStringLiteral("HH:mm:ss"));
}

QString columnTitle(ApColumn col) {
    switch (col) {
    case ApColumn::Plot:
        return QStringLiteral("Plot");
    case ApColumn::Ssid:
        return QStringLiteral("SSID");
    case ApColumn::Bssid:
        return QStringLiteral("BSSID");
    case ApColumn::Vendor:
        return QStringLiteral("Vendor");
    case ApColumn::RouterModel:
        return QStringLiteral("Router Model");
    case ApColumn::RouterName:
        return QStringLiteral("Router Name");
    case ApColumn::Signal:
        return QStringLiteral("Signal");
    case ApColumn::Band:
        return QStringLiteral("Band");
    case ApColumn::Channel:
        return QStringLiteral("Channel");
    case ApColumn::Frequency:
        return QStringLiteral("Frequency");
    case ApColumn::Standard:
        return QStringLiteral("Standard");
    case ApColumn::Security:
        return QStringLiteral("Security");
    case ApColumn::BssLoad:
        return QStringLiteral("BSS Load");
    case ApColumn::Stations:
        return QStringLiteral("Stations");
    case ApColumn::MaxRate:
        return QStringLiteral("Max Rate");
    case ApColumn::Country:
        return QStringLiteral("Country");
    case ApColumn::LastSeen:
        return QStringLiteral("Last Seen");
    case ApColumn::FirstSeen:
        return QStringLiteral("First Seen");
    case ApColumn::Count:
        return {};
    }
    return {};
}

} // namespace

ApTableModel::ApTableModel(QObject* parent) : QAbstractTableModel(parent) {}

void ApTableModel::ingestSnapshot(const ScanSnapshot& snapshot) {
    const qint64 nowMs =
        snapshot.timestampMs > 0 ? snapshot.timestampMs : QDateTime::currentMSecsSinceEpoch();

    QSet<QString> seenInSnapshot;
    seenInSnapshot.reserve(static_cast<qsizetype>(snapshot.accessPoints.size()));

    std::vector<TrackedAccessPoint> toInsert;
    toInsert.reserve(snapshot.accessPoints.size());

    int minChangedRow = static_cast<int>(m_entries.size());
    int maxChangedRow = -1;

    for (const AccessPoint& ap : snapshot.accessPoints) {
        if (ap.bssid.isEmpty()) {
            continue;
        }
        seenInSnapshot.insert(ap.bssid);

        const auto existingIt = m_rowByBssid.constFind(ap.bssid);
        if (existingIt != m_rowByBssid.cend()) {
            const std::size_t idx = existingIt.value();
            TrackedAccessPoint& tracked = m_entries[idx];
            tracked.ap = ap;
            tracked.lastSeenMs = nowMs;
            tracked.minSignalDbm = std::min(tracked.minSignalDbm, ap.signalDbm);
            tracked.maxSignalDbm = std::max(tracked.maxSignalDbm, ap.signalDbm);
            tracked.stale = false;
            tracked.missedScans = 0;
            tracked.history.push_back(SignalSample{
                .timestampMs = nowMs,
                .signalDbm = ap.signalDbm,
            });
            pruneHistory(tracked, nowMs);

            const int row = static_cast<int>(idx);
            minChangedRow = std::min(minChangedRow, row);
            maxChangedRow = std::max(maxChangedRow, row);
        } else {
            TrackedAccessPoint tracked;
            tracked.ap = ap;
            tracked.plotEnabled = true;
            tracked.color = colorForBssid(ap.bssid, m_darkBackground);
            tracked.firstSeenMs = nowMs;
            tracked.lastSeenMs = nowMs;
            tracked.minSignalDbm = ap.signalDbm;
            tracked.maxSignalDbm = ap.signalDbm;
            tracked.stale = false;
            tracked.missedScans = 0;
            tracked.history.push_back(SignalSample{
                .timestampMs = nowMs,
                .signalDbm = ap.signalDbm,
            });
            toInsert.push_back(std::move(tracked));
        }
    }

    for (std::size_t idx = 0; idx < m_entries.size(); ++idx) {
        TrackedAccessPoint& tracked = m_entries[idx];
        if (seenInSnapshot.contains(tracked.ap.bssid)) {
            continue;
        }
        const bool wasStale = tracked.stale;
        ++tracked.missedScans;
        if (tracked.missedScans >= kStaleMissedScansThreshold ||
            (nowMs - tracked.lastSeenMs) >= m_staleThresholdMs) {
            tracked.stale = true;
        }
        if (tracked.stale != wasStale) {
            const int row = static_cast<int>(idx);
            minChangedRow = std::min(minChangedRow, row);
            maxChangedRow = std::max(maxChangedRow, row);
        }
    }

    if (maxChangedRow >= minChangedRow) {
        emit dataChanged(index(minChangedRow, 0),
                         index(maxChangedRow, static_cast<int>(ApColumn::Count) - 1));
    }

    if (!toInsert.empty()) {
        const int firstNewRow = static_cast<int>(m_entries.size());
        const int lastNewRow = firstNewRow + static_cast<int>(toInsert.size()) - 1;
        beginInsertRows(QModelIndex(), firstNewRow, lastNewRow);
        for (TrackedAccessPoint& tracked : toInsert) {
            const std::size_t newIdx = m_entries.size();
            m_rowByBssid.insert(tracked.ap.bssid, newIdx);
            m_entries.push_back(std::move(tracked));
        }
        endInsertRows();
    }

    emit snapshotIngested();
}

void ApTableModel::clear() {
    if (m_entries.empty()) {
        return;
    }
    beginResetModel();
    m_entries.clear();
    m_rowByBssid.clear();
    endResetModel();
    emit plotSelectionChanged();
}

void ApTableModel::setAllPlotEnabled(bool enabled) {
    if (m_entries.empty()) {
        return;
    }
    bool changed = false;
    for (TrackedAccessPoint& tracked : m_entries) {
        if (tracked.plotEnabled != enabled) {
            tracked.plotEnabled = enabled;
            changed = true;
        }
    }
    if (changed) {
        emit dataChanged(
            index(0, static_cast<int>(ApColumn::Plot)),
            index(static_cast<int>(m_entries.size()) - 1, static_cast<int>(ApColumn::Plot)),
            {Qt::CheckStateRole, SortRole});
        emit plotSelectionChanged();
    }
}

void ApTableModel::setPlotEnabledForBssids(const QStringList& bssids, bool enabled) {
    bool changed = false;
    for (const QString& bssid : bssids) {
        const auto it = m_rowByBssid.constFind(bssid);
        if (it == m_rowByBssid.cend()) {
            continue;
        }
        TrackedAccessPoint& tracked = m_entries[it.value()];
        if (tracked.plotEnabled != enabled) {
            tracked.plotEnabled = enabled;
            const int row = static_cast<int>(it.value());
            emit dataChanged(index(row, static_cast<int>(ApColumn::Plot)),
                             index(row, static_cast<int>(ApColumn::Plot)),
                             {Qt::CheckStateRole, SortRole});
            changed = true;
        }
    }
    if (changed) {
        emit plotSelectionChanged();
    }
}

void ApTableModel::setDarkBackground(bool dark) {
    if (m_darkBackground == dark) {
        return;
    }
    m_darkBackground = dark;
    for (TrackedAccessPoint& tracked : m_entries) {
        tracked.color = colorForBssid(tracked.ap.bssid, m_darkBackground);
    }
    if (!m_entries.empty()) {
        emit dataChanged(
            index(0, static_cast<int>(ApColumn::Plot)),
            index(static_cast<int>(m_entries.size()) - 1, static_cast<int>(ApColumn::Plot)),
            {Qt::DecorationRole, ColorRole});
    }
}

void ApTableModel::setStaleThresholdMs(qint64 ms) noexcept {
    m_staleThresholdMs = std::max<qint64>(1000, ms);
}

const TrackedAccessPoint* ApTableModel::findByBssid(const QString& bssid) const {
    const auto it = m_rowByBssid.constFind(bssid);
    if (it == m_rowByBssid.cend()) {
        return nullptr;
    }
    return &m_entries[it.value()];
}

const TrackedAccessPoint* ApTableModel::entryAt(int row) const {
    if (row < 0 || static_cast<std::size_t>(row) >= m_entries.size()) {
        return nullptr;
    }
    return &m_entries[static_cast<std::size_t>(row)];
}

const std::vector<TrackedAccessPoint>& ApTableModel::entries() const noexcept {
    return m_entries;
}

SummaryStats ApTableModel::summaryStats() const noexcept {
    SummaryStats stats;
    stats.total = static_cast<int>(m_entries.size());
    for (const TrackedAccessPoint& tracked : m_entries) {
        if (!tracked.stale) {
            ++stats.active;
        }
        if (tracked.ap.isHidden || tracked.ap.ssid.isEmpty()) {
            ++stats.hidden;
        }
        const QString sec = tracked.ap.security.summary();
        if (sec == QLatin1String("Open")) {
            ++stats.open;
        }
        switch (tracked.ap.band) {
        case WifiBand::Band24GHz:
            ++stats.band24;
            break;
        case WifiBand::Band5GHz:
            ++stats.band5;
            break;
        case WifiBand::Band6GHz:
            ++stats.band6;
            break;
        case WifiBand::Unknown:
            break;
        }
    }
    return stats;
}

int ApTableModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(m_entries.size());
}

int ApTableModel::columnCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(ApColumn::Count);
}

QVariant ApTableModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return {};
    }
    if (section < 0 || section >= static_cast<int>(ApColumn::Count)) {
        return {};
    }
    return columnTitle(static_cast<ApColumn>(section));
}

QVariant ApTableModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 ||
        static_cast<std::size_t>(index.row()) >= m_entries.size()) {
        return {};
    }

    const TrackedAccessPoint& tracked = m_entries[static_cast<std::size_t>(index.row())];
    const AccessPoint& ap = tracked.ap;
    const auto col = static_cast<ApColumn>(index.column());

    switch (role) {
    case BssidRole:
        return ap.bssid;
    case SignalDbmRole:
        return ap.signalDbm;
    case ConnectedRole:
        return ap.connected;
    case StaleRole:
        return tracked.stale;
    case ColorRole:
        return tracked.color;
    case Qt::CheckStateRole:
        if (col == ApColumn::Plot) {
            return tracked.plotEnabled ? Qt::Checked : Qt::Unchecked;
        }
        return {};
    case Qt::DecorationRole:
        if (col == ApColumn::Plot) {
            return colorSwatchIcon(tracked.color);
        }
        return {};
    case Qt::FontRole:
        if (col == ApColumn::Bssid) {
            return QFontDatabase::systemFont(QFontDatabase::FixedFont);
        }
        if (col == ApColumn::Ssid && (ap.connected || ap.isHidden)) {
            QFont font;
            if (ap.connected) {
                font.setBold(true);
            }
            if (ap.isHidden) {
                font.setItalic(true);
            }
            return font;
        }
        if (col == ApColumn::Vendor && ap.vendor.isEmpty() && ap.locallyAdministeredMac) {
            QFont font;
            font.setItalic(true);
            return font;
        }
        return {};
    case Qt::ForegroundRole:
        if (tracked.stale) {
            return QColor(m_darkBackground ? 0x94A3B8 : 0x64748B);
        }
        return {};
    case Qt::TextAlignmentRole:
        switch (col) {
        case ApColumn::Signal:
        case ApColumn::Frequency:
        case ApColumn::BssLoad:
        case ApColumn::Stations:
        case ApColumn::MaxRate:
            return QVariant::fromValue(static_cast<int>(Qt::AlignRight | Qt::AlignVCenter));
        case ApColumn::Plot:
        case ApColumn::Band:
        case ApColumn::Country:
        case ApColumn::LastSeen:
        case ApColumn::FirstSeen:
            return QVariant::fromValue(static_cast<int>(Qt::AlignCenter));
        default:
            return QVariant::fromValue(static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter));
        }
    case Qt::ToolTipRole:
        if (col == ApColumn::Ssid && ap.connected) {
            return tr("Currently connected access point");
        }
        if (col == ApColumn::Vendor && ap.vendor.isEmpty() && ap.locallyAdministeredMac) {
            return tr("Locally administered / randomized MAC address");
        }
        if (col == ApColumn::RouterModel &&
            (!ap.routerModel.isEmpty() || !ap.wpsModelNumber.isEmpty() ||
             !ap.routerName.isEmpty() || !ap.wpsManufacturer.isEmpty())) {
            QStringList lines;
            if (!ap.routerModel.isEmpty()) {
                lines.append(tr("Model: %1").arg(ap.routerModel));
            }
            if (!ap.wpsModelNumber.isEmpty() && ap.wpsModelNumber != ap.routerModel) {
                lines.append(tr("Model Number: %1").arg(ap.wpsModelNumber));
            }
            if (!ap.routerName.isEmpty()) {
                lines.append(tr("Router Name: %1").arg(ap.routerName));
            }
            if (!ap.wpsManufacturer.isEmpty()) {
                lines.append(tr("Manufacturer: %1").arg(ap.wpsManufacturer));
            }
            return lines.join(u'\n');
        }
        if (tracked.stale) {
            return tr("Stale — missed %1 scan(s)").arg(tracked.missedScans);
        }
        return {};
    case Qt::DisplayRole:
        switch (col) {
        case ApColumn::Plot:
            return {};
        case ApColumn::Ssid:
            return ap.connected ? QStringLiteral("● %1").arg(ap.displaySsid()) : ap.displaySsid();
        case ApColumn::Bssid:
            return ap.bssid;
        case ApColumn::Vendor:
            if (!ap.vendor.isEmpty()) {
                return ap.vendor;
            }
            if (ap.locallyAdministeredMac) {
                return tr("Private / Randomized");
            }
            return QStringLiteral("-");
        case ApColumn::RouterModel:
            return ap.routerModel.isEmpty() ? QStringLiteral("-") : ap.routerModel;
        case ApColumn::RouterName:
            return ap.routerName.isEmpty() ? QStringLiteral("-") : ap.routerName;
        case ApColumn::Signal:
            return QStringLiteral("%1 dBm").arg(QString::number(ap.signalDbm, 'f', 1));
        case ApColumn::Band:
            return bandToString(ap.band);
        case ApColumn::Channel:
            return ap.formattedChannel();
        case ApColumn::Frequency:
            return ap.frequencyMHz > 0 ? QStringLiteral("%1 MHz").arg(ap.frequencyMHz)
                                       : QStringLiteral("-");
        case ApColumn::Standard:
            return wifiStandardToString(ap.standard);
        case ApColumn::Security:
            return ap.security.summary();
        case ApColumn::BssLoad:
            return ap.bssLoad.present ? QStringLiteral("%1%").arg(QString::number(
                                            ap.bssLoad.channelUtilizationPercent(), 'f', 0))
                                      : QStringLiteral("-");
        case ApColumn::Stations:
            return ap.bssLoad.present ? QString::number(ap.bssLoad.stationCount)
                                      : QStringLiteral("-");
        case ApColumn::MaxRate:
            return ap.maxPhyRateMbps > 0.0
                       ? QStringLiteral("%1 Mbps").arg(QString::number(ap.maxPhyRateMbps, 'f', 0))
                       : QStringLiteral("-");
        case ApColumn::Country:
            return ap.countryCode.isEmpty() ? QStringLiteral("-") : ap.countryCode;
        case ApColumn::LastSeen:
            return formatTimestamp(tracked.lastSeenMs);
        case ApColumn::FirstSeen:
            return formatTimestamp(tracked.firstSeenMs);
        case ApColumn::Count:
            return {};
        }
        return {};
    case SortRole:
        switch (col) {
        case ApColumn::Plot:
            return tracked.plotEnabled ? 1 : 0;
        case ApColumn::Ssid:
            return ap.displaySsid().toLower();
        case ApColumn::Bssid:
            return ap.bssid;
        case ApColumn::Vendor:
            return ap.vendor.toLower();
        case ApColumn::RouterModel:
            return ap.routerModel.toLower();
        case ApColumn::RouterName:
            return ap.routerName.toLower();
        case ApColumn::Signal:
            return ap.signalDbm;
        case ApColumn::Band:
            return static_cast<int>(ap.band);
        case ApColumn::Channel:
            return ap.channel;
        case ApColumn::Frequency:
            return ap.frequencyMHz;
        case ApColumn::Standard:
            return static_cast<int>(ap.standard);
        case ApColumn::Security:
            return ap.security.summary().toLower();
        case ApColumn::BssLoad:
            return ap.bssLoad.present ? ap.bssLoad.channelUtilizationPercent() : -1.0;
        case ApColumn::Stations:
            return ap.bssLoad.present ? static_cast<int>(ap.bssLoad.stationCount) : -1;
        case ApColumn::MaxRate:
            return ap.maxPhyRateMbps;
        case ApColumn::Country:
            return ap.countryCode;
        case ApColumn::LastSeen:
            return tracked.lastSeenMs;
        case ApColumn::FirstSeen:
            return tracked.firstSeenMs;
        case ApColumn::Count:
            return {};
        }
        return {};
    default:
        return {};
    }
}

Qt::ItemFlags ApTableModel::flags(const QModelIndex& index) const {
    if (!index.isValid()) {
        return Qt::NoItemFlags;
    }
    Qt::ItemFlags itemFlags = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
    if (static_cast<ApColumn>(index.column()) == ApColumn::Plot) {
        itemFlags |= Qt::ItemIsUserCheckable;
    }
    return itemFlags;
}

bool ApTableModel::setData(const QModelIndex& index, const QVariant& value, int role) {
    if (!index.isValid() || index.row() < 0 ||
        static_cast<std::size_t>(index.row()) >= m_entries.size()) {
        return false;
    }
    if (static_cast<ApColumn>(index.column()) != ApColumn::Plot || role != Qt::CheckStateRole) {
        return false;
    }

    const bool enabled = (value.toInt() == Qt::Checked);
    TrackedAccessPoint& tracked = m_entries[static_cast<std::size_t>(index.row())];
    if (tracked.plotEnabled == enabled) {
        return false;
    }
    tracked.plotEnabled = enabled;
    emit dataChanged(index, index, {Qt::CheckStateRole, SortRole});
    emit plotSelectionChanged();
    return true;
}

void ApTableModel::pruneHistory(TrackedAccessPoint& tracked, qint64 nowMs) const {
    const qint64 cutoff = nowMs - kMaxHistoryWindowMs;
    while (!tracked.history.empty() && tracked.history.front().timestampMs < cutoff) {
        tracked.history.pop_front();
    }
    while (tracked.history.size() > kMaxHistorySamples) {
        tracked.history.pop_front();
    }
}

QIcon ApTableModel::colorSwatchIcon(const QColor& color) const {
    QPixmap pixmap(12, 12);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(color.darker(125));
    painter.setBrush(color);
    painter.drawRoundedRect(1, 1, 10, 10, 2, 2);
    return QIcon(pixmap);
}

} // namespace linssid_ng
