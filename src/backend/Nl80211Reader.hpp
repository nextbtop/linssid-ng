// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/models/ScanSnapshot.hpp"

#include <QByteArray>
#include <QObject>
#include <QString>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

struct nl_sock;
class QSocketNotifier;

namespace linssid_ng {

class OuiDatabase;

struct NlSockDeleter {
    void operator()(nl_sock* sock) const noexcept;
};

class Nl80211Reader : public QObject {
    Q_OBJECT

  public:
    explicit Nl80211Reader(const OuiDatabase* ouiDb = nullptr, QObject* parent = nullptr);
    ~Nl80211Reader() override;

    bool initialize(QString* errorOut = nullptr);

    [[nodiscard]] bool isAvailable() const noexcept;
    [[nodiscard]] bool hasEventWatcher() const noexcept;

    [[nodiscard]] std::vector<InterfaceInfo> listInterfaces(QString* errorOut = nullptr) const;
    [[nodiscard]] std::optional<ScanSnapshot> readScanCache(std::uint32_t ifIndex,
                                                            const QString& interfaceName,
                                                            const QString& backendLabel,
                                                            QString* errorOut = nullptr) const;

    [[nodiscard]] static QByteArray mergeIeBlobs(const QByteArray& primaryIes,
                                                 const QByteArray& beaconIes);
    [[nodiscard]] static QString formatMacBytes(const std::uint8_t* bytes, std::size_t len);

  signals:
    void scanResultsAvailable(std::uint32_t ifIndex);
    void scanAborted(std::uint32_t ifIndex);

  private:
    void handleEventSocketReadable();
    bool setupEventWatcher();

    const OuiDatabase* m_ouiDb = nullptr;
    std::unique_ptr<nl_sock, NlSockDeleter> m_cmdSock;
    std::unique_ptr<nl_sock, NlSockDeleter> m_eventSock;
    QSocketNotifier* m_eventNotifier = nullptr;
    int m_familyId = -1;
};

} // namespace linssid_ng
