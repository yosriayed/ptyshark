// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QString>

class CaptureController;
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

bool validateAndApplyColorMode(const QCommandLineParser &parser, CaptureController &controller, QString &errorOut);
int printInterfaceList(CaptureController &controller, const LogRedirection &log);
int runInteractiveUi(QCoreApplication &app, CaptureController &controller, const QString &appDir,
                     const LogRedirection &log);

} // namespace PtysharkApp
