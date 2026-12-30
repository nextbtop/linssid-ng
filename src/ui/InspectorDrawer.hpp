// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ui/ApTableModel.hpp"

#include <QString>
#include <QWidget>

class QLabel;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QTreeWidget;

namespace linssid_ng {

class InspectorDrawer : public QWidget {
    Q_OBJECT

  public:
    explicit InspectorDrawer(QWidget* parent = nullptr);

    void setAccessPoint(const TrackedAccessPoint& tracked);
    void clearSelection();
    [[nodiscard]] QString inspectedBssid() const;

    [[nodiscard]] QLabel* ssidLabel() const noexcept;
    [[nodiscard]] QLabel* bssidLabel() const noexcept;
    [[nodiscard]] QLabel* routerModelLabel() const noexcept;
    [[nodiscard]] QLabel* routerNameLabel() const noexcept;
    [[nodiscard]] QTreeWidget* rawIeTree() const noexcept;
    [[nodiscard]] QLabel* standardValueLabel() const noexcept;
    [[nodiscard]] QLabel* channelWidthValueLabel() const noexcept;
    [[nodiscard]] QLabel* stationsValueLabel() const noexcept;

  signals:
    void closeRequested();

  private:
    QString m_inspectedBssid;
    QStackedWidget* m_stack = nullptr;

    QLabel* m_ssidLabel = nullptr;
    QLabel* m_badgesLabel = nullptr;
    QLabel* m_bssidLabel = nullptr;
    QPushButton* m_copyBssidBtn = nullptr;
    QLabel* m_vendorLabel = nullptr;
    QLabel* m_routerModelLabel = nullptr;
    QLabel* m_routerNameLabel = nullptr;
    QLabel* m_signalSummaryLabel = nullptr;

    QLabel* m_bandVal = nullptr;
    QLabel* m_channelWidthVal = nullptr;
    QLabel* m_freqVal = nullptr;
    QLabel* m_spanVal = nullptr;
    QLabel* m_standardVal = nullptr;
    QLabel* m_streamsVal = nullptr;
    QLabel* m_maxRateVal = nullptr;
    QLabel* m_flagsVal = nullptr;
    QLabel* m_countryVal = nullptr;
    QLabel* m_beaconVal = nullptr;
    QLabel* m_tsfVal = nullptr;

    QLabel* m_secSummaryVal = nullptr;
    QLabel* m_akmVal = nullptr;
    QLabel* m_pairwiseVal = nullptr;
    QLabel* m_groupVal = nullptr;
    QLabel* m_pmfVal = nullptr;
    QLabel* m_h2eVal = nullptr;
    QLabel* m_oweTransVal = nullptr;
    QLabel* m_wpsVal = nullptr;

    QLabel* m_stationsVal = nullptr;
    QProgressBar* m_utilizationBar = nullptr;
    QLabel* m_admissionVal = nullptr;

    QTreeWidget* m_rawIeTree = nullptr;
};

} // namespace linssid_ng
