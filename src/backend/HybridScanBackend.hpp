// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "backend/DbusScanTrigger.hpp"
#include "backend/IScanBackend.hpp"
#include "backend/Nl80211Reader.hpp"
#include "backend/PolkitScanTrigger.hpp"

#include <QString>
#include <cstdint>
#include <optional>
#include <vector>

class QTimer;

namespace linssid_ng {

class OuiDatabase;

class HybridScanBackend : public IScanBackend {
    Q_OBJECT

  public:
    explicit HybridScanBackend(const OuiDatabase* ouiDb = nullptr, QObject* parent = nullptr);
    ~HybridScanBackend() override;

    void setTriggerMode(ScanTriggerMode mode);
    [[nodiscard]] ScanTriggerMode triggerMode() const noexcept;

    [[nodiscard]] DbusScanTrigger::DbusDaemon detectedDbusDaemon() const;
    [[nodiscard]] bool isPolkitHelperAvailable() const;
    [[nodiscard]] bool isNl80211Available() const noexcept;

    [[nodiscard]] QString backendName() const override;
    [[nodiscard]] std::vector<InterfaceInfo> listInterfaces() const override;
    [[nodiscard]] bool isRunning() const override;

    void start(const QString& interfaceName, int intervalMs) override;
    void stop() override;
    void triggerSingleScan(const QString& interfaceName) override;

  private:
    std::optional<std::uint32_t> resolveIfIndex(const QString& interfaceName,
                                                QString* errorOut) const;
    ScanTriggerMode effectiveMode() const;
    void dispatchTrigger(const QString& interfaceName, std::uint32_t ifIndex);
    void readAndEmitCache(const QString& interfaceName, std::uint32_t ifIndex);
    void onTimerTick();

    Nl80211Reader m_reader;
    DbusScanTrigger m_dbusTrigger;
    PolkitScanTrigger m_polkitTrigger;
    QTimer* m_timer = nullptr;

    ScanTriggerMode m_mode = ScanTriggerMode::Auto;
    QString m_activeInterface;
    std::uint32_t m_activeIfIndex = 0;
    bool m_running = false;
};

} // namespace linssid_ng
