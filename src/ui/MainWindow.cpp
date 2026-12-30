// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/MainWindow.hpp"

#include "backend/WifiDiagnostics.hpp"
#include "core/AppInfo.hpp"
#include "core/export/SnapshotSerializer.hpp"
#include "core/oui/OuiDatabase.hpp"
#include "ui/ApColorPalette.hpp"
#include "ui/ApFilterProxyModel.hpp"
#include "ui/ApTableModel.hpp"
#include "ui/FilterBar.hpp"
#include "ui/InspectorDrawer.hpp"
#include "ui/NoticeBanner.hpp"
#include "ui/ScanToggleButton.hpp"
#include "ui/SignalBarDelegate.hpp"
#include "ui/UiIcons.hpp"
#include "ui/charts/ChannelGraphWidget.hpp"
#include "ui/charts/TimeGraphWidget.hpp"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHash>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSaveFile>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSplitter>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableView>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <algorithm>
#include <type_traits>

namespace linssid_ng {

namespace {

inline constexpr std::size_t kMaxRecordedSnapshots = 300U;

bool isColumnHiddenByDefault(ApColumn col) noexcept {
    return col == ApColumn::RouterName || col == ApColumn::Frequency || col == ApColumn::Country ||
           col == ApColumn::FirstSeen;
}

bool writeBytesAtomically(const QString& path, const QByteArray& bytes, QString* errorOut) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorOut != nullptr) {
            *errorOut =
                QStringLiteral("Failed to open '%1' for writing: %2").arg(path, file.errorString());
        }
        return false;
    }
    if (file.write(bytes) != bytes.size()) {
        file.cancelWriting();
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("Failed to write '%1': %2").arg(path, file.errorString());
        }
        return false;
    }
    if (!file.commit()) {
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("Failed to save '%1': %2").arg(path, file.errorString());
        }
        return false;
    }
    return true;
}

} // namespace

MainWindow::MainWindow(QWidget* parent, bool persistSettings)
    : QMainWindow(parent), m_persistSettings(persistSettings),
      m_liveBackend(&OuiDatabase::instance(), this),
      m_replayBackend(&OuiDatabase::instance(), this), m_activeBackend(&m_liveBackend) {
    setWindowTitle(appDisplayTitle());
    setWindowIcon(makeAppIcon());
    setMinimumSize(1024, 640);
    resize(1360, 820);

    setupCentralLayout();
    setupToolbar();
    setupMenus();
    setupStatusBar();
    setupShortcuts();

    connectBackend(&m_liveBackend);
    connectBackend(&m_replayBackend);

    m_hotplugTimer = new QTimer(this);
    m_hotplugTimer->setInterval(3000);
    connect(m_hotplugTimer, &QTimer::timeout, this, &MainWindow::checkHotplugInterfaces);

    m_apTableModel->setDarkBackground(isDarkPalette(palette()));
    refreshToolbarIcons();

    resetDefaultColumns();
    refreshInterfaces();
    if (m_persistSettings) {
        loadSettings();
    } else {
        setInspectorVisible(false);
    }

    syncColumnActions();
    syncThemeActions();
    updateBackendIndicator();
    updateSummaryCounters();
    refreshCharts();
    m_hotplugTimer->start();
}

MainWindow::~MainWindow() {
    if (m_hotplugTimer != nullptr) {
        m_hotplugTimer->stop();
    }
    if (m_persistSettings) {
        saveSettings();
    }
    m_liveBackend.stop();
    m_replayBackend.stop();
}

bool MainWindow::loadReplayFile(const QString& path, QString* errorOut) {
    m_activeBackend->stop();

    QString err;
    if (!m_replayBackend.loadFromFile(path, &err)) {
        if (errorOut != nullptr) {
            *errorOut = err;
        }
        m_noticeLabel->setText(err);
        return false;
    }

    m_replayMode = true;
    m_shownThrottleTip = false;
    m_showingSystemBanner = false;
    m_noticeBanner->dismiss();
    m_activeBackend = &m_replayBackend;
    m_recordedSnapshots.clear();
    m_apTableModel->clear();
    m_inspectorDrawer->clearSelection();

    refreshInterfaces(true);
    updateBackendIndicator();

    const QString iface = m_interfaceCombo->currentText();
    m_replayBackend.triggerSingleScan(iface);
    const QString displayName = QFileInfo(path).fileName();
    m_noticeLabel->setText(tr("Loaded replay session: %1 (%2 snapshots)")
                               .arg(displayName.isEmpty() ? path : displayName)
                               .arg(m_replayBackend.snapshotCount()));
    m_noticeLabel->setToolTip(path);
    return true;
}

void MainWindow::returnToLiveMode() {
    if (!m_replayMode) {
        return;
    }
    m_replayBackend.stop();
    m_replayMode = false;
    m_shownThrottleTip = false;
    m_activeBackend = &m_liveBackend;
    m_recordedSnapshots.clear();
    m_apTableModel->clear();
    m_inspectorDrawer->clearSelection();
    refreshInterfaces();
    updateBackendIndicator();
    updateSummaryCounters();
    refreshCharts();
    m_noticeLabel->setToolTip(QString());
    m_noticeLabel->setText(tr("Switched to live scanning mode."));
}

void MainWindow::setInspectorVisible(bool visible) {
    m_inspectorDrawer->setVisible(visible);
    if (m_inspectorAction != nullptr) {
        const QSignalBlocker blocker(m_inspectorAction);
        m_inspectorAction->setChecked(visible);
    }
    if (visible) {
        const QList<int> sizes = m_outerSplitter->sizes();
        if (sizes.size() == 2 && sizes[1] < 240) {
            const int total = std::max(800, sizes[0] + sizes[1]);
            m_outerSplitter->setSizes({total - 360, 360});
        }
    }
}

bool MainWindow::isInspectorVisible() const {
    return !m_inspectorDrawer->isHidden();
}

std::size_t MainWindow::recordedSnapshotCount() const noexcept {
    return m_recordedSnapshots.size();
}

ScanSnapshot MainWindow::buildFilteredSnapshot() const {
    ScanSnapshot snapshot;
    snapshot.timestampMs = m_recordedSnapshots.empty() ? QDateTime::currentMSecsSinceEpoch()
                                                       : m_recordedSnapshots.back().timestampMs;
    snapshot.interfaceName = m_interfaceCombo->currentText();
    snapshot.backendName = m_activeBackend->backendName();

    const int rows = m_filterProxyModel->rowCount();
    snapshot.accessPoints.reserve(static_cast<std::size_t>(rows));
    for (int row = 0; row < rows; ++row) {
        const QModelIndex sourceIdx =
            m_filterProxyModel->mapToSource(m_filterProxyModel->index(row, 0));
        if (const TrackedAccessPoint* tracked = m_apTableModel->entryAt(sourceIdx.row())) {
            snapshot.accessPoints.push_back(tracked->ap);
        }
    }
    return snapshot;
}

