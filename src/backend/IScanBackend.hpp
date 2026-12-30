// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/models/ScanSnapshot.hpp"

#include <QObject>
#include <QString>
#include <cstdint>
#include <vector>

namespace linssid_ng {

enum class ScanTriggerMode : std::uint8_t {
    Auto = 0,
    DbusOnly,
    FastActiveHelper,
    PassiveOnly,
};

class IScanBackend : public QObject {
    Q_OBJECT

  public:
    explicit IScanBackend(QObject* parent = nullptr) : QObject(parent) {}
    ~IScanBackend() override = default;

    [[nodiscard]] virtual QString backendName() const = 0;
    [[nodiscard]] virtual std::vector<InterfaceInfo> listInterfaces() const = 0;
    [[nodiscard]] virtual bool isRunning() const = 0;

    virtual void start(const QString& interfaceName, int intervalMs) = 0;
    virtual void stop() = 0;
    virtual void triggerSingleScan(const QString& interfaceName) = 0;

  signals:
    void snapshotReady(const linssid_ng::ScanSnapshot& snapshot);
    void statusMessage(const QString& message);
    void errorOccurred(const QString& message);
    void runningChanged(bool running);
};

} // namespace linssid_ng
