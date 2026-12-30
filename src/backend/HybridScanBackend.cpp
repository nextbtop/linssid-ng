// SPDX-License-Identifier: GPL-3.0-or-later
#include "backend/HybridScanBackend.hpp"

#include <QTimer>
#include <algorithm>

namespace linssid_ng {

HybridScanBackend::HybridScanBackend(const OuiDatabase* ouiDb, QObject* parent)
    : IScanBackend(parent), m_reader(ouiDb, this), m_dbusTrigger(this), m_polkitTrigger(this),
      m_timer(new QTimer(this)) {
    QString initError;
    if (!m_reader.initialize(&initError)) {
        emit statusMessage(initError);
    }

    connect(m_timer, &QTimer::timeout, this, &HybridScanBackend::onTimerTick);

    connect(&m_reader, &Nl80211Reader::scanResultsAvailable, this, [this](std::uint32_t ifIndex) {
        if (!m_running) {
            return;
        }
        if (ifIndex == 0U || ifIndex == m_activeIfIndex) {
            readAndEmitCache(m_activeInterface, m_activeIfIndex);
        }
    });

    connect(&m_reader, &Nl80211Reader::scanAborted, this, [this](std::uint32_t ifIndex) {
        if (m_running && (ifIndex == 0U || ifIndex == m_activeIfIndex)) {
            emit statusMessage(QStringLiteral("Scan aborted by driver or system."));
        }
    });

    connect(&m_dbusTrigger, &DbusScanTrigger::scanTriggered, this,
            [this](const QString& iface, DbusScanTrigger::DbusDaemon daemon) {
                emit statusMessage(QStringLiteral("Scan requested on %1 via %2.")
                                       .arg(iface, DbusScanTrigger::daemonName(daemon)));
            });
    connect(&m_dbusTrigger, &DbusScanTrigger::scanRateLimited, this,
            [this](const QString& iface, const QString& reason) {
                emit statusMessage(
                    QStringLiteral("Scan throttled on %1 (%2); reading kernel cache.")
                        .arg(iface, reason));
            });
    connect(&m_dbusTrigger, &DbusScanTrigger::triggerError, this,
            &HybridScanBackend::errorOccurred);

    connect(&m_polkitTrigger, &PolkitScanTrigger::scanTriggered, this, [this](std::uint32_t) {
        emit statusMessage(QStringLiteral("Active scan triggered via Polkit helper."));
    });
    connect(&m_polkitTrigger, &PolkitScanTrigger::scanBusy, this, [this](std::uint32_t) {
        emit statusMessage(QStringLiteral("Wireless adapter is busy scanning."));
    });
    connect(&m_polkitTrigger, &PolkitScanTrigger::triggerError, this,
            &HybridScanBackend::errorOccurred);
}

HybridScanBackend::~HybridScanBackend() {
    stop();
}

void HybridScanBackend::setTriggerMode(ScanTriggerMode mode) {
    if (m_mode == mode) {
        return;
    }
    m_mode = mode;
    if (m_mode != ScanTriggerMode::FastActiveHelper && m_polkitTrigger.isSessionActive()) {
        m_polkitTrigger.stopSession();
    }
}

ScanTriggerMode HybridScanBackend::triggerMode() const noexcept {
    return m_mode;
}

DbusScanTrigger::DbusDaemon HybridScanBackend::detectedDbusDaemon() const {
    return m_dbusTrigger.detectDaemon();
}

bool HybridScanBackend::isPolkitHelperAvailable() const {
    return m_polkitTrigger.isHelperAvailable();
}

bool HybridScanBackend::isNl80211Available() const noexcept {
    return m_reader.isAvailable();
}

ScanTriggerMode HybridScanBackend::effectiveMode() const {
    if (m_mode != ScanTriggerMode::Auto) {
        return m_mode;
    }
    if (m_dbusTrigger.detectDaemon() != DbusScanTrigger::DbusDaemon::None) {
        return ScanTriggerMode::DbusOnly;
    }
    return ScanTriggerMode::PassiveOnly;
}

QString HybridScanBackend::backendName() const {
    switch (effectiveMode()) {
    case ScanTriggerMode::DbusOnly:
        return QStringLiteral("nl80211 + %1")
            .arg(DbusScanTrigger::daemonName(m_dbusTrigger.detectDaemon()));
    case ScanTriggerMode::FastActiveHelper:
        return QStringLiteral("nl80211 + Polkit Helper");
    case ScanTriggerMode::PassiveOnly:
    case ScanTriggerMode::Auto:
        return QStringLiteral("nl80211 (Passive)");
    }
    return QStringLiteral("nl80211 (Passive)");
}

std::vector<InterfaceInfo> HybridScanBackend::listInterfaces() const {
    if (!m_reader.isAvailable()) {
        return {};
    }
    return m_reader.listInterfaces();
}

bool HybridScanBackend::isRunning() const {
    return m_running;
}

std::optional<std::uint32_t> HybridScanBackend::resolveIfIndex(const QString& interfaceName,
                                                               QString* errorOut) const {
    if (!m_reader.isAvailable()) {
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("nl80211 is not available on this system.");
        }
        return std::nullopt;
    }
    const std::vector<InterfaceInfo> ifaces = m_reader.listInterfaces(errorOut);
    for (const InterfaceInfo& info : ifaces) {
        if (info.name == interfaceName) {
            return info.ifIndex;
        }
    }
    if (errorOut != nullptr && errorOut->isEmpty()) {
        *errorOut = QStringLiteral("Wireless interface '%1' was not found.").arg(interfaceName);
    }
    return std::nullopt;
}

