// SPDX-License-Identifier: GPL-3.0-or-later
#include "backend/ReplayBackend.hpp"

#include "core/export/SnapshotSerializer.hpp"

#include <QFile>
#include <QJsonParseError>
#include <QTimer>
#include <algorithm>

namespace linssid_ng {

ReplayBackend::ReplayBackend(const OuiDatabase* ouiDb, QObject* parent)
    : IScanBackend(parent), m_ouiDb(ouiDb), m_timer(new QTimer(this)) {
    connect(m_timer, &QTimer::timeout, this, &ReplayBackend::emitNextSnapshot);
}

bool ReplayBackend::loadFromFile(const QString& path, QString* errorOut) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorOut != nullptr) {
            *errorOut =
                QStringLiteral("Failed to open replay file '%1': %2").arg(path, file.errorString());
        }
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("Invalid replay JSON in '%1': %2")
                            .arg(path, parseError.errorString());
        }
        return false;
    }

    return loadFromJson(doc, errorOut);
}

bool ReplayBackend::loadFromJson(const QJsonDocument& doc, QString* errorOut) {
    auto parsed = sessionFromJson(doc, m_ouiDb, errorOut);
    if (!parsed.has_value()) {
        return false;
    }
    setSnapshots(std::move(*parsed));
    return true;
}

void ReplayBackend::setSnapshots(std::vector<ScanSnapshot> snapshots) {
    m_snapshots = std::move(snapshots);
    m_currentIndex = 0;
}

void ReplayBackend::setLoop(bool loop) noexcept {
    m_loop = loop;
}

std::size_t ReplayBackend::snapshotCount() const noexcept {
    return m_snapshots.size();
}

std::size_t ReplayBackend::currentIndex() const noexcept {
    return m_currentIndex;
}

QString ReplayBackend::backendName() const {
    return QStringLiteral("Replay");
}

std::vector<InterfaceInfo> ReplayBackend::listInterfaces() const {
    return {InterfaceInfo{
        .name = QStringLiteral("replay0"),
        .ifIndex = 1U,
        .macAddress = QStringLiteral("02:00:00:00:00:01"),
        .driver = QStringLiteral("replay"),
        .supports24GHz = true,
        .supports5GHz = true,
        .supports6GHz = true,
    }};
}

bool ReplayBackend::isRunning() const {
    return m_running;
}

void ReplayBackend::start(const QString& /*interfaceName*/, int intervalMs) {
    if (m_snapshots.empty()) {
        emit errorOccurred(QStringLiteral("No replay snapshots loaded."));
        return;
    }
    const int safeInterval = std::max(10, intervalMs);
    m_timer->start(safeInterval);
    if (!m_running) {
        m_running = true;
        emit runningChanged(true);
    }
}

void ReplayBackend::stop() {
    m_timer->stop();
    if (m_running) {
        m_running = false;
        emit runningChanged(false);
    }
}

void ReplayBackend::triggerSingleScan(const QString& /*interfaceName*/) {
    if (m_snapshots.empty()) {
        emit errorOccurred(QStringLiteral("No replay snapshots loaded."));
        return;
    }
    emitNextSnapshot();
}

void ReplayBackend::emitNextSnapshot() {
    if (m_snapshots.empty()) {
        stop();
        return;
    }
    if (m_currentIndex >= m_snapshots.size()) {
        if (m_loop) {
            m_currentIndex = 0;
        } else {
            stop();
            return;
        }
    }

    const ScanSnapshot snapshot = m_snapshots[m_currentIndex];
    ++m_currentIndex;
    emit snapshotReady(snapshot);

    if (m_currentIndex >= m_snapshots.size()) {
        if (m_loop) {
            m_currentIndex = 0;
        } else if (m_running) {
            stop();
        }
    }
}

} // namespace linssid_ng
