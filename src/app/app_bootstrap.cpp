// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "app/app_bootstrap.h"
#include "app/log_redirection.h"
#include "core/capture_controller.h"

#include <QDir>
#include <QFileInfo>
#include <QQmlApplicationEngine>
#include <QtQml/QQmlExtensionPlugin>
#include <QStringList>
#include <clocale>
#include <cstdio>

Q_IMPORT_QML_PLUGIN(WiresharkTerminalPlugin)

#include <app/application_flavor.h>
#include <epan/epan.h>
#include <ui/qt/glib_mainloop_on_qeventloop.h>
#include <wsutil/feature_list.h>
#include <wsutil/file_util.h>
#include <wsutil/version_info.h>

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

namespace
{

void gatherTuiCompileInfo(feature_list l)
{
    epan_gather_compile_info(l);
    with_feature(l, "Qt %s", QT_VERSION_STR);
}

void gatherTuiRuntimeInfo(feature_list l)
{
    epan_gather_runtime_info(l);
    with_feature(l, "Qt %s", qVersion());
}

} // namespace

namespace WstuiApp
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

void initVersionInfo()
{
    ws_init_version_info("Wireshark TUI", application_flavor_name_proper(), application_get_vcs_version_info,
                         gatherTuiCompileInfo, gatherTuiRuntimeInfo);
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
    parser.addOption({QStringLiteral("color-mode"),
                      QStringLiteral("Packet coloring mode: auto (default), dark, text, classic, off"),
                      QStringLiteral("mode"), QStringLiteral("auto")});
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
    if (qEnvironmentVariableIsSet("WIRESHARK_TUI_LOG")) {
        return qEnvironmentVariable("WIRESHARK_TUI_LOG");
    }
    return QString();
}

bool validateAndApplyColorMode(const QCommandLineParser &parser, CaptureController &controller, QString &errorOut)
{
    if (!parser.isSet(QStringLiteral("color-mode"))) {
        return true;
    }
    const QString value = parser.value(QStringLiteral("color-mode"));
    const auto parsedMode = Wstui::colorModeFromKey(value);
    if (!parsedMode.has_value()) {
        errorOut = QStringLiteral("Invalid --color-mode '%1' (expected auto, dark, text, classic, or off)").arg(value);
        return false;
    }
    controller.settings()->applyCliColorMode(*parsedMode);
    return true;
}

int printInterfaceList(CaptureController &controller, const LogRedirection &log)
{
    auto *ifaces = controller.interfaces();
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

int runInteractiveUi(QCoreApplication &app, CaptureController &controller, const QString &appDir,
                     const LogRedirection &log)
{
    int ret = 0;
    {
        QObject glibMainloopParent;
        GLibMainloopOnQEventLoop::setup(&glibMainloopParent);
        QQmlApplicationEngine engine;
        bool addedLocalQmlPath = false;
        {
            const QString bundledQmlDir = QDir::cleanPath(QDir(appDir).filePath(QStringLiteral("../qml")));
            if (QDir(bundledQmlDir).exists(QStringLiteral("QmlTui/qmldir"))) {
                engine.addImportPath(bundledQmlDir);
                addedLocalQmlPath = true;
            }
        }
#ifdef WIRESHARK_TUI_INSTALLED_QML_REL_PATH
        if (!addedLocalQmlPath) {
            const QString installedQmlDir =
                QDir::cleanPath(QDir(appDir).filePath(QStringLiteral(WIRESHARK_TUI_INSTALLED_QML_REL_PATH)));
            if (QDir(installedQmlDir).exists()) {
                engine.addImportPath(installedQmlDir);
                addedLocalQmlPath = true;
            }
        }
#endif
#ifdef WIRESHARK_TUI_QML_IMPORT_PATH
        if (!addedLocalQmlPath && QDir(QStringLiteral(WIRESHARK_TUI_QML_IMPORT_PATH)).exists()) {
            engine.addImportPath(QStringLiteral(WIRESHARK_TUI_QML_IMPORT_PATH));
        }
#endif
#ifdef WIRESHARK_TUI_DOCK_QML_IMPORT_PATH
        if (!addedLocalQmlPath && QDir(QStringLiteral(WIRESHARK_TUI_DOCK_QML_IMPORT_PATH)).exists()) {
            engine.addImportPath(QStringLiteral(WIRESHARK_TUI_DOCK_QML_IMPORT_PATH));
        }
#endif
        engine.setInitialProperties({{QStringLiteral("controller"), QVariant::fromValue(&controller)}});
        engine.loadFromModule(QStringLiteral("WiresharkTerminal"), QStringLiteral("Main"));
        if (engine.rootObjects().isEmpty()) {
            return log.reportStartupError(1, QStringLiteral("Failed to load QML root object"));
        }
        qInfo("Wireshark Terminal UI started");
        ret = app.exec();
    }
    qInfo("Wireshark Terminal UI stopped");
    return ret;
}

} // namespace WstuiApp
