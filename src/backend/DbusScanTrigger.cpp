// SPDX-License-Identifier: GPL-3.0-or-later
#include "backend/DbusScanTrigger.hpp"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QVariantMap>

namespace linssid_ng {

namespace {

inline constexpr const char* kNmService = "org.freedesktop.NetworkManager";
inline constexpr const char* kNmPath = "/org/freedesktop/NetworkManager";
inline constexpr const char* kNmIface = "org.freedesktop.NetworkManager";
inline constexpr const char* kNmWirelessIface = "org.freedesktop.NetworkManager.Device.Wireless";

inline constexpr const char* kIwdService = "net.connman.iwd";
inline constexpr const char* kIwdDeviceIface = "net.connman.iwd.Device";
inline constexpr const char* kIwdStationIface = "net.connman.iwd.Station";
inline constexpr const char* kObjectManagerIface = "org.freedesktop.DBus.ObjectManager";

bool isNmRateLimitError(const QString& text) {
    return text.contains(QStringLiteral("Scanning not allowed"), Qt::CaseInsensitive) ||
           text.contains(QStringLiteral("already in progress"), Qt::CaseInsensitive) ||
           text.contains(QStringLiteral("Busy"), Qt::CaseInsensitive);
}

QString findIwdStationPath(const QDBusArgument& arg, const QString& interfaceName) {
    QString foundPath;
    arg.beginMap();
    while (!arg.atEnd()) {
        QDBusObjectPath objectPath;
        QString matchedName;
        bool hasStation = false;

        arg.beginMapEntry();
        arg >> objectPath;
        arg.beginMap();
        while (!arg.atEnd()) {
            QString ifaceName;
            QVariantMap props;
            arg.beginMapEntry();
            arg >> ifaceName >> props;
            arg.endMapEntry();

            if (ifaceName == QLatin1String(kIwdDeviceIface)) {
                matchedName = props.value(QStringLiteral("Name")).toString();
            } else if (ifaceName == QLatin1String(kIwdStationIface)) {
                hasStation = true;
            }
        }
        arg.endMap();
        arg.endMapEntry();

        if (hasStation && matchedName == interfaceName) {
            foundPath = objectPath.path();
            break;
        }
    }
    arg.endMap();
    return foundPath;
}

} // namespace

DbusScanTrigger::DbusScanTrigger(QObject* parent) : QObject(parent) {}

DbusScanTrigger::DbusDaemon DbusScanTrigger::detectDaemon() const {
    const QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        return DbusDaemon::None;
    }
    QDBusConnectionInterface* iface = bus.interface();
    if (iface == nullptr) {
        return DbusDaemon::None;
    }
    if (iface->isServiceRegistered(QString::fromLatin1(kNmService))) {
        return DbusDaemon::NetworkManager;
    }
    if (iface->isServiceRegistered(QString::fromLatin1(kIwdService))) {
        return DbusDaemon::Iwd;
    }
    return DbusDaemon::None;
}

QString DbusScanTrigger::daemonName(DbusDaemon daemon) {
    switch (daemon) {
    case DbusDaemon::NetworkManager:
        return QStringLiteral("NetworkManager");
    case DbusDaemon::Iwd:
        return QStringLiteral("iwd");
    case DbusDaemon::None:
        return QStringLiteral("None");
    }
    return QStringLiteral("None");
}

void DbusScanTrigger::requestScan(const QString& interfaceName) {
    switch (detectDaemon()) {
    case DbusDaemon::NetworkManager:
        requestNetworkManagerScan(interfaceName);
        break;
    case DbusDaemon::Iwd:
        requestIwdScan(interfaceName);
        break;
    case DbusDaemon::None:
        emit triggerError(QStringLiteral("Neither NetworkManager nor iwd is available on D-Bus."));
        break;
    }
}

