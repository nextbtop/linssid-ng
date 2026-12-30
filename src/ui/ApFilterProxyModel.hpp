// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QSet>
#include <QSortFilterProxyModel>
#include <QString>
#include <QStringList>
#include <cstdint>

namespace linssid_ng {

enum class SecurityFilter : std::uint8_t {
    All = 0,
    Open,
    WepWpa,
    Wpa2,
    Wpa3OrOwe,
    Enterprise,
};

struct FilterCriteria {
    QString searchText;
    bool show24GHz = true;
    bool show5GHz = true;
    bool show6GHz = true;
    SecurityFilter security = SecurityFilter::All;
    QString channelSpec;
    bool hideStale = false;

    bool operator==(const FilterCriteria&) const = default;
};

class ApFilterProxyModel : public QSortFilterProxyModel {
    Q_OBJECT

  public:
    explicit ApFilterProxyModel(QObject* parent = nullptr);

    void setCriteria(const FilterCriteria& criteria);
    [[nodiscard]] const FilterCriteria& criteria() const noexcept;
    [[nodiscard]] QStringList visibleBssids() const;

  protected:
    [[nodiscard]] bool filterAcceptsRow(int sourceRow,
                                        const QModelIndex& sourceParent) const override;

  private:
    void rebuildChannelSet();

    FilterCriteria m_criteria;
    QSet<int> m_allowedChannels;
    bool m_hasChannelFilter = false;
};

} // namespace linssid_ng
