// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "backend/HybridScanBackend.hpp"
#include "backend/ReplayBackend.hpp"
#include "ui/ThemeManager.hpp"

#include <QMainWindow>
#include <QString>
#include <QStringList>
#include <cstddef>
#include <deque>
#include <vector>

class QAction;
class QActionGroup;
class QComboBox;
class QLabel;
class QMenu;
class QSplitter;
class QTableView;
class QTabWidget;
class QTimer;
class QToolButton;

namespace linssid_ng {

class ApFilterProxyModel;
class ApTableModel;
class ChannelGraphWidget;
class FilterBar;
class InspectorDrawer;
class NoticeBanner;
class ScanToggleButton;
class TimeGraphWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT

  public:
    explicit MainWindow(QWidget* parent = nullptr, bool persistSettings = true);
    ~MainWindow() override;

    bool loadReplayFile(const QString& path, QString* errorOut = nullptr);
    void returnToLiveMode();
    void setInspectorVisible(bool visible);
    [[nodiscard]] bool isInspectorVisible() const;

    [[nodiscard]] std::size_t recordedSnapshotCount() const noexcept;
    [[nodiscard]] ScanSnapshot buildFilteredSnapshot() const;
    bool exportFilteredCsvToFile(const QString& path, QString* errorOut = nullptr) const;
    bool exportSnapshotJsonToFile(const QString& path, bool anonymizeBssids = false,
                                  QString* errorOut = nullptr) const;
    bool saveReplaySessionToFile(const QString& path, bool anonymizeBssids = false,
                                 QString* errorOut = nullptr) const;

    [[nodiscard]] QSplitter* mainSplitter() const noexcept;
    [[nodiscard]] QTabWidget* graphTabs() const noexcept;
    [[nodiscard]] QTableView* apTableView() const noexcept;
    [[nodiscard]] ApTableModel* apTableModel() const noexcept;
    [[nodiscard]] ApFilterProxyModel* filterProxyModel() const noexcept;
    [[nodiscard]] FilterBar* filterBar() const noexcept;
    [[nodiscard]] NoticeBanner* noticeBanner() const noexcept;
    [[nodiscard]] InspectorDrawer* inspectorDrawer() const noexcept;
    [[nodiscard]] QLabel* summaryLabel() const noexcept;
    [[nodiscard]] QLabel* backendLabel() const noexcept;
    [[nodiscard]] ScanToggleButton* scanToggleButton() const noexcept;
    [[nodiscard]] ChannelGraphWidget* channelGraph(WifiBand band) const noexcept;
    [[nodiscard]] TimeGraphWidget* timeGraph() const noexcept;

  protected:
    void changeEvent(QEvent* event) override;

  private:
    void setupMenus();
    void setupToolbar();
    void setupCentralLayout();
    void setupStatusBar();
    void setupShortcuts();
    void connectBackend(IScanBackend* backend);
    void refreshInterfaces(bool suppressBanner = false);
    void checkHotplugInterfaces();
    void toggleScanning(bool start);
    void triggerScanOnce();
    void openReplayDialog();
    void exportCsvDialog();
    void exportJsonDialog(bool anonymize);
    void saveSessionDialog(bool anonymize);
    void showShortcutsDialog();
    void showAboutDialog();
    void showHeaderContextMenu(const QPoint& pos);
    void showTableContextMenu(const QPoint& pos);
    void resetDefaultColumns();
    void syncColumnActions();
    void updateSelectionInspector();
    void refreshInspectorIfShowing();
    void updateSummaryCounters();
    void updateBackendIndicator();
    void refreshToolbarIcons();
    void refreshCharts();
    void selectAccessPointByBssid(const QString& bssid);
    void applyAppTheme(AppTheme theme);
    void syncThemeActions();
    void loadSettings();
    void saveSettings() const;

    bool m_persistSettings = true;
    bool m_replayMode = false;
    bool m_shownThrottleTip = false;
    bool m_showingSystemBanner = false;

    HybridScanBackend m_liveBackend;
    ReplayBackend m_replayBackend;
    IScanBackend* m_activeBackend = nullptr;
    QTimer* m_hotplugTimer = nullptr;
    QStringList m_knownInterfaces;
    QString m_activeLiveInterface;
    std::deque<ScanSnapshot> m_recordedSnapshots;

    QSplitter* m_outerSplitter = nullptr;
    QSplitter* m_mainSplitter = nullptr;
    QTabWidget* m_graphTabs = nullptr;
    ChannelGraphWidget* m_graph24 = nullptr;
    ChannelGraphWidget* m_graph5 = nullptr;
    ChannelGraphWidget* m_graph6 = nullptr;
    TimeGraphWidget* m_timeGraph = nullptr;
    NoticeBanner* m_noticeBanner = nullptr;
    FilterBar* m_filterBar = nullptr;
    QTableView* m_apTableView = nullptr;
    ApTableModel* m_apTableModel = nullptr;
    ApFilterProxyModel* m_filterProxyModel = nullptr;
    InspectorDrawer* m_inspectorDrawer = nullptr;

    QComboBox* m_interfaceCombo = nullptr;
    QToolButton* m_refreshBtn = nullptr;
    QToolButton* m_exportBtn = nullptr;
    QComboBox* m_modeCombo = nullptr;
    QComboBox* m_intervalCombo = nullptr;
    ScanToggleButton* m_scanToggleButton = nullptr;
    QAction* m_scanOnceAction = nullptr;
    QAction* m_inspectorAction = nullptr;
    QMenu* m_columnsMenu = nullptr;
    QActionGroup* m_themeActionGroup = nullptr;
    std::vector<QAction*> m_columnActions;

    QLabel* m_summaryLabel = nullptr;
    QLabel* m_backendLabel = nullptr;
    QLabel* m_noticeLabel = nullptr;
};

} // namespace linssid_ng