bool MainWindow::exportFilteredCsvToFile(const QString& path, QString* errorOut) const {
    const QString csv = snapshotToCsv(buildFilteredSnapshot());
    return writeBytesAtomically(path, csv.toUtf8(), errorOut);
}

bool MainWindow::exportSnapshotJsonToFile(const QString& path, bool anonymizeBssids,
                                          QString* errorOut) const {
    QHash<QString, QString> anonCache;
    const QJsonObject obj =
        snapshotToJson(buildFilteredSnapshot(), anonymizeBssids ? &anonCache : nullptr);
    return writeBytesAtomically(path, QJsonDocument(obj).toJson(QJsonDocument::Indented), errorOut);
}

bool MainWindow::saveReplaySessionToFile(const QString& path, bool anonymizeBssids,
                                         QString* errorOut) const {
    if (m_recordedSnapshots.empty()) {
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("No scan snapshots recorded yet.");
        }
        return false;
    }
    std::vector<ScanSnapshot> frames(m_recordedSnapshots.begin(), m_recordedSnapshots.end());
    const QJsonDocument doc = sessionToJson(frames, anonymizeBssids);
    return writeBytesAtomically(path, doc.toJson(QJsonDocument::Indented), errorOut);
}

QSplitter* MainWindow::mainSplitter() const noexcept {
    return m_mainSplitter;
}

QTabWidget* MainWindow::graphTabs() const noexcept {
    return m_graphTabs;
}

QTableView* MainWindow::apTableView() const noexcept {
    return m_apTableView;
}

ApTableModel* MainWindow::apTableModel() const noexcept {
    return m_apTableModel;
}

ApFilterProxyModel* MainWindow::filterProxyModel() const noexcept {
    return m_filterProxyModel;
}

FilterBar* MainWindow::filterBar() const noexcept {
    return m_filterBar;
}

NoticeBanner* MainWindow::noticeBanner() const noexcept {
    return m_noticeBanner;
}

InspectorDrawer* MainWindow::inspectorDrawer() const noexcept {
    return m_inspectorDrawer;
}

QLabel* MainWindow::summaryLabel() const noexcept {
    return m_summaryLabel;
}

QLabel* MainWindow::backendLabel() const noexcept {
    return m_backendLabel;
}

ScanToggleButton* MainWindow::scanToggleButton() const noexcept {
    return m_scanToggleButton;
}

ChannelGraphWidget* MainWindow::channelGraph(WifiBand band) const noexcept {
    switch (band) {
    case WifiBand::Band24GHz:
        return m_graph24;
    case WifiBand::Band5GHz:
        return m_graph5;
    case WifiBand::Band6GHz:
        return m_graph6;
    case WifiBand::Unknown:
        return nullptr;
    }
    return nullptr;
}

TimeGraphWidget* MainWindow::timeGraph() const noexcept {
    return m_timeGraph;
}

void MainWindow::changeEvent(QEvent* event) {
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::PaletteChange ||
        event->type() == QEvent::ApplicationPaletteChange) {
        if (m_apTableModel != nullptr) {
            m_apTableModel->setDarkBackground(isDarkPalette(palette()));
        }
        refreshToolbarIcons();
        refreshCharts();
        if (m_noticeBanner != nullptr) {
            m_noticeBanner->refreshTheme();
        }
    }
}

