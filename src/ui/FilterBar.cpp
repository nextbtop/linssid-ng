// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/FilterBar.hpp"

#include <QAction>
#include <QComboBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QSettings>
#include <QSignalBlocker>
#include <QToolButton>

namespace linssid_ng {

FilterBar::FilterBar(bool persistSettings, QWidget* parent)
    : QWidget(parent), m_persistSettings(persistSettings) {
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(6, 4, 6, 4);
    layout->setSpacing(6);

    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->setPlaceholderText(tr("Filter SSID, BSSID, vendor, model, security..."));
    m_searchEdit->setMinimumWidth(190);
    layout->addWidget(m_searchEdit, 1);

    auto makeBandButton = [this](const QString& label) {
        auto* btn = new QToolButton(this);
        btn->setText(label);
        btn->setCheckable(true);
        btn->setChecked(true);
        return btn;
    };
    m_band24Btn = makeBandButton(tr("2.4 GHz"));
    m_band5Btn = makeBandButton(tr("5 GHz"));
    m_band6Btn = makeBandButton(tr("6 GHz"));
    layout->addWidget(m_band24Btn);
    layout->addWidget(m_band5Btn);
    layout->addWidget(m_band6Btn);

    m_securityCombo = new QComboBox(this);
    m_securityCombo->addItem(tr("All Security"), static_cast<int>(SecurityFilter::All));
    m_securityCombo->addItem(tr("Open"), static_cast<int>(SecurityFilter::Open));
    m_securityCombo->addItem(tr("WEP / WPA"), static_cast<int>(SecurityFilter::WepWpa));
    m_securityCombo->addItem(tr("WPA2"), static_cast<int>(SecurityFilter::Wpa2));
    m_securityCombo->addItem(tr("WPA3 / OWE"), static_cast<int>(SecurityFilter::Wpa3OrOwe));
    m_securityCombo->addItem(tr("Enterprise"), static_cast<int>(SecurityFilter::Enterprise));
    layout->addWidget(m_securityCombo);

    m_channelEdit = new QLineEdit(this);
    m_channelEdit->setClearButtonEnabled(true);
    m_channelEdit->setPlaceholderText(tr("Ch: 1,6,11"));
    m_channelEdit->setMaximumWidth(115);
    m_channelEdit->setToolTip(tr("Comma-separated channels or ranges, e.g. 1,6,11 or 36-48"));
    layout->addWidget(m_channelEdit);

    m_hideStaleBtn = new QToolButton(this);
    m_hideStaleBtn->setText(tr("Hide Stale"));
    m_hideStaleBtn->setCheckable(true);
    layout->addWidget(m_hideStaleBtn);

    m_presetsBtn = new QToolButton(this);
    m_presetsBtn->setText(tr("Presets"));
    m_presetsBtn->setPopupMode(QToolButton::InstantPopup);
    m_presetsMenu = new QMenu(m_presetsBtn);
    m_presetsBtn->setMenu(m_presetsMenu);
    layout->addWidget(m_presetsBtn);

    auto* resetBtn = new QToolButton(this);
    resetBtn->setText(tr("Reset"));
    layout->addWidget(resetBtn);

    connect(m_searchEdit, &QLineEdit::textChanged, this, &FilterBar::emitCriteriaChanged);
    connect(m_band24Btn, &QToolButton::toggled, this, &FilterBar::emitCriteriaChanged);
    connect(m_band5Btn, &QToolButton::toggled, this, &FilterBar::emitCriteriaChanged);
    connect(m_band6Btn, &QToolButton::toggled, this, &FilterBar::emitCriteriaChanged);
    connect(m_securityCombo, &QComboBox::currentIndexChanged, this,
            &FilterBar::emitCriteriaChanged);
    connect(m_channelEdit, &QLineEdit::textChanged, this, &FilterBar::emitCriteriaChanged);
    connect(m_hideStaleBtn, &QToolButton::toggled, this, &FilterBar::emitCriteriaChanged);
    connect(resetBtn, &QToolButton::clicked, this, &FilterBar::resetFilters);

    loadPresets();
    rebuildPresetsMenu();
}

FilterCriteria FilterBar::criteria() const {
    FilterCriteria c;
    c.searchText = m_searchEdit->text();
    c.show24GHz = m_band24Btn->isChecked();
    c.show5GHz = m_band5Btn->isChecked();
    c.show6GHz = m_band6Btn->isChecked();
    c.security = static_cast<SecurityFilter>(m_securityCombo->currentData().toInt());
    c.channelSpec = m_channelEdit->text();
    c.hideStale = m_hideStaleBtn->isChecked();
    return c;
}

void FilterBar::setCriteria(const FilterCriteria& criteria) {
    {
        const QSignalBlocker b1(m_searchEdit);
        const QSignalBlocker b2(m_band24Btn);
        const QSignalBlocker b3(m_band5Btn);
        const QSignalBlocker b4(m_band6Btn);
        const QSignalBlocker b5(m_securityCombo);
        const QSignalBlocker b6(m_channelEdit);
        const QSignalBlocker b7(m_hideStaleBtn);

        m_searchEdit->setText(criteria.searchText);
        m_band24Btn->setChecked(criteria.show24GHz);
        m_band5Btn->setChecked(criteria.show5GHz);
        m_band6Btn->setChecked(criteria.show6GHz);
        const int secIdx = m_securityCombo->findData(static_cast<int>(criteria.security));
        m_securityCombo->setCurrentIndex(secIdx >= 0 ? secIdx : 0);
        m_channelEdit->setText(criteria.channelSpec);
        m_hideStaleBtn->setChecked(criteria.hideStale);
    }
    emitCriteriaChanged();
}

void FilterBar::resetFilters() {
    setCriteria(FilterCriteria{});
}

void FilterBar::focusSearch() {
    m_searchEdit->setFocus();
    m_searchEdit->selectAll();
}

void FilterBar::emitCriteriaChanged() {
    emit criteriaChanged(criteria());
}

void FilterBar::rebuildPresetsMenu() {
    m_presetsMenu->clear();

    QAction* saveAction = m_presetsMenu->addAction(tr("Save Current Filter..."));
    connect(saveAction, &QAction::triggered, this, &FilterBar::saveCurrentPreset);

    if (m_presets.empty()) {
        m_presetsMenu->addSeparator();
        QAction* noneAction = m_presetsMenu->addAction(tr("(No saved presets)"));
        noneAction->setEnabled(false);
        return;
    }

    m_presetsMenu->addSeparator();
    for (std::size_t i = 0; i < m_presets.size(); ++i) {
        const SavedPreset& preset = m_presets[i];
        QAction* applyAction = m_presetsMenu->addAction(preset.name);
        connect(applyAction, &QAction::triggered, this,
                [this, c = preset.criteria]() { setCriteria(c); });
    }

    m_presetsMenu->addSeparator();
    QMenu* deleteMenu = m_presetsMenu->addMenu(tr("Delete Preset"));
    for (std::size_t i = 0; i < m_presets.size(); ++i) {
        const QString name = m_presets[i].name;
        QAction* delAction = deleteMenu->addAction(name);
        connect(delAction, &QAction::triggered, this, [this, i]() {
            if (i < m_presets.size()) {
                m_presets.erase(m_presets.begin() + static_cast<std::ptrdiff_t>(i));
                savePresets();
                rebuildPresetsMenu();
            }
        });
    }
}

void FilterBar::saveCurrentPreset() {
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Save Filter Preset"), tr("Preset name:"),
                                               QLineEdit::Normal, QString(), &ok)
                             .trimmed();
    if (!ok || name.isEmpty()) {
        return;
    }

