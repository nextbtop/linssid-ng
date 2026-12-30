// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ui/ApFilterProxyModel.hpp"

#include <QWidget>

class QComboBox;
class QLineEdit;
class QMenu;
class QToolButton;

namespace linssid_ng {

class FilterBar : public QWidget {
    Q_OBJECT

  public:
    explicit FilterBar(bool persistSettings = true, QWidget* parent = nullptr);

    [[nodiscard]] FilterCriteria criteria() const;
    void setCriteria(const FilterCriteria& criteria);
    void resetFilters();
    void focusSearch();

  signals:
    void criteriaChanged(const linssid_ng::FilterCriteria& criteria);

  private:
    void emitCriteriaChanged();
    void rebuildPresetsMenu();
    void saveCurrentPreset();
    void loadPresets();
    void savePresets() const;

    struct SavedPreset {
        QString name;
        FilterCriteria criteria;
    };

    bool m_persistSettings = true;
    QLineEdit* m_searchEdit = nullptr;
    QToolButton* m_band24Btn = nullptr;
    QToolButton* m_band5Btn = nullptr;
    QToolButton* m_band6Btn = nullptr;
    QComboBox* m_securityCombo = nullptr;
    QLineEdit* m_channelEdit = nullptr;
    QToolButton* m_hideStaleBtn = nullptr;
    QToolButton* m_presetsBtn = nullptr;
    QMenu* m_presetsMenu = nullptr;
    std::vector<SavedPreset> m_presets;
};

} // namespace linssid_ng