void MainWindow::setupMenus() {
    QMenu* fileMenu = menuBar()->addMenu(tr("&File"));
    auto* openReplayAction = new QAction(tr("&Open Replay Session..."), this);
    openReplayAction->setShortcut(QKeySequence::Open);
    connect(openReplayAction, &QAction::triggered, this, &MainWindow::openReplayDialog);
    fileMenu->addAction(openReplayAction);

    auto* liveModeAction = new QAction(tr("Return to &Live Scanning"), this);
    connect(liveModeAction, &QAction::triggered, this, &MainWindow::returnToLiveMode);
    fileMenu->addAction(liveModeAction);

    fileMenu->addSeparator();
    auto* saveSessionAction = new QAction(tr("&Save Replay Session..."), this);
    saveSessionAction->setShortcut(QKeySequence::Save);
    connect(saveSessionAction, &QAction::triggered, this, [this]() { saveSessionDialog(false); });
    fileMenu->addAction(saveSessionAction);

    auto* saveAnonSessionAction = new QAction(tr("Save &Anonymized Replay Session..."), this);
    connect(saveAnonSessionAction, &QAction::triggered, this,
            [this]() { saveSessionDialog(true); });
    fileMenu->addAction(saveAnonSessionAction);

    auto* exportCsvAction = new QAction(tr("Export Filtered &CSV..."), this);
    exportCsvAction->setShortcut(QKeySequence(tr("Ctrl+Shift+C")));
    connect(exportCsvAction, &QAction::triggered, this, &MainWindow::exportCsvDialog);
    fileMenu->addAction(exportCsvAction);

    auto* exportJsonAction = new QAction(tr("Export Snapshot &JSON..."), this);
    exportJsonAction->setShortcut(QKeySequence(tr("Ctrl+Shift+J")));
    connect(exportJsonAction, &QAction::triggered, this, [this]() { exportJsonDialog(false); });
    fileMenu->addAction(exportJsonAction);

    auto* exportAnonJsonAction = new QAction(tr("Export Anonymized Snapshot JSON..."), this);
    connect(exportAnonJsonAction, &QAction::triggered, this, [this]() { exportJsonDialog(true); });
    fileMenu->addAction(exportAnonJsonAction);

    if (m_exportBtn != nullptr) {
        auto* exportMenu = new QMenu(m_exportBtn);
        exportMenu->addAction(exportCsvAction);
        exportMenu->addAction(exportJsonAction);
        exportMenu->addAction(exportAnonJsonAction);
        exportMenu->addSeparator();
        exportMenu->addAction(saveSessionAction);
        exportMenu->addAction(saveAnonSessionAction);
        m_exportBtn->setMenu(exportMenu);
    }

    fileMenu->addSeparator();
    auto* clearAction = new QAction(tr("&Clear Table"), this);
    clearAction->setShortcut(QKeySequence(tr("Ctrl+L")));
    connect(clearAction, &QAction::triggered, this, [this]() {
        m_recordedSnapshots.clear();
        m_apTableModel->clear();
        m_inspectorDrawer->clearSelection();
        updateSummaryCounters();
        refreshCharts();
    });
    fileMenu->addAction(clearAction);

    fileMenu->addSeparator();
    auto* quitAction = new QAction(tr("&Quit"), this);
    quitAction->setShortcut(QKeySequence::Quit);
    connect(quitAction, &QAction::triggered, this, &QWidget::close);
    fileMenu->addAction(quitAction);

    QMenu* viewMenu = menuBar()->addMenu(tr("&View"));
    m_columnsMenu = viewMenu->addMenu(tr("&Columns"));
    m_columnActions.clear();
    const int colCount = static_cast<int>(ApColumn::Count);
    for (int col = 0; col < colCount; ++col) {
        const QString title =
            m_apTableModel->headerData(col, Qt::Horizontal, Qt::DisplayRole).toString();
        auto* action = m_columnsMenu->addAction(title);
        action->setCheckable(true);
        action->setChecked(!m_apTableView->isColumnHidden(col));
        connect(action, &QAction::toggled, this,
                [this, col](bool checked) { m_apTableView->setColumnHidden(col, !checked); });
        m_columnActions.push_back(action);
    }

    auto* resetColsAction = new QAction(tr("Reset &Columns"), this);
    connect(resetColsAction, &QAction::triggered, this, &MainWindow::resetDefaultColumns);
    viewMenu->addAction(resetColsAction);

    viewMenu->addSeparator();
    auto* plotVisibleAction = new QAction(tr("Plot All &Visible"), this);
    connect(plotVisibleAction, &QAction::triggered, this, [this]() {
        m_apTableModel->setPlotEnabledForBssids(m_filterProxyModel->visibleBssids(), true);
    });
    viewMenu->addAction(plotVisibleAction);

    auto* unplotAllAction = new QAction(tr("&Unplot All"), this);
    connect(unplotAllAction, &QAction::triggered, this,
            [this]() { m_apTableModel->setAllPlotEnabled(false); });
    viewMenu->addAction(unplotAllAction);

    viewMenu->addSeparator();
    QMenu* themeMenu = viewMenu->addMenu(tr("&Theme"));
    m_themeActionGroup = new QActionGroup(this);
    m_themeActionGroup->setExclusive(true);
    auto addThemeAction = [this, themeMenu](const QString& label, AppTheme theme) {
        QAction* action = themeMenu->addAction(label);
        action->setCheckable(true);
        action->setData(static_cast<int>(theme));
        m_themeActionGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, theme]() { applyAppTheme(theme); });
    };
    addThemeAction(tr("&System Default"), AppTheme::System);
    addThemeAction(tr("&Light"), AppTheme::Light);
    addThemeAction(tr("&Dark"), AppTheme::Dark);

    viewMenu->addSeparator();
    viewMenu->addAction(m_inspectorAction);

    QMenu* helpMenu = menuBar()->addMenu(tr("&Help"));
    auto* shortcutsAction = new QAction(tr("&Keyboard Shortcuts..."), this);
    shortcutsAction->setShortcut(QKeySequence::HelpContents);
    connect(shortcutsAction, &QAction::triggered, this, &MainWindow::showShortcutsDialog);
    helpMenu->addAction(shortcutsAction);

    auto* aboutAction = new QAction(tr("&About %1").arg(appDisplayTitle()), this);
    connect(aboutAction, &QAction::triggered, this, &MainWindow::showAboutDialog);
    helpMenu->addAction(aboutAction);
}