void DbusScanTrigger::requestNetworkManagerScan(const QString& interfaceName) {
    QDBusConnection bus = QDBusConnection::systemBus();
    QDBusMessage getDev = QDBusMessage::createMethodCall(
        QString::fromLatin1(kNmService), QString::fromLatin1(kNmPath),
        QString::fromLatin1(kNmIface), QStringLiteral("GetDeviceByIpIface"));
    getDev << interfaceName;

    auto* devWatcher = new QDBusPendingCallWatcher(bus.asyncCall(getDev), this);
    connect(devWatcher, &QDBusPendingCallWatcher::finished, this,
            [this, interfaceName, devWatcher](QDBusPendingCallWatcher* /*self*/) {
                QDBusPendingReply<QDBusObjectPath> reply(*devWatcher);
                devWatcher->deleteLater();
                if (reply.isError()) {
                    emit triggerError(QStringLiteral("NetworkManager lookup failed for '%1': %2")
                                          .arg(interfaceName, reply.error().message()));
                    return;
                }

                const QString devPath = reply.value().path();
                if (devPath.isEmpty() || devPath == QLatin1String("/")) {
                    emit triggerError(
                        QStringLiteral("NetworkManager returned no device path for '%1'.")
                            .arg(interfaceName));
                    return;
                }

                QDBusConnection sysBus = QDBusConnection::systemBus();
                QDBusMessage scanCall = QDBusMessage::createMethodCall(
                    QString::fromLatin1(kNmService), devPath, QString::fromLatin1(kNmWirelessIface),
                    QStringLiteral("RequestScan"));
                scanCall << QVariantMap{};

                auto* scanWatcher = new QDBusPendingCallWatcher(sysBus.asyncCall(scanCall), this);
                connect(scanWatcher, &QDBusPendingCallWatcher::finished, this,
                        [this, interfaceName, scanWatcher](QDBusPendingCallWatcher* /*self*/) {
                            QDBusPendingReply<> scanReply(*scanWatcher);
                            scanWatcher->deleteLater();
                            if (scanReply.isError()) {
                                const QString errText = scanReply.error().message();
                                if (isNmRateLimitError(errText)) {
                                    emit scanRateLimited(interfaceName, errText);
                                } else {
                                    emit triggerError(
                                        QStringLiteral("NetworkManager RequestScan failed: %1")
                                            .arg(errText));
                                }
                                return;
                            }
                            emit scanTriggered(interfaceName, DbusDaemon::NetworkManager);
                        });
            });
}

void DbusScanTrigger::requestIwdScan(const QString& interfaceName) {
    QDBusConnection bus = QDBusConnection::systemBus();
    QDBusMessage getObjects = QDBusMessage::createMethodCall(
        QString::fromLatin1(kIwdService), QStringLiteral("/"),
        QString::fromLatin1(kObjectManagerIface), QStringLiteral("GetManagedObjects"));

    auto* objectsWatcher = new QDBusPendingCallWatcher(bus.asyncCall(getObjects), this);
    connect(
        objectsWatcher, &QDBusPendingCallWatcher::finished, this,
        [this, interfaceName, objectsWatcher](QDBusPendingCallWatcher* /*self*/) {
            const QDBusMessage reply = objectsWatcher->reply();
            objectsWatcher->deleteLater();
            if (reply.type() == QDBusMessage::ErrorMessage) {
                emit triggerError(
                    QStringLiteral("iwd GetManagedObjects failed: %1").arg(reply.errorMessage()));
                return;
            }
            if (reply.arguments().isEmpty() ||
                !reply.arguments().at(0).canConvert<QDBusArgument>()) {
                emit triggerError(
                    QStringLiteral("iwd GetManagedObjects returned an unexpected payload."));
                return;
            }

            const auto objectsArg = reply.arguments().at(0).value<QDBusArgument>();
            const QString stationPath = findIwdStationPath(objectsArg, interfaceName);
            if (stationPath.isEmpty()) {
                emit triggerError(
                    QStringLiteral("iwd Station not found for interface '%1'.").arg(interfaceName));
                return;
            }

            QDBusConnection sysBus = QDBusConnection::systemBus();
            QDBusMessage scanCall = QDBusMessage::createMethodCall(
                QString::fromLatin1(kIwdService), stationPath,
                QString::fromLatin1(kIwdStationIface), QStringLiteral("Scan"));

            auto* scanWatcher = new QDBusPendingCallWatcher(sysBus.asyncCall(scanCall), this);
            connect(scanWatcher, &QDBusPendingCallWatcher::finished, this,
                    [this, interfaceName, scanWatcher](QDBusPendingCallWatcher* /*self*/) {
                        QDBusPendingReply<> scanReply(*scanWatcher);
                        scanWatcher->deleteLater();
                        if (scanReply.isError()) {
                            const QString errName = scanReply.error().name();
                            const QString errMsg = scanReply.error().message();
                            if (errName.endsWith(QStringLiteral("InProgress")) ||
                                errName.endsWith(QStringLiteral("Busy"))) {
                                emit scanRateLimited(interfaceName, errMsg);
                            } else {
                                emit triggerError(
                                    QStringLiteral("iwd Station.Scan failed: %1").arg(errMsg));
                            }
                            return;
                        }
                        emit scanTriggered(interfaceName, DbusDaemon::Iwd);
                    });
        });
}

} // namespace linssid_ng
