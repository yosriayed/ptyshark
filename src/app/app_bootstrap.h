// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QString>
#include <QStringList>
#include <functional>
#include <optional>

#include "app/cli_options.h"
#include "app/log_redirection.h"
#include "services/run_session_controller.h"

class AppContext;
class CaptureSession;

namespace PtysharkApp
{

class PlatformGuard
{
public:
    PlatformGuard();
    ~PlatformGuard();

    PlatformGuard(const PlatformGuard &) = delete;
    PlatformGuard &operator=(const PlatformGuard &) = delete;
    PlatformGuard(PlatformGuard &&) = delete;
    PlatformGuard &operator=(PlatformGuard &&) = delete;
};

struct AppPaths {
    QString canonicalExePath;
    QString appDir;
    QByteArray executableUtf8;
};

struct AppRunHooks {
    QString applicationName = QStringLiteral("ptyshark");
    std::function<void(QCommandLineParser &)> addExtraOptions;
    std::function<std::optional<LogRedirection::Mode>(const QCommandLineParser &)> logModeOverride;
    std::function<bool(const QCommandLineParser &, const QString &inputFile, QString &errorOut)> validateEarly;
    std::function<bool(const QCommandLineParser &)> deferInitialFilter;
    std::function<bool(const QCommandLineParser &)> skipRunLiveCapture;
    std::function<std::optional<int>(const QCommandLineParser &, AppContext &, CaptureSession &,
                                     const QString &inputFile, qint64 initMs, qint64 loadMs, const LogRedirection &)>
        afterSessionOpened;
};

AppPaths resolveAppPaths(const char *argv0);
void configureBundledDataDir(const QString &appDir);

bool validateAndApplyColorMode(const QCommandLineParser &parser, AppContext &appContext, QString &errorOut);
int printInterfaceList(AppContext &appContext, const LogRedirection &log);
int runInteractiveUi(QCoreApplication &app, AppContext &appContext, const QString &appDir, const LogRedirection &log);
int runApplication(int argc, char **argv, const AppRunHooks &hooks = {});

} // namespace PtysharkApp