void MainWindow::setupToolbar() {
    auto* toolbar = addToolBar(tr("Scanner Controls"));
    toolbar->setObjectName(QStringLiteral("ScannerToolbar"));
    toolbar->setMovable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toolbar->setIconSize(QSize(16, 16));

    toolbar->addWidget(new QLabel(tr(" Interface: "), toolbar));
    m_interfaceCombo = new QComboBox(toolbar);
    m_interfaceCombo->setMinimumWidth(120);
    toolbar->addWidget(m_interfaceCombo);

    m_refreshBtn = new QToolButton(toolbar);
    m_refreshBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_refreshBtn->setText(tr("Refresh"));
    m_refreshBtn->setToolTip(tr("Refresh detected wireless interfaces"));
    connect(m_refreshBtn, &QToolButton::clicked, this, [this]() { refreshInterfaces(); });
    toolbar->addWidget(m_refreshBtn);

    toolbar->addSeparator();

    m_scanToggleButton = new ScanToggleButton(toolbar);
    m_scanToggleButton->setShortcut(QKeySequence(Qt::Key_F5));
    connect(m_scanToggleButton, &QAbstractButton::toggled, this, &MainWindow::toggleScanning);
    toolbar->addWidget(m_scanToggleButton);

    m_scanOnceAction = new QAction(tr("Scan Once"), this);
    m_scanOnceAction->setShortcut(QKeySequence(tr("Ctrl+R")));
    connect(m_scanOnceAction, &QAction::triggered, this, &MainWindow::triggerScanOnce);
    toolbar->addAction(m_scanOnceAction);

    toolbar->addSeparator();
    toolbar->addWidget(new QLabel(tr(" Mode: "), toolbar));
    m_modeCombo = new QComboBox(toolbar);
    m_modeCombo->addItem(tr("Auto (D-Bus)"), static_cast<int>(ScanTriggerMode::Auto));
    m_modeCombo->addItem(tr("D-Bus Only"), static_cast<int>(ScanTriggerMode::DbusOnly));
    m_modeCombo->addItem(tr("Fast Active (Polkit)"),
                         static_cast<int>(ScanTriggerMode::FastActiveHelper));
    m_modeCombo->addItem(tr("Passive Cache"), static_cast<int>(ScanTriggerMode::PassiveOnly));
    connect(m_modeCombo, &QComboBox::currentIndexChanged, this, [this]() {
        const auto mode = static_cast<ScanTriggerMode>(m_modeCombo->currentData().toInt());
        m_liveBackend.setTriggerMode(mode);
        updateBackendIndicator();
    });
    toolbar->addWidget(m_modeCombo);

    toolbar->addWidget(new QLabel(tr(" Interval: "), toolbar));
    m_intervalCombo = new QComboBox(toolbar);
    m_intervalCombo->addItem(tr("1 s"), 1000);
    m_intervalCombo->addItem(tr("2 s"), 2000);
    m_intervalCombo->addItem(tr("5 s"), 5000);
    m_intervalCombo->addItem(tr("10 s"), 10000);
    m_intervalCombo->setCurrentIndex(1);
    connect(m_intervalCombo, &QComboBox::currentIndexChanged, this, [this]() {
        if (!m_replayMode && m_activeBackend->isRunning()) {
            const int intervalMs = m_intervalCombo->currentData().toInt();
            m_activeBackend->start(m_interfaceCombo->currentText(), intervalMs);
        }
    });
    toolbar->addWidget(m_intervalCombo);

    auto* spacer = new QWidget(toolbar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    toolbar->addWidget(spacer);

    m_exportBtn = new QToolButton(toolbar);
    m_exportBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_exportBtn->setPopupMode(QToolButton::InstantPopup);
    m_exportBtn->setText(tr("Export"));
    m_exportBtn->setToolTip(tr("Export CSV/JSON or save replay session"));
    toolbar->addWidget(m_exportBtn);

    m_inspectorAction = new QAction(tr("Inspector"), this);
    m_inspectorAction->setCheckable(true);
    m_inspectorAction->setShortcut(QKeySequence(tr("Ctrl+I")));
    connect(m_inspectorAction, &QAction::toggled, this, &MainWindow::setInspectorVisible);
    toolbar->addAction(m_inspectorAction);
}

void MainWindow::setupCentralLayout() {
    m_outerSplitter = new QSplitter(Qt::Horizontal, this);
    m_outerSplitter->setChildrenCollapsible(false);

    m_mainSplitter = new QSplitter(Qt::Vertical, m_outerSplitter);
    m_mainSplitter->setChildrenCollapsible(false);

    // Top container: NoticeBanner + FilterBar + AP Table
    auto* topContainer = new QWidget(m_mainSplitter);
    auto* topLayout = new QVBoxLayout(topContainer);
    topLayout->setContentsMargins(0, 0, 0, 0);
    topLayout->setSpacing(0);

    m_noticeBanner = new NoticeBanner(topContainer);
    topLayout->addWidget(m_noticeBanner);

    m_filterBar = new FilterBar(m_persistSettings, topContainer);
    topLayout->addWidget(m_filterBar);

    m_apTableModel = new ApTableModel(this);
    m_filterProxyModel = new ApFilterProxyModel(this);
    m_filterProxyModel->setSourceModel(m_apTableModel);

    m_apTableView = new QTableView(topContainer);
    m_apTableView->setModel(m_filterProxyModel);
    m_apTableView->setSortingEnabled(true);
    m_apTableView->sortByColumn(static_cast<int>(ApColumn::Signal), Qt::DescendingOrder);
    m_apTableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_apTableView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_apTableView->setAlternatingRowColors(true);
    m_apTableView->setWordWrap(false);
    m_apTableView->verticalHeader()->setVisible(false);
    m_apTableView->verticalHeader()->setDefaultSectionSize(26);
    m_apTableView->horizontalHeader()->setSectionsMovable(true);
    m_apTableView->horizontalHeader()->setStretchLastSection(false);
    m_apTableView->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
    m_apTableView->setContextMenuPolicy(Qt::CustomContextMenu);
    m_apTableView->setItemDelegateForColumn(static_cast<int>(ApColumn::Signal),
                                            new SignalBarDelegate(m_apTableView));
    topLayout->addWidget(m_apTableView, 1);

    m_mainSplitter->addWidget(topContainer);

    // Bottom spectrum & time-series charts
    m_graphTabs = new QTabWidget(m_mainSplitter);
    m_graph24 = new ChannelGraphWidget(WifiBand::Band24GHz, m_graphTabs);
    m_graph5 = new ChannelGraphWidget(WifiBand::Band5GHz, m_graphTabs);
    m_graph6 = new ChannelGraphWidget(WifiBand::Band6GHz, m_graphTabs);
    m_timeGraph = new TimeGraphWidget(m_graphTabs);

    m_graph24->setModels(m_apTableModel, m_filterProxyModel);
    m_graph5->setModels(m_apTableModel, m_filterProxyModel);
    m_graph6->setModels(m_apTableModel, m_filterProxyModel);
    m_timeGraph->setModels(m_apTableModel, m_filterProxyModel);

    m_graphTabs->addTab(m_graph24, tr("2.4 GHz"));
    m_graphTabs->addTab(m_graph5, tr("5 GHz"));
    m_graphTabs->addTab(m_graph6, tr("6 GHz"));
    m_graphTabs->addTab(m_timeGraph, tr("Signal over Time"));
    m_mainSplitter->addWidget(m_graphTabs);

    m_mainSplitter->setStretchFactor(0, 52);
    m_mainSplitter->setStretchFactor(1, 48);
    m_mainSplitter->setSizes({400, 360});
    m_outerSplitter->addWidget(m_mainSplitter);

    // Right collapsible AP Inspector drawer
    m_inspectorDrawer = new InspectorDrawer(m_outerSplitter);
    m_outerSplitter->addWidget(m_inspectorDrawer);
    m_outerSplitter->setStretchFactor(0, 1);
    m_outerSplitter->setStretchFactor(1, 0);
    m_outerSplitter->setSizes({980, 360});

    setCentralWidget(m_outerSplitter);

    auto wireChartSignals = [this](auto* chart) {
        connect(chart, &std::remove_pointer_t<decltype(chart)>::accessPointClicked, this,
                &MainWindow::selectAccessPointByBssid);
        connect(chart, &std::remove_pointer_t<decltype(chart)>::accessPointDoubleClicked, this,
                [this](const QString& bssid) {
                    setInspectorVisible(true);
                    selectAccessPointByBssid(bssid);
                });
        connect(chart, &std::remove_pointer_t<decltype(chart)>::selectionCleared, this,
                [this]() { m_apTableView->clearSelection(); });
    };
    wireChartSignals(m_graph24);
    wireChartSignals(m_graph5);
    wireChartSignals(m_graph6);
    wireChartSignals(m_timeGraph);

    connect(m_filterBar, &FilterBar::criteriaChanged, this, [this](const FilterCriteria& c) {
        m_filterProxyModel->setCriteria(c);
        updateSummaryCounters();
        refreshCharts();
    });
    connect(m_apTableModel, &ApTableModel::snapshotIngested, this, [this]() {
        updateSummaryCounters();
        refreshInspectorIfShowing();
        refreshCharts();
    });
    connect(m_apTableModel, &ApTableModel::plotSelectionChanged, this, &MainWindow::refreshCharts);
    connect(m_apTableView->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            &MainWindow::updateSelectionInspector);
    connect(m_apTableView, &QTableView::doubleClicked, this, [this](const QModelIndex&) {
        setInspectorVisible(true);
        updateSelectionInspector();
    });
    connect(m_apTableView->horizontalHeader(), &QWidget::customContextMenuRequested, this,
            &MainWindow::showHeaderContextMenu);
    connect(m_apTableView, &QWidget::customContextMenuRequested, this,
            &MainWindow::showTableContextMenu);
    connect(m_inspectorDrawer, &InspectorDrawer::closeRequested, this,
            [this]() { setInspectorVisible(false); });
}

void MainWindow::setupStatusBar() {
    m_summaryLabel = new QLabel(statusBar());
    m_noticeLabel = new QLabel(tr("Ready — %1").arg(buildSummary()), statusBar());
    m_backendLabel = new QLabel(statusBar());

    statusBar()->addWidget(m_noticeLabel, 1);
    statusBar()->addPermanentWidget(m_summaryLabel);
    statusBar()->addPermanentWidget(m_backendLabel);
}

void MainWindow::setupShortcuts() {
    auto* findShortcut = new QShortcut(QKeySequence::Find, this);
    connect(findShortcut, &QShortcut::activated, m_filterBar, &FilterBar::focusSearch);

    auto* escShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(escShortcut, &QShortcut::activated, this,
            [this]() { m_apTableView->clearSelection(); });

    for (int i = 0; i < 4; ++i) {
        auto* tabShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+%1").arg(i + 1)), this);
        connect(tabShortcut, &QShortcut::activated, this,
                [this, i]() { m_graphTabs->setCurrentIndex(i); });
    }
}

void MainWindow::connectBackend(IScanBackend* backend) {
    connect(backend, &IScanBackend::snapshotReady, this,
            [this, backend](const ScanSnapshot& snapshot) {
                if (m_activeBackend != backend) {
                    return;
                }
                m_recordedSnapshots.push_back(snapshot);
                while (m_recordedSnapshots.size() > kMaxRecordedSnapshots) {
                    m_recordedSnapshots.pop_front();
                }
                m_apTableModel->ingestSnapshot(snapshot);
            });
    connect(backend, &IScanBackend::statusMessage, this, [this, backend](const QString& message) {
        if (m_activeBackend != backend) {
            return;
        }
        m_noticeLabel->setText(message);
        if (!m_replayMode && !m_shownThrottleTip &&
            message.contains(QStringLiteral("throttled"), Qt::CaseInsensitive) &&
            m_liveBackend.triggerMode() != ScanTriggerMode::FastActiveHelper &&
            m_liveBackend.isPolkitHelperAvailable()) {
            m_shownThrottleTip = true;
            m_showingSystemBanner = false;
            m_noticeBanner->showNotice(
                NoticeSeverity::Info,
                tr("NetworkManager throttled this scan (reading cached results). Switch to Fast "
                   "Active mode for rapid 1–2 s scans."),
                tr("Switch to Fast Active"), [this]() {
                    const int idx =
                        m_modeCombo->findData(static_cast<int>(ScanTriggerMode::FastActiveHelper));
                    if (idx >= 0) {
                        m_modeCombo->setCurrentIndex(idx);
                    }
                    m_noticeBanner->dismiss();
                    triggerScanOnce();
                });
        }
    });
    connect(backend, &IScanBackend::errorOccurred, this, [this, backend](const QString& message) {
        if (m_activeBackend != backend) {
            return;
        }
        m_noticeLabel->setText(tr("Error: %1").arg(message));
        if (!m_replayMode && message.contains(QStringLiteral("Polkit scan helper is unavailable"),
                                              Qt::CaseInsensitive)) {
            m_showingSystemBanner = false;
            m_noticeBanner->showNotice(
                NoticeSeverity::Warning, message, tr("Switch to Auto (D-Bus)"), [this]() {
                    const int idx = m_modeCombo->findData(static_cast<int>(ScanTriggerMode::Auto));
                    if (idx >= 0) {
                        m_modeCombo->setCurrentIndex(idx);
                    }
                    m_noticeBanner->dismiss();
                });
        }
    });
    connect(backend, &IScanBackend::runningChanged, this, [this, backend](bool running) {
        if (m_activeBackend != backend) {
            return;
        }
        if (running && !m_replayMode) {
            m_activeLiveInterface = m_interfaceCombo->currentText();
        } else if (!running && !m_replayMode) {
            m_activeLiveInterface.clear();
        }
        const QSignalBlocker blocker(m_scanToggleButton);
        m_scanToggleButton->setChecked(running);
        m_scanToggleButton->syncStateText();
        updateBackendIndicator();
    });
}

void MainWindow::refreshInterfaces(bool suppressBanner) {
    const QString prev = m_interfaceCombo->currentText();
    m_interfaceCombo->clear();

    const std::vector<InterfaceInfo> ifaces = m_activeBackend->listInterfaces();
    QStringList names;
    names.reserve(static_cast<qsizetype>(ifaces.size()));
    for (const InterfaceInfo& info : ifaces) {
        m_interfaceCombo->addItem(info.name);
        names.append(info.name);
    }
    if (!m_replayMode) {
        names.sort();
        m_knownInterfaces = names;
    }

    if (!prev.isEmpty()) {
        const int idx = m_interfaceCombo->findText(prev);
        if (idx >= 0) {
            m_interfaceCombo->setCurrentIndex(idx);
        }
    }

    const bool hasIface = (m_interfaceCombo->count() > 0);
    m_interfaceCombo->setEnabled(hasIface);
    m_scanToggleButton->setEnabled(hasIface);
    m_scanOnceAction->setEnabled(hasIface);

    if (!m_replayMode && !suppressBanner) {
        const RfkillState rfkill = checkWifiRfkillState();
        if (rfkill == RfkillState::HardBlocked || rfkill == RfkillState::SoftBlocked) {
            m_showingSystemBanner = true;
            m_noticeBanner->showNotice(rfkill == RfkillState::HardBlocked ? NoticeSeverity::Error
                                                                          : NoticeSeverity::Warning,
                                       rfkillWarningMessage(rfkill));
        } else if (!hasIface) {
            m_showingSystemBanner = true;
            m_noticeBanner->showNotice(
                NoticeSeverity::Info,
                tr("No wireless interfaces detected. Connect a Wi-Fi adapter or open a replay "
                   "session to explore sample captures."),
                tr("Open Replay Session..."), [this]() { openReplayDialog(); });
            m_noticeLabel->setText(
                tr("No wireless interfaces detected. Use File → Open Replay Session... to test."));
        } else if (m_showingSystemBanner) {
            m_showingSystemBanner = false;
            m_noticeBanner->dismiss();
        }
    }
}

void MainWindow::checkHotplugInterfaces() {
    if (m_replayMode) {
        return;
    }
    const std::vector<InterfaceInfo> ifaces = m_liveBackend.listInterfaces();
    QStringList currentNames;
    currentNames.reserve(static_cast<qsizetype>(ifaces.size()));
    for (const InterfaceInfo& info : ifaces) {
        currentNames.append(info.name);
    }
    currentNames.sort();

    if (currentNames == m_knownInterfaces) {
        return;
    }

    const QString activeIface = m_activeLiveInterface;
    if (m_liveBackend.isRunning() && !activeIface.isEmpty() &&
        !currentNames.contains(activeIface)) {
        m_liveBackend.stop();
        m_showingSystemBanner = false;
        m_noticeBanner->showNotice(
            NoticeSeverity::Warning,
            tr("Wireless interface '%1' was disconnected. Scanning stopped.").arg(activeIface));
        refreshInterfaces(true);
        return;
    }

    const bool hadNone = m_knownInterfaces.isEmpty();
    refreshInterfaces();
    if (hadNone && !currentNames.isEmpty()) {
        m_noticeLabel->setText(
            tr("Detected wireless interface: %1").arg(currentNames.join(QStringLiteral(", "))));
    }
}

void MainWindow::toggleScanning(bool start) {
    if (start) {
        const QString iface = m_interfaceCombo->currentText();
        if (iface.isEmpty()) {
            const QSignalBlocker blocker(m_scanToggleButton);
            m_scanToggleButton->setChecked(false);
            m_scanToggleButton->syncStateText();
            return;
        }
        m_activeBackend->start(iface, m_intervalCombo->currentData().toInt());
    } else {
        m_activeBackend->stop();
    }
}

void MainWindow::triggerScanOnce() {
    const QString iface = m_interfaceCombo->currentText();
    if (iface.isEmpty()) {
        return;
    }
    m_activeBackend->triggerSingleScan(iface);
}

void MainWindow::openReplayDialog() {
    const QString path =
        QFileDialog::getOpenFileName(this, tr("Open LinSSID-NG Replay Session"), QString(),
                                     tr("JSON Session Files (*.json);;All Files (*)"));
    if (path.isEmpty()) {
        return;
    }
    QString err;
    if (!loadReplayFile(path, &err)) {
        QMessageBox::warning(this, tr("Failed to Open Replay Session"), err);
    }
}

void MainWindow::exportCsvDialog() {
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Export Filtered Access Points to CSV"), QStringLiteral("linssid-ng-scan.csv"),
        tr("CSV Files (*.csv);;All Files (*)"));
    if (path.isEmpty()) {
        return;
    }
    QString err;
    if (exportFilteredCsvToFile(path, &err)) {
        m_noticeLabel->setText(tr("Exported CSV to %1").arg(path));
    } else {
        QMessageBox::warning(this, tr("CSV Export Failed"), err);
    }
}

