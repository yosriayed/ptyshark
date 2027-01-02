// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "app/app_bootstrap.h"
#include "app/app_context.h"
#include "app/follow_worker.h"
#include "app/log_redirection.h"
#include "app/version_info.h"
#include "core/capture_session.h"

#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QScopeGuard>
#include <QStringList>
#include <QtQml/QQmlExtensionPlugin>
#include <clocale>
#include <cstdio>

Q_IMPORT_QML_PLUGIN(PtysharkPlugin)

#include <glib.h>
#include <ui/qt/glib_mainloop_on_qeventloop.h>
#include <wsutil/file_util.h>
#include <wsutil/socket.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifdef HAVE_LIBPCAP
#include <capture/capture-wpcap.h>
#endif
#endif

namespace PtysharkApp
{

PlatformGuard::PlatformGuard()
{
#ifdef _WIN32
    std::setlocale(LC_ALL, ".UTF-8");
    create_app_running_mutex();
    ws_init_dll_search_path();
#ifdef HAVE_LIBPCAP
    load_wpcap();
#endif
#else
    std::setlocale(LC_ALL, "");
#endif
}

PlatformGuard::~PlatformGuard()
{
#ifdef _WIN32
    close_app_running_mutex();
#endif
}

AppPaths resolveAppPaths(const char *argv0)
{
    AppPaths paths;
    paths.canonicalExePath = QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath();
    paths.appDir = paths.canonicalExePath.isEmpty() ? QCoreApplication::applicationDirPath()
                                                    : QFileInfo(paths.canonicalExePath).absolutePath();
    paths.executableUtf8 =
        (paths.canonicalExePath.isEmpty() ? QCoreApplication::applicationFilePath() : paths.canonicalExePath).toUtf8();
    if (paths.executableUtf8.isEmpty() && argv0) {
        paths.executableUtf8 = QByteArray(argv0);
    }
    return paths;
}

void configureBundledDataDir(const QString &appDir)
{
    if (!qEnvironmentVariableIsEmpty("WIRESHARK_DATA_DIR")) {
        return;
    }
    const QStringList candidates = {
        QDir::cleanPath(QDir(appDir).filePath(QStringLiteral("../share/wireshark"))),
        QDir::cleanPath(QDir(appDir).filePath(QStringLiteral("share/wireshark"))),
    };
    for (const QString &candidate : candidates) {
        const QDir dir(candidate);
        if (QFileInfo::exists(dir.filePath(QStringLiteral("wka"))) ||
            QFileInfo::exists(dir.filePath(QStringLiteral("coloring_rules.jsonc"))) ||
            QFileInfo::exists(dir.filePath(QStringLiteral("colorfilters")))) {
            qputenv("WIRESHARK_DATA_DIR", candidate.toUtf8());
            break;
        }
    }
}

bool validateAndApplyColorMode(const QCommandLineParser &parser, AppContext &appContext, QString &errorOut)
{
    if (!parser.isSet(QStringLiteral("color-mode"))) {
        return true;
    }
    const QString value = parser.value(QStringLiteral("color-mode"));
    const auto parsedMode = Ptyshark::colorModeFromKey(value);
    if (!parsedMode.has_value()) {
        errorOut = QStringLiteral("Invalid --color-mode '%1' (expected one of: %2)")
                       .arg(value, Ptyshark::colorModeKeys().join(QStringLiteral(", ")));
        return false;
    }
    appContext.settings()->applyCliColorMode(*parsedMode);
    return true;
}

int printInterfaceList(AppContext &appContext, const LogRedirection &log)
{
    auto *ifaces = appContext.interfaces();
    ifaces->refresh();
    if (!ifaces->lastError().isEmpty()) {
        return log.reportStartupError(2, ifaces->lastError());
    }
    const auto &entries = ifaces->entries();
    for (qsizetype i = 0; i < entries.size(); ++i) {
        const auto &entry = entries.at(i);
        if (!entry.description.isEmpty() && entry.description != entry.name) {
            std::printf("%d. %s (%s)\n", static_cast<int>(i + 1), qPrintable(entry.name),
                        qPrintable(entry.description));
        } else {
            std::printf("%d. %s\n", static_cast<int>(i + 1), qPrintable(entry.name));
        }
    }
    return 0;
}

int runInteractiveUi(QCoreApplication &app, AppContext &appContext, const QString &appDir, const LogRedirection &log)
{
    int ret = 0;
    {
        QObject glibMainloopParent;
        GLibMainloopOnQEventLoop::setup(&glibMainloopParent);
        QQmlApplicationEngine engine;
        QStringList addedQmlDirs;
        bool hasQmlTuiPath = false;
        bool hasDockPath = false;
        bool hasPtyViewPath = false;
        const auto considerQmlRoot = [&](const QString &candidateDir) {
            const QString cleaned = QDir::cleanPath(candidateDir);
            const QDir dir(cleaned);
            if (!dir.exists()) {
                return;
            }
            const bool providesQmlTui = !hasQmlTuiPath && dir.exists(QStringLiteral("QmlTui/qmldir"));
            const bool providesDock = !hasDockPath && dir.exists(QStringLiteral("QmlTui/Dock/qmldir"));
            const bool providesPtyView = !hasPtyViewPath && dir.exists(QStringLiteral("QmlTui/PtyView/qmldir"));
            if (!providesQmlTui && !providesDock && !providesPtyView) {
                return;
            }
            if (!addedQmlDirs.contains(cleaned)) {
                engine.addImportPath(cleaned);
                addedQmlDirs.append(cleaned);
            }
            if (providesQmlTui) {
                hasQmlTuiPath = true;
            }
            if (providesDock) {
                hasDockPath = true;
            }
            if (providesPtyView) {
                hasPtyViewPath = true;
            }
        };

        considerQmlRoot(QDir(appDir).filePath(QStringLiteral("../qml")));
#ifdef PTYSHARK_INSTALLED_QML_REL_PATH
        considerQmlRoot(QDir(appDir).filePath(QStringLiteral(PTYSHARK_INSTALLED_QML_REL_PATH)));
#endif
#ifdef PTYSHARK_QML_IMPORT_PATH
        considerQmlRoot(QStringLiteral(PTYSHARK_QML_IMPORT_PATH));
#endif
#ifdef PTYSHARK_DOCK_QML_IMPORT_PATH
        considerQmlRoot(QStringLiteral(PTYSHARK_DOCK_QML_IMPORT_PATH));
#endif
#ifdef PTYSHARK_PTYVIEW_QML_IMPORT_PATH
        considerQmlRoot(QStringLiteral(PTYSHARK_PTYVIEW_QML_IMPORT_PATH));
#endif
        engine.setInitialProperties({{QStringLiteral("app"), QVariant::fromValue(&appContext)}});
        engine.loadFromModule(QStringLiteral("Ptyshark"), QStringLiteral("Main"));
        if (engine.rootObjects().isEmpty()) {
            return log.reportStartupError(1, QStringLiteral("Failed to load QML root object"));
        }
        ret = app.exec();
    }
    return ret;
}

int runApplication(int argc, char **argv, const AppRunHooks &hooks)
{
    PlatformGuard platformGuard;

    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(hooks.applicationName.isEmpty() ? QStringLiteral("ptyshark")
                                                                         : hooks.applicationName);
    QCoreApplication::setApplicationVersion(appDisplayVersion());

    const AppPaths paths = resolveAppPaths(argv[0]);
    configureBundledDataDir(paths.appDir);

    QCommandLineParser parser;
    addCommonCliOptions(parser);
    QCommandLineOption followWorkerOption(QStringLiteral("follow-worker"), QStringLiteral("Internal stream loader"));
    followWorkerOption.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(followWorkerOption);
    if (hooks.addExtraOptions) {
        hooks.addExtraOptions(parser);
    }
    const SplitCliArgs splitArgs = splitCliArguments(QCoreApplication::arguments());
    parser.process(splitArgs.ptysharkArgs);

    initVersionInfo();
    if (parser.isSet(QStringLiteral("version"))) {
        printVersion();
        return 0;
    }

    const bool isListInterfaces = parser.isSet(QStringLiteral("list-interfaces"));
    const bool isFollowWorker = parser.isSet(followWorkerOption);

    LogRedirection::Mode logMode = (!isListInterfaces && !isFollowWorker) ? LogRedirection::Mode::Interactive
                                                                          : LogRedirection::Mode::NonInteractive;
    if (hooks.logModeOverride) {
        if (const auto overridden = hooks.logModeOverride(parser)) {
            logMode = *overridden;
        }
    }

    LogRedirection log;
    QString resolvedLogPath;
    QString logError;
    if (!log.setup(requestedLogPath(parser), logMode, resolvedLogPath, logError)) {
        std::fprintf(stderr, "%s\n", qPrintable(logError));
        return 2;
    }

    if (char *sockErr = ws_init_sockets()) {
        const QString errMsg = QString::fromUtf8(sockErr);
        g_free(sockErr);
        return log.reportStartupError(1, errMsg);
    }
    const auto socketCleanup = qScopeGuard([] { ws_cleanup_sockets(); });

#ifdef PTYSHARK_HAS_PTYVIEW
    constexpr bool kPtyViewAvailable = true;
#else
    constexpr bool kPtyViewAvailable = false;
#endif
    const bool skipRunCapture = hooks.skipRunLiveCapture ? hooks.skipRunLiveCapture(parser) : false;

    RunSessionConfig runConfig;
    QString inputFile;
    QString cliErr;
    if (!validateAndBuildRunConfig(parser, splitArgs, kPtyViewAvailable, skipRunCapture, runConfig, inputFile,
                                   cliErr)) {
        return log.reportStartupError(2, cliErr);
    }

    if (hooks.validateEarly) {
        QString earlyErr;
        if (!hooks.validateEarly(parser, inputFile, earlyErr)) {
            return log.reportStartupError(2, earlyErr);
        }
    }

    if (isFollowWorker) {
        return runFollowWorker(paths.executableUtf8.constData());
    }

    QElapsedTimer startup;
    startup.start();
    AppContext appContext;
    appContext.setLogPath(resolvedLogPath);
    const auto colorFilters = isListInterfaces ? Ptyshark::ColorFilters::Disabled : Ptyshark::ColorFilters::Enabled;
    // Defer interface discovery until -D, the interface picker, or a live
    // capture without an explicit interface actually needs the list.
    if (!appContext.initialize(paths.executableUtf8.constData(), Ptyshark::InterfaceDiscovery::Disabled,
                               colorFilters)) {
        return log.reportStartupError(1, appContext.lastError());
    }
    const qint64 initMs = startup.elapsed();

    QString colorError;
    if (!validateAndApplyColorMode(parser, appContext, colorError)) {
        return log.reportStartupError(2, colorError);
    }

    if (isListInterfaces) {
        return printInterfaceList(appContext, log);
    }

    CaptureSession session(&appContext);
    appContext.setActiveSession(&session);

    int captureCount = 0;
    if (parser.isSet(QStringLiteral("count"))) {
        captureCount = parser.value(QStringLiteral("count")).toInt();
    }

    if (parser.isSet(QStringLiteral("no-mouse"))) {
        appContext.setNoMouse(true);
    }

    const bool isRunSession = (runConfig.mode != Ptyshark::RunMode::None);
    const bool deferFilter = hooks.deferInitialFilter ? hooks.deferInitialFilter(parser) : false;
    if (!isRunSession && parser.isSet(QStringLiteral("filter")) && !deferFilter &&
        !session.applyFilter(parser.value(QStringLiteral("filter")))) {
        return log.reportStartupError(2, session.status());
    }

    if (isRunSession) {
        session.runSession()->configure(runConfig);
        if (runConfig.mode == Ptyshark::RunMode::CommandWait) {
            QObject glibParent;
            GLibMainloopOnQEventLoop::setup(&glibParent);

            QEventLoop waitLoop;
            QProcess child;
            child.setProcessChannelMode(QProcess::ForwardedChannels);
            child.setInputChannelMode(QProcess::ForwardedInputChannel);
            child.setWorkingDirectory(runConfig.workingDirectory);

            RunSessionController *rs = session.runSession();
            QObject::connect(rs, &RunSessionController::launchChildRequested, &waitLoop, [&]() {
                child.setProcessEnvironment(rs->buildChildProcessEnvironment());
                // Temporarily restore real stderr only across child spawn so the
                // child inherits the user's terminal while Wireshark's own capture
                // diagnostics stay redirected.
                log.suspendForForegroundChild();
                const auto resumeLog = qScopeGuard([&] { log.resumeAfterForegroundChild(); });
                child.start(rs->program(), rs->arguments());
            });
            QObject::connect(&child, &QProcess::started, &waitLoop,
                             [&]() { rs->notifyChildStarted(child.processId()); });
            QObject::connect(&child, &QProcess::finished, &waitLoop,
                             [&](int code, QProcess::ExitStatus) { rs->notifyChildFinished(code); });
            QObject::connect(&child, &QProcess::errorOccurred, &waitLoop, [&](QProcess::ProcessError err) {
                if (err == QProcess::FailedToStart) {
                    rs->notifyChildError(
                        QStringLiteral("Failed to execute '%1': %2").arg(rs->program(), child.errorString()));
                }
            });
            QObject::connect(rs, &RunSessionController::childExited, &waitLoop, [&](int) { waitLoop.quit(); });
            QObject::connect(rs, &RunSessionController::stateChanged, &waitLoop, [&]() {
                if (rs->state() == Ptyshark::RunState::Failed) {
                    waitLoop.quit();
                }
            });

            if (!rs->beginRun()) {
                return log.reportStartupError(2, rs->errorMessage().isEmpty() ? session.status() : rs->errorMessage());
            }
            if (rs->state() != Ptyshark::RunState::Exited && rs->state() != Ptyshark::RunState::Failed) {
                waitLoop.exec();
            }
            if (child.state() != QProcess::NotRunning) {
                child.terminate();
                if (!child.waitForFinished(1000)) {
                    child.kill();
                    child.waitForFinished(500);
                }
            }
            if (rs->state() == Ptyshark::RunState::Failed) {
                return log.reportStartupError(2, rs->errorMessage().isEmpty() ? session.status() : rs->errorMessage());
            }
        }
    } else if (!inputFile.isEmpty()) {
        if (runConfig.embedSecretsDefault) {
            session.runSession()->configure(runConfig);
        }
        if (!session.open(inputFile)) {
            return log.reportStartupError(2, session.status());
        }
    } else if (parser.isSet(QStringLiteral("interface"))) {
        if (runConfig.embedSecretsDefault) {
            session.runSession()->configure(runConfig);
        }
        const QStringList ifaces = parser.values(QStringLiteral("interface"));
        LiveCaptureStartOptions opts;
        opts.interfaces = ifaces;
        opts.captureFilter = parser.value(QStringLiteral("capture-filter"));
        opts.maxPackets = captureCount;
        opts.writeFile = parser.value(QStringLiteral("write"));
        if (!session.liveCapture()->startCaptureWithOptions(opts)) {
            return log.reportStartupError(2, session.status());
        }
    } else {
        appContext.setOpenPickerOnStartup(true);
    }
    const qint64 loadMs = startup.elapsed() - initMs;

    if (hooks.afterSessionOpened) {
        if (const auto exitCode =
                hooks.afterSessionOpened(parser, appContext, session, inputFile, initMs, loadMs, log)) {
            return *exitCode;
        }
    } else if (session.packets()->rowCount() > 0) {
        session.selectRow(0);
    }

    return runInteractiveUi(app, appContext, paths.appDir, log);
}

} // namespace PtysharkApp
