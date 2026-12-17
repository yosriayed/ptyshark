// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "app/app_bootstrap.h"
#include "app/app_context.h"
#include "app/log_redirection.h"

#include <QDir>
#include <QFileInfo>
#include <QQmlApplicationEngine>
#include <QtQml/QQmlExtensionPlugin>
#include <QStringList>
#include <clocale>
#include <cstdio>

Q_IMPORT_QML_PLUGIN(PtysharkPlugin)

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

void initVersionInfo()
{
    ws_init_version_info("ptyshark", application_flavor_name_proper(), application_get_vcs_version_info,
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

} // namespace PtysharkApp
