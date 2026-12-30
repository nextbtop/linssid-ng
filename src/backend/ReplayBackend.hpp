// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "backend/IScanBackend.hpp"

#include <QJsonDocument>
#include <QString>
#include <cstddef>
#include <vector>

class QTimer;

namespace linssid_ng {

class OuiDatabase;

class ReplayBackend : public IScanBackend {
    Q_OBJECT

  public:
    explicit ReplayBackend(const OuiDatabase* ouiDb = nullptr, QObject* parent = nullptr);

    bool loadFromFile(const QString& path, QString* errorOut = nullptr);
    bool loadFromJson(const QJsonDocument& doc, QString* errorOut = nullptr);
    void setSnapshots(std::vector<ScanSnapshot> snapshots);
    void setLoop(bool loop) noexcept;

    [[nodiscard]] std::size_t snapshotCount() const noexcept;
    [[nodiscard]] std::size_t currentIndex() const noexcept;

    [[nodiscard]] QString backendName() const override;
    [[nodiscard]] std::vector<InterfaceInfo> listInterfaces() const override;
    [[nodiscard]] bool isRunning() const override;

    void start(const QString& interfaceName, int intervalMs) override;
    void stop() override;
    void triggerSingleScan(const QString& interfaceName) override;

  private:
    void emitNextSnapshot();

    const OuiDatabase* m_ouiDb = nullptr;
    QTimer* m_timer = nullptr;
    std::vector<ScanSnapshot> m_snapshots;
    std::size_t m_currentIndex = 0;
    bool m_loop = true;
    bool m_running = false;
};

} // namespace linssid_ng
