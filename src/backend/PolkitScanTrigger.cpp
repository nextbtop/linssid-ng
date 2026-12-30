// SPDX-License-Identifier: GPL-3.0-or-later
#include "backend/PolkitScanTrigger.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace linssid_ng {

namespace {

bool isExecutableFile(const QString& path) {
    if (path.isEmpty()) {
        return false;
    }
    const QFileInfo info(path);
    return info.exists() && info.isFile() && info.isExecutable();
}

} // namespace

PolkitScanTrigger::PolkitScanTrigger(QObject* parent)
    : QObject(parent), m_process(new QProcess(this)) {
    connect(m_process, &QProcess::readyReadStandardOutput, this,
            &PolkitScanTrigger::handleStdoutReady);
    connect(m_process, &QProcess::readyReadStandardError, this,
            &PolkitScanTrigger::handleStderrReady);
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            &PolkitScanTrigger::handleProcessFinished);
    connect(m_process, &QProcess::errorOccurred, this, &PolkitScanTrigger::handleProcessError);
}

PolkitScanTrigger::~PolkitScanTrigger() {
    stopSession();
}

void PolkitScanTrigger::setHelperOverride(const QString& programPath, bool usePkexec) {
    m_helperOverride = programPath;
    m_usePkexec = usePkexec;
}

QString PolkitScanTrigger::resolveHelperPath() const {
    if (!m_helperOverride.isEmpty()) {
        return m_helperOverride;
    }

    const QString envPath = qEnvironmentVariable("LINSSID_NG_HELPER_PATH");
    if (isExecutableFile(envPath)) {
        return envPath;
    }

#ifdef LINSSID_NG_HELPER_INSTALL_PATH
    const QString installPath = QString::fromUtf8(LINSSID_NG_HELPER_INSTALL_PATH);
    if (isExecutableFile(installPath)) {
        return installPath;
    }
#endif

    const QString appDir = QCoreApplication::applicationDirPath();
    if (!appDir.isEmpty()) {
        const QDir dir(appDir);
        const QString sibling = dir.filePath(QStringLiteral("linssid-ng-scan-helper"));
        if (isExecutableFile(sibling)) {
            return sibling;
        }
        const QString buildSubdir =
            dir.filePath(QStringLiteral("src/helper/linssid-ng-scan-helper"));
        if (isExecutableFile(buildSubdir)) {
            return buildSubdir;
        }
        const QString parentBuildSubdir =
            dir.filePath(QStringLiteral("../src/helper/linssid-ng-scan-helper"));
        if (isExecutableFile(parentBuildSubdir)) {
            return QFileInfo(parentBuildSubdir).canonicalFilePath();
        }
    }

    return {};
}

bool PolkitScanTrigger::isHelperAvailable() const {
    const QString helperPath = resolveHelperPath();
    if (!isExecutableFile(helperPath)) {
        return false;
    }
    if (m_usePkexec) {
        return !QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty();
    }
    return true;
}

bool PolkitScanTrigger::isSessionActive() const noexcept {
    return m_process->state() != QProcess::NotRunning && m_ready;
}

void PolkitScanTrigger::startSession() {
    if (m_process->state() != QProcess::NotRunning) {
        return;
    }

    const QString helperPath = resolveHelperPath();
    if (!isExecutableFile(helperPath)) {
        emit triggerError(QStringLiteral("Scan helper binary is not installed or not executable."));
        return;
    }

    m_ready = false;
    m_stopping = false;
    m_stdoutBuffer.clear();
    m_inFlightIfIndex.reset();

    if (m_usePkexec) {
        const QString pkexecPath = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
        if (pkexecPath.isEmpty()) {
            emit triggerError(QStringLiteral("pkexec is not available on this system."));
            return;
        }
        m_process->start(pkexecPath, {QStringLiteral("--disable-internal-agent"), helperPath});
    } else {
        m_process->start(helperPath, {});
    }
}

void PolkitScanTrigger::stopSession() {
    m_pendingIfIndex.reset();
    m_inFlightIfIndex.reset();
    m_ready = false;

    if (m_process->state() == QProcess::NotRunning) {
        return;
    }

    m_stopping = true;
    m_process->write("QUIT\n");
    m_process->closeWriteChannel();
    if (!m_process->waitForFinished(500)) {
        m_process->terminate();
        if (!m_process->waitForFinished(300)) {
            m_process->kill();
            m_process->waitForFinished(300);
        }
    }
    m_stopping = false;
}