void MainWindow::exportJsonDialog(bool anonymize) {
    const QString defaultName = anonymize ? QStringLiteral("linssid-ng-snapshot-anon.json")
                                          : QStringLiteral("linssid-ng-snapshot.json");
    const QString path = QFileDialog::getSaveFileName(
        this, anonymize ? tr("Export Anonymized Snapshot JSON") : tr("Export Snapshot JSON"),
        defaultName, tr("JSON Files (*.json);;All Files (*)"));
    if (path.isEmpty()) {
        return;
    }
    QString err;
    if (exportSnapshotJsonToFile(path, anonymize, &err)) {
        m_noticeLabel->setText(tr("Exported JSON snapshot to %1").arg(path));
    } else {
        QMessageBox::warning(this, tr("JSON Export Failed"), err);
    }
}

void MainWindow::saveSessionDialog(bool anonymize) {
    const QString defaultName = anonymize ? QStringLiteral("linssid-ng-session-anon.json")
                                          : QStringLiteral("linssid-ng-session.json");
    const QString path = QFileDialog::getSaveFileName(
        this, anonymize ? tr("Save Anonymized Replay Session") : tr("Save Replay Session"),
        defaultName, tr("JSON Session Files (*.json);;All Files (*)"));
    if (path.isEmpty()) {
        return;
    }
    QString err;
    if (saveReplaySessionToFile(path, anonymize, &err)) {
        m_noticeLabel->setText(
            tr("Saved %1 snapshot(s) to %2").arg(m_recordedSnapshots.size()).arg(path));
    } else {
        QMessageBox::warning(this, tr("Save Session Failed"), err);
    }
}

