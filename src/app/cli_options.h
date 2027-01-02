// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QCommandLineParser>
#include <QString>
#include <QStringList>

#include "services/run_session_controller.h"

namespace PtysharkApp
{

struct SplitCliArgs {
    QStringList ptysharkArgs;
    QStringList commandArgs;
    bool hasDoubleDash = false;
};

SplitCliArgs splitCliArguments(const QStringList &rawArgs);
QString resolveDefaultUserShell();
void addCommonCliOptions(QCommandLineParser &parser);
bool validateAndBuildRunConfig(const QCommandLineParser &parser, const SplitCliArgs &split, bool ptyViewAvailable,
                               bool skipLiveCapture, RunSessionConfig &outConfig, QString &outInputFile,
                               QString &errorOut);
QString requestedLogPath(const QCommandLineParser &parser);

} // namespace PtysharkApp
