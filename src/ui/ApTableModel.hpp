// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/models/ScanSnapshot.hpp"

#include <QAbstractTableModel>
#include <QColor>
#include <QHash>
#include <QString>
#include <QStringList>
#include <cstddef>
#include <deque>
#include <vector>

namespace linssid_ng {

struct SignalSample {
    qint64 timestampMs = 0;
    double signalDbm = -100.0;
};

struct TrackedAccessPoint {
    AccessPoint ap;
    bool plotEnabled = true;
    QColor color;
    qint64 firstSeenMs = 0;
    qint64 lastSeenMs = 0;
    double minSignalDbm = 0.0;
    double maxSignalDbm = -100.0;
    bool stale = false;
    int missedScans = 0;
    std::deque<SignalSample> history;
};

struct SummaryStats {
    int total = 0;
    int active = 0;
    int hidden = 0;
    int open = 0;
    int band24 = 0;
    int band5 = 0;
    int band6 = 0;
};

enum class ApColumn : int {
    Plot = 0,
    Ssid,
    Bssid,
    Vendor,
    RouterModel,
    RouterName,
    Signal,
    Band,
    Channel,
    Frequency,
    Standard,
    Security,
    BssLoad,
    Stations,
    MaxRate,
    Country,
    LastSeen,
    FirstSeen,
    Count,
};

enum ApDataRole : int {
    SortRole = Qt::UserRole + 1,
    BssidRole,
    SignalDbmRole,
    ConnectedRole,
    StaleRole,
    ColorRole,
};

class ApTableModel : public QAbstractTableModel {
    Q_OBJECT

  public:
    explicit ApTableModel(QObject* parent = nullptr);

    void ingestSnapshot(const ScanSnapshot& snapshot);
    void clear();
    void setAllPlotEnabled(bool enabled);
    void setPlotEnabledForBssids(const QStringList& bssids, bool enabled);
    void setDarkBackground(bool dark);
    void setStaleThresholdMs(qint64 ms) noexcept;

    [[nodiscard]] const TrackedAccessPoint* findByBssid(const QString& bssid) const;
    [[nodiscard]] const TrackedAccessPoint* entryAt(int row) const;
    [[nodiscard]] const std::vector<TrackedAccessPoint>& entries() const noexcept;
    [[nodiscard]] SummaryStats summaryStats() const noexcept;

    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QVariant headerData(int section, Qt::Orientation orientation,
                                      int role = Qt::DisplayRole) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index,
                                int role = Qt::DisplayRole) const override;
    [[nodiscard]] Qt::ItemFlags flags(const QModelIndex& index) const override;
    bool setData(const QModelIndex& index, const QVariant& value, int role = Qt::EditRole) override;

  signals:
    void plotSelectionChanged();
    void snapshotIngested();

  private:
    void pruneHistory(TrackedAccessPoint& tracked, qint64 nowMs) const;
    QIcon colorSwatchIcon(const QColor& color) const;

    std::vector<TrackedAccessPoint> m_entries;
    QHash<QString, std::size_t> m_rowByBssid;
    bool m_darkBackground = false;
    qint64 m_staleThresholdMs = 30000;
};

} // namespace linssid_ng