void MainWindow::showShortcutsDialog() {
    const QString text =
        tr("<h3>Keyboard Shortcuts</h3>"
           "<table>"
           "<tr><td><b>F5</b></td><td>&nbsp;&nbsp;Start / Stop live scanning</td></tr>"
           "<tr><td><b>Ctrl+R</b></td><td>&nbsp;&nbsp;Trigger single scan</td></tr>"
           "<tr><td><b>Ctrl+F</b></td><td>&nbsp;&nbsp;Focus search filter</td></tr>"
           "<tr><td><b>Ctrl+I</b></td><td>&nbsp;&nbsp;Toggle AP Inspector drawer</td></tr>"
           "<tr><td><b>Ctrl+1..4</b></td><td>&nbsp;&nbsp;Switch graph tabs (2.4 / 5 / 6 GHz / "
           "Time)</td></tr>"
           "<tr><td><b>Ctrl+O</b></td><td>&nbsp;&nbsp;Open replay session JSON</td></tr>"
           "<tr><td><b>Ctrl+S</b></td><td>&nbsp;&nbsp;Save replay session JSON</td></tr>"
           "<tr><td><b>Ctrl+Shift+C</b></td><td>&nbsp;&nbsp;Export filtered table to CSV</td></tr>"
           "<tr><td><b>Ctrl+Shift+J</b></td><td>&nbsp;&nbsp;Export snapshot to JSON</td></tr>"
           "<tr><td><b>Ctrl+L</b></td><td>&nbsp;&nbsp;Clear AP table &amp; history</td></tr>"
           "<tr><td><b>Esc</b></td><td>&nbsp;&nbsp;Clear selection</td></tr>"
           "<tr><td><b>F1</b></td><td>&nbsp;&nbsp;Show this help dialog</td></tr>"
           "<tr><td><b>Ctrl+Q</b></td><td>&nbsp;&nbsp;Quit</td></tr>"
           "</table>");
    QMessageBox::information(this, tr("Keyboard Shortcuts"), text);
}

