// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMetaType>
#include <QObject>
#include <QString>
#include <cstdint>

namespace linssid_ng {

class DbusScanTrigger : public QObject {
    Q_OBJECT

  public:
    enum class DbusDaemon : std::uint8_t {
        None = 0,
        NetworkManager,
        Iwd,
    };

    explicit DbusScanTrigger(QObject* parent = nullptr);

    [[nodiscard]] DbusDaemon detectDaemon() const;
    [[nodiscard]] static QString daemonName(DbusDaemon daemon);

    void requestScan(const QString& interfaceName);

  signals:
    void scanTriggered(const QString& interfaceName,
                       linssid_ng::DbusScanTrigger::DbusDaemon daemon);
    void scanRateLimited(const QString& interfaceName, const QString& reason);
    void triggerError(const QString& message);

  private:
    void requestNetworkManagerScan(const QString& interfaceName);
    void requestIwdScan(const QString& interfaceName);
};

} // namespace linssid_ng

Q_DECLARE_METATYPE(linssid_ng::DbusScanTrigger::DbusDaemon)
