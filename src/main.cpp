// SPDX-License-Identifier: GPL-3.0-or-later
#include "backend/Nl80211Reader.hpp"
#include "core/AppInfo.hpp"
#include "core/oui/OuiDatabase.hpp"
#include "linssid_ng/Version.hpp"
#include "ui/MainWindow.hpp"
#include "ui/UiIcons.hpp"

#include <QApplication>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QMessageBox>
#include <QStringList>
#include <QTextStream>
#include <cstring>

namespace {

bool isHeadlessCliInvocation(int argc, char* argv[]) noexcept {
    for (int i = 1; i < argc; ++i) {
        const char* arg = argv[i];
        if (std::strcmp(arg, "-h") == 0 || std::strcmp(arg, "--help") == 0 ||
            std::strcmp(arg, "-v") == 0 || std::strcmp(arg, "--version") == 0 ||
            std::strcmp(arg, "--list-interfaces") == 0 || std::strcmp(arg, "--scan-once") == 0 ||
            std::strncmp(arg, "--scan-once=", 12) == 0) {
            return true;
        }
    }
    return false;
}

void configureMetadata() {
    QCoreApplication::setApplicationName(QString::fromLatin1(linssid_ng::kBinaryName));
    QCoreApplication::setApplicationVersion(linssid_ng::appVersionString());
    QCoreApplication::setOrganizationName(QString::fromLatin1(linssid_ng::kOrganizationName));
}

QString formatSupportedBands(const linssid_ng::InterfaceInfo& info) {
    QStringList bands;
    if (info.supports24GHz) {
        bands.append(QStringLiteral("2.4"));
    }
    if (info.supports5GHz) {
        bands.append(QStringLiteral("5"));
    }
    if (info.supports6GHz) {
        bands.append(QStringLiteral("6"));
    }
    return bands.isEmpty() ? QStringLiteral("unknown") : bands.join(u'/') + QStringLiteral(" GHz");
}

int runListInterfaces() {
    QTextStream out(stdout);
    QTextStream err(stderr);

    linssid_ng::Nl80211Reader reader;
    QString initError;
    if (!reader.initialize(&initError)) {
        err << "Error: " << initError << '\n';
        return 1;
    }

    QString listError;
    const auto interfaces = reader.listInterfaces(&listError);
    if (!listError.isEmpty()) {
        err << "Error: " << listError << '\n';
        return 1;
    }

    if (interfaces.empty()) {
        out << "No wireless interfaces found.\n";
        return 0;
    }

    for (const auto& info : interfaces) {
        out << info.name
            << "  mac=" << (info.macAddress.isEmpty() ? QStringLiteral("-") : info.macAddress)
            << "  driver=" << (info.driver.isEmpty() ? QStringLiteral("-") : info.driver)
            << "  bands=" << formatSupportedBands(info) << '\n';
    }
    return 0;
}

int runScanOnce(const QString& requestedInterface) {
    QTextStream out(stdout);
    QTextStream err(stderr);

    linssid_ng::Nl80211Reader reader(&linssid_ng::OuiDatabase::instance());
    QString initError;
    if (!reader.initialize(&initError)) {
        err << "Error: " << initError << '\n';
        return 1;
    }

    QString listError;
    const auto interfaces = reader.listInterfaces(&listError);
    if (!listError.isEmpty()) {
        err << "Error: " << listError << '\n';
        return 1;
    }
    if (interfaces.empty()) {
        err << "No wireless interfaces found.\n";
        return 1;
    }

    const linssid_ng::InterfaceInfo* selected = &interfaces.front();
    if (!requestedInterface.isEmpty()) {
        selected = nullptr;
        for (const auto& info : interfaces) {
            if (info.name == requestedInterface) {
                selected = &info;
                break;
            }
        }
        if (selected == nullptr) {
            err << "Wireless interface '" << requestedInterface << "' not found.\n";
            return 1;
        }
    }

    QString scanError;
    const auto snapshot = reader.readScanCache(selected->ifIndex, selected->name,
                                               QStringLiteral("nl80211"), &scanError);
    if (!snapshot.has_value()) {
        err << "Scan cache read failed: " << scanError << '\n';
        return 1;
    }

    out << "Interface: " << selected->name << " (" << snapshot->accessPoints.size() << " APs)\n";
    for (const auto& ap : snapshot->accessPoints) {
        out << ap.bssid << "  " << QString::number(ap.signalDbm, 'f', 1) << " dBm  "
            << linssid_ng::bandToString(ap.band) << "  ch " << ap.formattedChannel() << "  "
            << linssid_ng::wifiStandardToString(ap.standard) << "  " << ap.security.summary()
            << "  " << ap.displaySsid();
        if (!ap.routerModel.isEmpty()) {
            out << "  [" << ap.routerModel << ']';
        }
        out << '\n';
    }
    return 0;
}

int runHeadlessCli(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    configureMetadata();

    bool listInterfaces = false;
    bool scanOnce = false;
    QString scanInterface;
    QStringList filteredArgs;
    filteredArgs.reserve(argc);
    filteredArgs.append(QString::fromLocal8Bit(argv[0]));

    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QLatin1String("--list-interfaces")) {
            listInterfaces = true;
        } else if (arg == QLatin1String("--scan-once")) {
            scanOnce = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                scanInterface = QString::fromLocal8Bit(argv[i + 1]);
                ++i;
            }
        } else if (arg.startsWith(QLatin1String("--scan-once="))) {
            scanOnce = true;
            scanInterface = arg.mid(12);
        } else {
            filteredArgs.append(arg);
        }
    }

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QCoreApplication::translate("main", "Modern Qt6 Wi-Fi spectrum and channel analyzer"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption(QCommandLineOption(
        QStringLiteral("list-interfaces"),
        QCoreApplication::translate("main", "List detected wireless interfaces and exit.")));
    parser.addOption(QCommandLineOption(
        QStringLiteral("scan-once"),
        QCoreApplication::translate("main", "Dump cached nl80211 scan results and exit.")));
    parser.addOption(QCommandLineOption(
        QStringLiteral("replay"),
        QCoreApplication::translate("main", "Open the GUI preloaded with a replay session JSON."),
        QStringLiteral("file")));

    if (!listInterfaces && !scanOnce) {
        parser.process(filteredArgs);
        return 0;
    }

    if (listInterfaces) {
        return runListInterfaces();
    }
    return runScanOnce(scanInterface);
}

QString extractReplayArg(int argc, char* argv[]) {
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QLatin1String("--replay") && i + 1 < argc) {
            return QString::fromLocal8Bit(argv[i + 1]);
        }
        if (arg.startsWith(QLatin1String("--replay="))) {
            return arg.mid(9);
        }
    }
    return {};
}

} // namespace

int main(int argc, char* argv[]) {
    if (isHeadlessCliInvocation(argc, argv)) {
        return runHeadlessCli(argc, argv);
    }

    QApplication app(argc, argv);
    configureMetadata();
    QGuiApplication::setApplicationDisplayName(linssid_ng::appDisplayTitle());
    QGuiApplication::setDesktopFileName(QString::fromLatin1(linssid_ng::kAppId));
    QGuiApplication::setWindowIcon(linssid_ng::makeAppIcon());

    linssid_ng::MainWindow window;
    const QString replayPath = extractReplayArg(argc, argv);
    if (!replayPath.isEmpty()) {
        QString error;
        if (!window.loadReplayFile(replayPath, &error)) {
            QMessageBox::warning(&window, linssid_ng::appDisplayTitle(), error);
        }
    }
    window.show();

    return app.exec();
}
