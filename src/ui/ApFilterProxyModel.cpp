// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ApFilterProxyModel.hpp"

#include "ui/ApTableModel.hpp"

#include <QtGlobal>

namespace linssid_ng {

namespace {

bool matchesSecurityFilter(const SecurityInfo& sec, SecurityFilter filter) {
    switch (filter) {
    case SecurityFilter::All:
        return true;
    case SecurityFilter::Open:
        return sec.summary() == QLatin1String("Open");
    case SecurityFilter::WepWpa: {
        const QString s = sec.summary();
        return s == QLatin1String("WEP") || sec.hasWpa1;
    }
    case SecurityFilter::Wpa2:
        return sec.hasWpa2;
    case SecurityFilter::Wpa3OrOwe:
        return sec.hasWpa3 || sec.hasOwe || sec.hasOweTransition;
    case SecurityFilter::Enterprise:
        return sec.hasEnterprise;
    }
    return true;
}

} // namespace

ApFilterProxyModel::ApFilterProxyModel(QObject* parent) : QSortFilterProxyModel(parent) {
    setSortRole(ApDataRole::SortRole);
    setDynamicSortFilter(true);
    setSortCaseSensitivity(Qt::CaseInsensitive);
}

void ApFilterProxyModel::setCriteria(const FilterCriteria& criteria) {
    if (m_criteria == criteria) {
        return;
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    beginFilterChange();
    m_criteria = criteria;
    rebuildChannelSet();
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
    m_criteria = criteria;
    rebuildChannelSet();
    invalidateFilter();
#endif
}

const FilterCriteria& ApFilterProxyModel::criteria() const noexcept {
    return m_criteria;
}

QStringList ApFilterProxyModel::visibleBssids() const {
    QStringList bssids;
    const int rows = rowCount();
    bssids.reserve(rows);
    for (int row = 0; row < rows; ++row) {
        bssids.append(index(row, 0).data(ApDataRole::BssidRole).toString());
    }
    return bssids;
}

void ApFilterProxyModel::rebuildChannelSet() {
    m_allowedChannels.clear();
    m_hasChannelFilter = false;

    const QString trimmed = m_criteria.channelSpec.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }

    const QStringList tokens = trimmed.split(u',', Qt::SkipEmptyParts);
    for (const QString& rawToken : tokens) {
        const QString token = rawToken.trimmed();
        const qsizetype dashPos = token.indexOf(u'-');
        if (dashPos > 0) {
            bool okStart = false;
            bool okEnd = false;
            const int start = token.left(dashPos).trimmed().toInt(&okStart);
            const int end = token.mid(dashPos + 1).trimmed().toInt(&okEnd);
            if (okStart && okEnd && start > 0 && end >= start && (end - start) <= 250) {
                for (int ch = start; ch <= end; ++ch) {
                    m_allowedChannels.insert(ch);
                }
                m_hasChannelFilter = true;
            }
        } else {
            bool ok = false;
            const int ch = token.toInt(&ok);
            if (ok && ch > 0) {
                m_allowedChannels.insert(ch);
                m_hasChannelFilter = true;
            }
        }
    }
}

bool ApFilterProxyModel::filterAcceptsRow(int sourceRow,
                                          const QModelIndex& /*sourceParent*/) const {
    const auto* apModel = qobject_cast<const ApTableModel*>(sourceModel());
    if (apModel == nullptr) {
        return true;
    }
    const TrackedAccessPoint* tracked = apModel->entryAt(sourceRow);
    if (tracked == nullptr) {
        return false;
    }
    const AccessPoint& ap = tracked->ap;

    if (m_criteria.hideStale && tracked->stale) {
        return false;
    }

    switch (ap.band) {
    case WifiBand::Band24GHz:
        if (!m_criteria.show24GHz) {
            return false;
        }
        break;
    case WifiBand::Band5GHz:
        if (!m_criteria.show5GHz) {
            return false;
        }
        break;
    case WifiBand::Band6GHz:
        if (!m_criteria.show6GHz) {
            return false;
        }
        break;
    case WifiBand::Unknown:
        break;
    }

    if (!matchesSecurityFilter(ap.security, m_criteria.security)) {
        return false;
    }

    if (m_hasChannelFilter && !m_allowedChannels.contains(ap.channel)) {
        return false;
    }

    const QString needle = m_criteria.searchText.trimmed();
    if (!needle.isEmpty()) {
        const bool matched =
            ap.ssid.contains(needle, Qt::CaseInsensitive) ||
            ap.displaySsid().contains(needle, Qt::CaseInsensitive) ||
            ap.bssid.contains(needle, Qt::CaseInsensitive) ||
            ap.vendor.contains(needle, Qt::CaseInsensitive) ||
            ap.routerModel.contains(needle, Qt::CaseInsensitive) ||
            ap.routerName.contains(needle, Qt::CaseInsensitive) ||
            ap.security.summary().contains(needle, Qt::CaseInsensitive) ||
            wifiStandardToString(ap.standard).contains(needle, Qt::CaseInsensitive) ||
            QString::number(ap.channel) == needle;
        if (!matched) {
            return false;
        }
    }

    return true;
}

} // namespace linssid_ng
