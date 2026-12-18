// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QScopeGuard>
#include <QStringList>
#include <cstdio>

#include "app/app_bootstrap.h"
#include "app/app_context.h"
#include "app/follow_worker.h"
#include "app/log_redirection.h"
#include "app/version_info.h"
#include "core/capture_session.h"
#include "runtime/wireshark_runtime.h"

#include <wsutil/socket.h>

int main(int argc, char **argv)
{
    PtysharkApp::PlatformGuard platformGuard;

    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("ptyshark"));
    QCoreApplication::setApplicationVersion(PtysharkApp::appDisplayVersion());

    const PtysharkApp::AppPaths paths = PtysharkApp::resolveAppPaths(argv[0]);
    PtysharkApp::configureBundledDataDir(paths.appDir);

    QCommandLineParser parser;
    PtysharkApp::addCommonCliOptions(parser);
    QCommandLineOption followWorkerOption(QStringLiteral("follow-worker"), QStringLiteral("Internal stream loader"),
                                          QStringLiteral("source"));
    followWorkerOption.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(followWorkerOption);
    parser.process(app);

    PtysharkApp::initVersionInfo();
    if (parser.isSet(QStringLiteral("version"))) {
        PtysharkApp::printVersion();
        return 0;
    }

    const bool isListInterfaces = parser.isSet(QStringLiteral("list-interfaces"));
    const bool isFollowWorker = parser.isSet(followWorkerOption);
    const bool isInteractive = !isListInterfaces && !isFollowWorker;

    LogRedirection log;
    QString resolvedLogPath;
    QString logError;
    const auto logMode = isInteractive ? LogRedirection::Mode::Interactive : LogRedirection::Mode::NonInteractive;
    if (!log.setup(PtysharkApp::requestedLogPath(parser), logMode, resolvedLogPath, logError)) {
        std::fprintf(stderr, "%s\n", qPrintable(logError));
        return 2;
    }

    if (char *sockErr = ws_init_sockets()) {
        const QString errMsg = QString::fromUtf8(sockErr);
        g_free(sockErr);
        return log.reportStartupError(1, errMsg);
    }
    const auto socketCleanup = qScopeGuard([] { ws_cleanup_sockets(); });

    const QStringList positionalArgs = parser.positionalArguments();
    if (positionalArgs.size() > 1) {
        return log.reportStartupError(2, QStringLiteral("Only one capture file may be specified"));
    }
    if (parser.isSet(QStringLiteral("read")) && !positionalArgs.isEmpty()) {
        return log.reportStartupError(2, QStringLiteral("Cannot specify both -r and a positional capture file"));
    }
    const QString inputFile = parser.isSet(QStringLiteral("read"))
                                  ? parser.value(QStringLiteral("read"))
                                  : (!positionalArgs.isEmpty() ? positionalArgs.first() : QString());

    if (isFollowWorker) {
        const auto doc = QJsonDocument::fromJson(parser.value(followWorkerOption).toUtf8());
        if (!doc.isObject()) {
            return log.reportStartupError(2, QStringLiteral("Invalid follow-worker specification"));
        }
        WiresharkRuntime runtime;
        QString initError;
        if (!runtime.initialize(paths.executableUtf8.constData(), initError, {}, false)) {
            return log.reportStartupError(1, initError);
        }
        return PtysharkApp::runFollowWorker(doc.object());
    }

    AppContext appContext;
    appContext.setLogPath(resolvedLogPath);
    const auto colorFilters = isListInterfaces ? Ptyshark::ColorFilters::Disabled : Ptyshark::ColorFilters::Enabled;
    // Defer interface discovery until -D, the interface picker, or a live
    // capture without an explicit interface actually needs the list.
    if (!appContext.initialize(paths.executableUtf8.constData(), Ptyshark::InterfaceDiscovery::Disabled,
                               colorFilters)) {
        return log.reportStartupError(1, appContext.lastError());
    }

    QString colorError;
    if (!PtysharkApp::validateAndApplyColorMode(parser, appContext, colorError)) {
        return log.reportStartupError(2, colorError);
    }

    if (isListInterfaces) {
        return PtysharkApp::printInterfaceList(appContext, log);
    }

    CaptureSession session(&appContext);
    appContext.setActiveSession(&session);

    if ((parser.isSet(QStringLiteral("count")) || parser.isSet(QStringLiteral("capture-filter")) ||
         parser.isSet(QStringLiteral("write"))) &&
        !parser.isSet(QStringLiteral("interface"))) {
        return log.reportStartupError(
            2, QStringLiteral("-c/--count, -f/--capture-filter, and -w/--write require -i/--interface"));
    }

    int captureCount = 0;
    if (parser.isSet(QStringLiteral("count"))) {
        bool validCount = false;
        captureCount = parser.value(QStringLiteral("count")).toInt(&validCount);
        if (!validCount || captureCount <= 0) {
            return log.reportStartupError(2, QStringLiteral("Invalid --count '%1' (must be a positive integer)")
                                                 .arg(parser.value(QStringLiteral("count"))));
        }
    }

    if (parser.isSet(QStringLiteral("no-mouse"))) {
        appContext.setNoMouse(true);
    }

    if (parser.isSet(QStringLiteral("filter")) && !session.applyFilter(parser.value(QStringLiteral("filter")))) {
        return log.reportStartupError(2, session.status());
    }

    if (!inputFile.isEmpty()) {
        if (!session.open(inputFile)) {
            return log.reportStartupError(2, session.status());
        }
    } else if (parser.isSet(QStringLiteral("interface"))) {
        const QString iface = parser.value(QStringLiteral("interface"));
        const QString cfilter = parser.value(QStringLiteral("capture-filter"));
        const QString writeFile = parser.value(QStringLiteral("write"));
        if (!session.liveCapture()->startCapture(iface, cfilter, captureCount, writeFile)) {
            return log.reportStartupError(2, session.status());
        }
    } else {
        appContext.interfaces()->setPickerOpen(true);
    }

    if (session.packets()->rowCount() > 0) {
        session.selectRow(0);
    }

    return PtysharkApp::runInteractiveUi(app, appContext, paths.appDir, log);
}