void PolkitScanTrigger::requestScan(std::uint32_t ifIndex) {
    if (ifIndex == 0U) {
        emit triggerError(QStringLiteral("Invalid wireless interface index."));
        return;
    }

    if (m_process->state() == QProcess::NotRunning) {
        m_pendingIfIndex = ifIndex;
        startSession();
        return;
    }

    if (!m_ready) {
        m_pendingIfIndex = ifIndex;
        return;
    }

    if (m_inFlightIfIndex.has_value()) {
        m_pendingIfIndex = ifIndex;
        return;
    }

    m_inFlightIfIndex = ifIndex;
    writeCommand(QByteArray("SCAN ") + QByteArray::number(ifIndex) + '\n');
}

void PolkitScanTrigger::writeCommand(const QByteArray& command) {
    if (m_process->state() == QProcess::Running) {
        m_process->write(command);
    }
}

void PolkitScanTrigger::handleStdoutReady() {
    m_stdoutBuffer.append(m_process->readAllStandardOutput());
    while (true) {
        const qsizetype newlinePos = m_stdoutBuffer.indexOf('\n');
        if (newlinePos < 0) {
            break;
        }
        QByteArray line = m_stdoutBuffer.left(newlinePos);
        m_stdoutBuffer.remove(0, newlinePos + 1);
        if (!line.isEmpty() && line.endsWith('\r')) {
            line.chop(1);
        }
        if (!line.isEmpty()) {
            handleProcessLine(line);
        }
    }
}

void PolkitScanTrigger::handleStderrReady() {
    // Drain stderr to prevent blocking child pipes; errors are reported via stdout/exit code.
    (void)m_process->readAllStandardError();
}

void PolkitScanTrigger::handleProcessLine(const QByteArray& rawLine) {
    if (rawLine == "READY") {
        m_ready = true;
        emit sessionReady();
        if (m_pendingIfIndex.has_value() && !m_inFlightIfIndex.has_value()) {
            const std::uint32_t nextIdx = *m_pendingIfIndex;
            m_pendingIfIndex.reset();
            requestScan(nextIdx);
        }
        return;
    }

    if (rawLine == "BYE") {
        return;
    }

    const std::uint32_t finishedIdx = m_inFlightIfIndex.value_or(0U);
    m_inFlightIfIndex.reset();

    if (rawLine == "OK") {
        emit scanTriggered(finishedIdx);
    } else if (rawLine == "BUSY") {
        emit scanBusy(finishedIdx);
    } else if (rawLine.startsWith("ERR")) {
        emit triggerError(
            QStringLiteral("Scan helper error: %1").arg(QString::fromLatin1(rawLine)));
    }

    if (m_pendingIfIndex.has_value() && m_ready) {
        const std::uint32_t nextIdx = *m_pendingIfIndex;
        m_pendingIfIndex.reset();
        requestScan(nextIdx);
    }
}

void PolkitScanTrigger::handleProcessFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    const bool wasStopping = m_stopping;
    m_ready = false;
    m_inFlightIfIndex.reset();
    m_pendingIfIndex.reset();

    if (!wasStopping) {
        if (exitStatus == QProcess::CrashExit) {
            emit triggerError(QStringLiteral("Scan helper process crashed."));
        } else if (m_usePkexec && exitCode == 126) {
            emit triggerError(QStringLiteral("Authentication canceled by user."));
        } else if (m_usePkexec && exitCode == 127) {
            emit triggerError(
                QStringLiteral("Privilege elevation failed or pkexec is unavailable."));
        } else if (exitCode != 0) {
            emit triggerError(QStringLiteral("Scan helper exited with code %1.").arg(exitCode));
        }
    }

    emit sessionStopped();
}

void PolkitScanTrigger::handleProcessError(QProcess::ProcessError error) {
    if (m_stopping) {
        return;
    }
    if (error == QProcess::FailedToStart) {
        m_ready = false;
        m_pendingIfIndex.reset();
        m_inFlightIfIndex.reset();
        emit triggerError(QStringLiteral("Failed to launch scan helper process."));
    }
}

} // namespace linssid_ng