void MainWindow::showAboutDialog() {
    const QString aboutText =
        tr("<h3>%1 %2</h3>"
           "<p>A modern Qt6 Wi-Fi spectrum and channel analyzer for Linux.</p>"
           "<p>Clean-slate C++20 spiritual successor inspired by Warren Severin's "
           "<b>LinSSID</b> and <b>chunmeng/linssid-ex</b>.</p>"
           "<p>Created with <b>Gemini Neon</b>.</p>"
           "<p>Licensed under <b>GPL-3.0-or-later</b>.</p>")
            .arg(appDisplayTitle(), appVersionString());
    QMessageBox::about(this, tr("About %1").arg(appDisplayTitle()), aboutText);
}

void MainWindow::showHeaderContextMenu(const QPoint& pos) {
    if (m_columnsMenu != nullptr) {
        m_columnsMenu->exec(m_apTableView->horizontalHeader()->mapToGlobal(pos));
    }
}

void MainWindow::showTableContextMenu(const QPoint& pos) {
    const QModelIndex proxyIdx = m_apTableView->indexAt(pos);
    if (!proxyIdx.isValid()) {
        return;
    }
    const QModelIndex sourceIdx = m_filterProxyModel->mapToSource(proxyIdx);
    const TrackedAccessPoint* tracked = m_apTableModel->entryAt(sourceIdx.row());
    if (tracked == nullptr) {
        return;
    }

    const QString bssid = tracked->ap.bssid;
    const QString ssid = tracked->ap.displaySsid();
    const bool currentlyPlotted = tracked->plotEnabled;

    QMenu menu(this);
    QAction* copySsid = menu.addAction(tr("Copy SSID"));
    QAction* copyBssid = menu.addAction(tr("Copy BSSID"));
    menu.addSeparator();
    QAction* togglePlot =
        menu.addAction(currentlyPlotted ? tr("Hide from Graphs") : tr("Show on Graphs"));
    QAction* inspect = menu.addAction(tr("Inspect AP"));

    QAction* chosen = menu.exec(m_apTableView->viewport()->mapToGlobal(pos));
    if (chosen == copySsid) {
        QApplication::clipboard()->setText(ssid);
    } else if (chosen == copyBssid) {
        QApplication::clipboard()->setText(bssid);
    } else if (chosen == togglePlot) {
        m_apTableModel->setPlotEnabledForBssids({bssid}, !currentlyPlotted);
    } else if (chosen == inspect) {
        setInspectorVisible(true);
        if (const TrackedAccessPoint* latest = m_apTableModel->findByBssid(bssid)) {
            m_inspectorDrawer->setAccessPoint(*latest);
        }
    }
}

void MainWindow::resetDefaultColumns() {
    const int colCount = static_cast<int>(ApColumn::Count);
    for (int col = 0; col < colCount; ++col) {
        m_apTableView->setColumnHidden(col, isColumnHiddenByDefault(static_cast<ApColumn>(col)));
    }

    m_apTableView->setColumnWidth(static_cast<int>(ApColumn::Plot), 58);
    m_apTableView->setColumnWidth(static_cast<int>(ApColumn::Ssid), 190);
    m_apTableView->setColumnWidth(static_cast<int>(ApColumn::Bssid), 145);
    m_apTableView->setColumnWidth(static_cast<int>(ApColumn::Vendor), 195);
    m_apTableView->setColumnWidth(static_cast<int>(ApColumn::RouterModel), 140);
    m_apTableView->setColumnWidth(static_cast<int>(ApColumn::RouterName), 155);
    m_apTableView->setColumnWidth(static_cast<int>(ApColumn::Signal), 96);
    m_apTableView->setColumnWidth(static_cast<int>(ApColumn::Band), 72);
    m_apTableView->setColumnWidth(static_cast<int>(ApColumn::Channel), 120);
    m_apTableView->setColumnWidth(static_cast<int>(ApColumn::Frequency), 88);
    m_apTableView->setColumnWidth(static_cast<int>(ApColumn::Standard), 82);
    m_apTableView->setColumnWidth(static_cast<int>(ApColumn::Security), 130);
    m_apTableView->setColumnWidth(static_cast<int>(ApColumn::BssLoad), 76);
    m_apTableView->setColumnWidth(static_cast<int>(ApColumn::Stations), 68);
    m_apTableView->setColumnWidth(static_cast<int>(ApColumn::MaxRate), 92);
    m_apTableView->setColumnWidth(static_cast<int>(ApColumn::Country), 68);
    m_apTableView->setColumnWidth(static_cast<int>(ApColumn::LastSeen), 82);
    m_apTableView->setColumnWidth(static_cast<int>(ApColumn::FirstSeen), 82);

    syncColumnActions();
}

void MainWindow::syncColumnActions() {
    for (std::size_t i = 0; i < m_columnActions.size(); ++i) {
        const QSignalBlocker blocker(m_columnActions[i]);
        m_columnActions[i]->setChecked(!m_apTableView->isColumnHidden(static_cast<int>(i)));
    }
}

void MainWindow::updateSelectionInspector() {
    const QModelIndexList selected = m_apTableView->selectionModel()->selectedRows();
    if (selected.isEmpty()) {
        m_inspectorDrawer->clearSelection();
        m_graph24->setSelectedBssid({});
        m_graph5->setSelectedBssid({});
        m_graph6->setSelectedBssid({});
        m_timeGraph->setSelectedBssid({});
        return;
    }
    const QModelIndex sourceIdx = m_filterProxyModel->mapToSource(selected.first());
    if (const TrackedAccessPoint* tracked = m_apTableModel->entryAt(sourceIdx.row())) {
        m_inspectorDrawer->setAccessPoint(*tracked);
        m_graph24->setSelectedBssid(tracked->ap.bssid);
        m_graph5->setSelectedBssid(tracked->ap.bssid);
        m_graph6->setSelectedBssid(tracked->ap.bssid);
        m_timeGraph->setSelectedBssid(tracked->ap.bssid);
    }
}

void MainWindow::refreshInspectorIfShowing() {
    const QString bssid = m_inspectorDrawer->inspectedBssid();
    if (bssid.isEmpty()) {
        return;
    }
    if (const TrackedAccessPoint* tracked = m_apTableModel->findByBssid(bssid)) {
        m_inspectorDrawer->setAccessPoint(*tracked);
    } else {
        m_inspectorDrawer->clearSelection();
    }
}

