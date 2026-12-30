// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QWidget>

class QComboBox;
class QToolButton;

namespace linssid_ng {

class ApFilterProxyModel;
class ApTableModel;
class TimePlotCanvas;

class TimeGraphWidget : public QWidget {
    Q_OBJECT

  public:
    explicit TimeGraphWidget(QWidget* parent = nullptr);

    void setModels(const ApTableModel* model, const ApFilterProxyModel* proxy);
    void setSelectedBssid(const QString& bssid);
    [[nodiscard]] QString selectedBssid() const;

    void setTimeWindowSeconds(int seconds);
    [[nodiscard]] int timeWindowSeconds() const noexcept;

    void setShowLabels(bool show);
    [[nodiscard]] bool showLabels() const noexcept;

    [[nodiscard]] int plottedCount() const;
    void refresh();

  signals:
    void accessPointClicked(const QString& bssid);
    void accessPointDoubleClicked(const QString& bssid);
    void selectionCleared();

  private:
    QComboBox* m_windowCombo = nullptr;
    QToolButton* m_labelsBtn = nullptr;
    TimePlotCanvas* m_canvas = nullptr;
};

} // namespace linssid_ng