void HybridScanBackend::start(const QString& interfaceName, int intervalMs) {
    QString err;
    const std::optional<std::uint32_t> ifIndex = resolveIfIndex(interfaceName, &err);
    if (!ifIndex.has_value()) {
        emit errorOccurred(err);
        return;
    }

    m_activeInterface = interfaceName;
    m_activeIfIndex = *ifIndex;

    if (!m_running) {
        m_running = true;
        emit runningChanged(true);
    }

    readAndEmitCache(m_activeInterface, m_activeIfIndex);
    dispatchTrigger(m_activeInterface, m_activeIfIndex);
    m_timer->start(std::max(1000, intervalMs));
}

void HybridScanBackend::stop() {
    m_timer->stop();
    m_polkitTrigger.stopSession();
    m_activeInterface.clear();
    m_activeIfIndex = 0;

    if (m_running) {
        m_running = false;
        emit runningChanged(false);
    }
}

void HybridScanBackend::triggerSingleScan(const QString& interfaceName) {
    QString err;
    const std::optional<std::uint32_t> ifIndex = resolveIfIndex(interfaceName, &err);
    if (!ifIndex.has_value()) {
        emit errorOccurred(err);
        return;
    }
    readAndEmitCache(interfaceName, *ifIndex);
    dispatchTrigger(interfaceName, *ifIndex);
}

void HybridScanBackend::dispatchTrigger(const QString& interfaceName, std::uint32_t ifIndex) {
    switch (effectiveMode()) {
    case ScanTriggerMode::DbusOnly:
        m_dbusTrigger.requestScan(interfaceName);
        break;
    case ScanTriggerMode::FastActiveHelper:
        if (!m_polkitTrigger.isHelperAvailable()) {
            emit errorOccurred(QStringLiteral(
                "Polkit scan helper is unavailable; switch to D-Bus Auto or Passive mode."));
            return;
        }
        m_polkitTrigger.requestScan(ifIndex);
        break;
    case ScanTriggerMode::PassiveOnly:
    case ScanTriggerMode::Auto:
        break;
    }
}

void HybridScanBackend::readAndEmitCache(const QString& interfaceName, std::uint32_t ifIndex) {
    QString err;
    const std::optional<ScanSnapshot> snapshot =
        m_reader.readScanCache(ifIndex, interfaceName, backendName(), &err);
    if (!snapshot.has_value()) {
        emit errorOccurred(err);
        return;
    }
    emit snapshotReady(*snapshot);
}

void HybridScanBackend::onTimerTick() {
    if (!m_running || m_activeIfIndex == 0U) {
        return;
    }
    readAndEmitCache(m_activeInterface, m_activeIfIndex);
    dispatchTrigger(m_activeInterface, m_activeIfIndex);
}

} // namespace linssid_ng