    const FilterCriteria current = criteria();
    bool replaced = false;
    for (SavedPreset& preset : m_presets) {
        if (preset.name == name) {
            preset.criteria = current;
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        m_presets.push_back(SavedPreset{.name = name, .criteria = current});
    }

    savePresets();
    rebuildPresetsMenu();
}

void FilterBar::loadPresets() {
    m_presets.clear();
    if (!m_persistSettings) {
        return;
    }

    QSettings settings;
    const int count = settings.beginReadArray(QStringLiteral("filterPresets"));
    m_presets.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        settings.setArrayIndex(i);
        SavedPreset preset;
        preset.name = settings.value(QStringLiteral("name")).toString();
        if (preset.name.isEmpty()) {
            continue;
        }
        preset.criteria.searchText = settings.value(QStringLiteral("searchText")).toString();
        preset.criteria.show24GHz = settings.value(QStringLiteral("show24GHz"), true).toBool();
        preset.criteria.show5GHz = settings.value(QStringLiteral("show5GHz"), true).toBool();
        preset.criteria.show6GHz = settings.value(QStringLiteral("show6GHz"), true).toBool();
        preset.criteria.security =
            static_cast<SecurityFilter>(settings.value(QStringLiteral("security"), 0).toInt());
        preset.criteria.channelSpec = settings.value(QStringLiteral("channelSpec")).toString();
        preset.criteria.hideStale = settings.value(QStringLiteral("hideStale"), false).toBool();
        m_presets.push_back(std::move(preset));
    }
    settings.endArray();
}

void FilterBar::savePresets() const {
    if (!m_persistSettings) {
        return;
    }

    QSettings settings;
    settings.beginWriteArray(QStringLiteral("filterPresets"));
    for (std::size_t i = 0; i < m_presets.size(); ++i) {
        settings.setArrayIndex(static_cast<int>(i));
        const SavedPreset& preset = m_presets[i];
        settings.setValue(QStringLiteral("name"), preset.name);
        settings.setValue(QStringLiteral("searchText"), preset.criteria.searchText);
        settings.setValue(QStringLiteral("show24GHz"), preset.criteria.show24GHz);
        settings.setValue(QStringLiteral("show5GHz"), preset.criteria.show5GHz);
        settings.setValue(QStringLiteral("show6GHz"), preset.criteria.show6GHz);
        settings.setValue(QStringLiteral("security"), static_cast<int>(preset.criteria.security));
        settings.setValue(QStringLiteral("channelSpec"), preset.criteria.channelSpec);
        settings.setValue(QStringLiteral("hideStale"), preset.criteria.hideStale);
    }
    settings.endArray();
}

} // namespace linssid_ng