void MainWindow::updateSummaryCounters() {
    const SummaryStats stats = m_apTableModel->summaryStats();
    const int visible = m_filterProxyModel->rowCount();
    m_summaryLabel->setText(tr("APs: %1/%2  |  2.4G: %3  5G: %4  6G: %5  |  Hidden: %6  Open: %7")
                                .arg(visible)
                                .arg(stats.total)
                                .arg(stats.band24)
                                .arg(stats.band5)
                                .arg(stats.band6)
                                .arg(stats.hidden)
                                .arg(stats.open));
}

void MainWindow::updateBackendIndicator() {
    const QString state = m_activeBackend->isRunning() ? tr("Running") : tr("Idle");
    m_backendLabel->setText(QStringLiteral("  %1 (%2)").arg(m_activeBackend->backendName(), state));
}

void MainWindow::refreshToolbarIcons() {
    const QColor iconColor = palette().color(QPalette::ButtonText);
    if (m_refreshBtn != nullptr) {
        m_refreshBtn->setIcon(
            makeTintedSvgIcon(QStringLiteral(":/linssid_ng/icons/refresh.svg"), iconColor));
    }
    if (m_scanOnceAction != nullptr) {
        m_scanOnceAction->setIcon(
            makeTintedSvgIcon(QStringLiteral(":/linssid_ng/icons/scan-once.svg"), iconColor));
    }
    if (m_inspectorAction != nullptr) {
        m_inspectorAction->setIcon(
            makeTintedSvgIcon(QStringLiteral(":/linssid_ng/icons/inspector.svg"), iconColor));
    }
    if (m_exportBtn != nullptr) {
        m_exportBtn->setIcon(
            makeTintedSvgIcon(QStringLiteral(":/linssid_ng/icons/export.svg"), iconColor));
    }
}

void MainWindow::refreshCharts() {
    if (m_graph24 != nullptr) {
        m_graph24->update();
    }
    if (m_graph5 != nullptr) {
        m_graph5->update();
    }
    if (m_graph6 != nullptr) {
        m_graph6->update();
    }
    if (m_timeGraph != nullptr) {
        m_timeGraph->refresh();
    }
}

void MainWindow::selectAccessPointByBssid(const QString& bssid) {
    if (bssid.isEmpty()) {
        m_apTableView->clearSelection();
        return;
    }
    const int rows = m_filterProxyModel->rowCount();
    for (int row = 0; row < rows; ++row) {
        const QModelIndex idx = m_filterProxyModel->index(row, 0);
        if (idx.data(ApDataRole::BssidRole).toString() == bssid) {
            m_apTableView->selectionModel()->select(idx, QItemSelectionModel::ClearAndSelect |
                                                             QItemSelectionModel::Rows);
            m_apTableView->scrollTo(idx, QAbstractItemView::EnsureVisible);
            return;
        }
    }
}

void MainWindow::applyAppTheme(AppTheme theme) {
    applyTheme(theme);
    m_apTableModel->setDarkBackground(isDarkPalette(palette()));
    refreshToolbarIcons();
    refreshCharts();
    syncThemeActions();
    if (m_noticeBanner != nullptr) {
        m_noticeBanner->refreshTheme();
    }
}

void MainWindow::syncThemeActions() {
    if (m_themeActionGroup == nullptr) {
        return;
    }
    const int active = static_cast<int>(currentTheme());
    for (QAction* action : m_themeActionGroup->actions()) {
        const QSignalBlocker blocker(action);
        action->setChecked(action->data().toInt() == active);
    }
}

void MainWindow::loadSettings() {
    QSettings settings;
    const QByteArray geom = settings.value(QStringLiteral("window/geometry")).toByteArray();
    if (!geom.isEmpty()) {
        restoreGeometry(geom);
    }
    const QByteArray outerState =
        settings.value(QStringLiteral("window/outerSplitter")).toByteArray();
    if (!outerState.isEmpty()) {
        m_outerSplitter->restoreState(outerState);
    }
    const QByteArray mainState =
        settings.value(QStringLiteral("window/mainSplitter")).toByteArray();
    if (!mainState.isEmpty()) {
        m_mainSplitter->restoreState(mainState);
    }
    const int headerColCount = settings.value(QStringLiteral("table/headerColumnCount"), 0).toInt();
    const QByteArray headerState =
        settings.value(QStringLiteral("table/headerState")).toByteArray();
    if (!headerState.isEmpty() && headerColCount == static_cast<int>(ApColumn::Count)) {
        m_apTableView->horizontalHeader()->restoreState(headerState);
    }

    const int modeVal =
        settings.value(QStringLiteral("scanner/mode"), static_cast<int>(ScanTriggerMode::Auto))
            .toInt();
    const int modeIdx = m_modeCombo->findData(modeVal);
    if (modeIdx >= 0) {
        m_modeCombo->setCurrentIndex(modeIdx);
    }

    const int intervalVal = settings.value(QStringLiteral("scanner/intervalMs"), 2000).toInt();
    const int intervalIdx = m_intervalCombo->findData(intervalVal);
    if (intervalIdx >= 0) {
        m_intervalCombo->setCurrentIndex(intervalIdx);
    }

    const bool inspectorVisible =
        settings.value(QStringLiteral("window/inspectorVisible"), false).toBool();
    setInspectorVisible(inspectorVisible);

    const AppTheme savedTheme = themeFromString(
        settings.value(QStringLiteral("ui/theme"), QStringLiteral("system")).toString());
    if (savedTheme != currentTheme()) {
        applyAppTheme(savedTheme);
    }
}

void MainWindow::saveSettings() const {
    QSettings settings;
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("window/outerSplitter"), m_outerSplitter->saveState());
    settings.setValue(QStringLiteral("window/mainSplitter"), m_mainSplitter->saveState());
    settings.setValue(QStringLiteral("table/headerColumnCount"), static_cast<int>(ApColumn::Count));
    settings.setValue(QStringLiteral("table/headerState"),
                      m_apTableView->horizontalHeader()->saveState());
    settings.setValue(QStringLiteral("scanner/mode"), m_modeCombo->currentData().toInt());
    settings.setValue(QStringLiteral("scanner/intervalMs"), m_intervalCombo->currentData().toInt());
    settings.setValue(QStringLiteral("window/inspectorVisible"), isInspectorVisible());
    settings.setValue(QStringLiteral("ui/theme"), themeToString(currentTheme()));
}

} // namespace linssid_ng
