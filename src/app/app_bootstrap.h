// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QString>

class AppContext;
class LogRedirection;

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

AppPaths resolveAppPaths(const char *argv0);
void configureBundledDataDir(const QString &appDir);
void initVersionInfo();
void addCommonCliOptions(QCommandLineParser &parser);
QString requestedLogPath(const QCommandLineParser &parser);

bool validateAndApplyColorMode(const QCommandLineParser &parser, AppContext &appContext, QString &errorOut);
int printInterfaceList(AppContext &appContext, const LogRedirection &log);
int runInteractiveUi(QCoreApplication &app, AppContext &appContext, const QString &appDir, const LogRedirection &log);

} // namespace PtysharkApp
