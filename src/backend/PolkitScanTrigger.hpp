// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QObject>
#include <QProcess>
#include <QString>
#include <cstdint>
#include <optional>

namespace linssid_ng {

class PolkitScanTrigger : public QObject {
    Q_OBJECT

  public:
    explicit PolkitScanTrigger(QObject* parent = nullptr);
    ~PolkitScanTrigger() override;

    void setHelperOverride(const QString& programPath, bool usePkexec);

    [[nodiscard]] QString resolveHelperPath() const;
    [[nodiscard]] bool isHelperAvailable() const;
    [[nodiscard]] bool isSessionActive() const noexcept;

    void startSession();
    void stopSession();
    void requestScan(std::uint32_t ifIndex);

  signals:
    void sessionReady();
    void sessionStopped();
    void scanTriggered(std::uint32_t ifIndex);
    void scanBusy(std::uint32_t ifIndex);
    void triggerError(const QString& message);

  private:
    void handleStdoutReady();
    void handleStderrReady();
    void handleProcessLine(const QByteArray& rawLine);
    void handleProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void handleProcessError(QProcess::ProcessError error);
    void writeCommand(const QByteArray& command);

    QProcess* m_process = nullptr;
    QString m_helperOverride;
    bool m_usePkexec = true;
    bool m_ready = false;
    bool m_stopping = false;
    std::optional<std::uint32_t> m_pendingIfIndex;
    std::optional<std::uint32_t> m_inFlightIfIndex;
    QByteArray m_stdoutBuffer;
};

} // namespace linssid_ng
