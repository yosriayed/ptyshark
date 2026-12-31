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
#include <QFileInfo>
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

void addCommonCliOptions(QCommandLineParser &parser)
{
    parser.setApplicationDescription(QStringLiteral("Interactively capture and analyze network traffic in a terminal"));
    parser.addHelpOption();
    parser.addOption(
        {{QStringLiteral("v"), QStringLiteral("version")}, QStringLiteral("Display version information and exit")});
    parser.addOption({{QStringLiteral("r"), QStringLiteral("read")},
                      QStringLiteral("Capture file to read"),
                      QStringLiteral("file")});
    parser.addOption({{QStringLiteral("i"), QStringLiteral("interface")},
                      QStringLiteral("Name or index of interface to capture from"),
                      QStringLiteral("interface")});
    parser.addOption({{QStringLiteral("f"), QStringLiteral("capture-filter")},
                      QStringLiteral("Packet capture filter (BPF syntax)"),
                      QStringLiteral("expression")});
    parser.addOption({{QStringLiteral("c"), QStringLiteral("count")},
                      QStringLiteral("Stop after capturing <count> packets"),
                      QStringLiteral("count")});
    parser.addOption({{QStringLiteral("w"), QStringLiteral("write")},
                      QStringLiteral("Write live capture packets to <file>"),
                      QStringLiteral("file")});
    parser.addOption({{QStringLiteral("D"), QStringLiteral("list-interfaces")},
                      QStringLiteral("Print a list of available network interfaces and exit")});
    parser.addOption({{QStringLiteral("Y"), QStringLiteral("filter")},
                      QStringLiteral("Initial display filter"),
                      QStringLiteral("expression")});
    const QString defaultColorKey = Ptyshark::colorModeKey(Ptyshark::kDefaultColorMode);
    QStringList colorModeChoices = Ptyshark::colorModeKeys();
    for (QString &choice : colorModeChoices) {
        if (choice == defaultColorKey) {
            choice += QStringLiteral(" (default)");
        }
    }
    parser.addOption({QStringLiteral("color-mode"),
                      QStringLiteral("Packet coloring mode: %1").arg(colorModeChoices.join(QStringLiteral(", "))),
                      QStringLiteral("mode"), defaultColorKey});
    parser.addOption({QStringLiteral("no-mouse"),
                      QStringLiteral("Disable mouse tracking to enable native terminal mouse text selection")});
    parser.addOption(
        {{QStringLiteral("l"), QStringLiteral("log-file")},
         QStringLiteral("Write diagnostic and stderr output to <file> (use '-' or 'stderr' to disable redirection)"),
         QStringLiteral("file")});
    parser.addPositionalArgument(QStringLiteral("infile"), QStringLiteral("Capture file to read"),
                                 QStringLiteral("[infile]"));
}

QString requestedLogPath(const QCommandLineParser &parser)
{
    if (parser.isSet(QStringLiteral("log-file"))) {
        return parser.value(QStringLiteral("log-file"));
    }
    if (qEnvironmentVariableIsSet("PTYSHARK_LOG")) {
        return qEnvironmentVariable("PTYSHARK_LOG");
    }
    return QString();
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
        const auto considerQmlRoot = [&](const QString &candidateDir) {
            const QString cleaned = QDir::cleanPath(candidateDir);
            const QDir dir(cleaned);
            if (!dir.exists()) {
                return;
            }
            const bool providesQmlTui = !hasQmlTuiPath && dir.exists(QStringLiteral("QmlTui/qmldir"));
            const bool providesDock = !hasDockPath && dir.exists(QStringLiteral("QmlTui/Dock/qmldir"));
            if (!providesQmlTui && !providesDock) {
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
    parser.process(app);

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

    const bool deferFilter = hooks.deferInitialFilter ? hooks.deferInitialFilter(parser) : false;
    if (parser.isSet(QStringLiteral("filter")) && !deferFilter &&
        !session.applyFilter(parser.value(QStringLiteral("filter")))) {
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
