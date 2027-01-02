// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>
#include <QmlTui/Core/Engine/QtMessageRouting.h>
#include <cstdint>
#include <cstdio>
#include <memory>

class LogRedirection
{
public:
    enum class Mode : uint8_t {
        Interactive,
        NonInteractive,
        Inspect,
    };

    LogRedirection() = default;
    ~LogRedirection();

    LogRedirection(const LogRedirection &) = delete;
    LogRedirection &operator=(const LogRedirection &) = delete;
    LogRedirection(LogRedirection &&) = delete;
    LogRedirection &operator=(LogRedirection &&) = delete;

    bool setup(const QString &requestedLogPath, Mode mode, QString &resolvedLogPathOut, QString &errorOut);
    void suspendForForegroundChild();
    void resumeAfterForegroundChild();

    int reportStartupError(int exitCode, const QString &message) const;

private:
    int stderrFd_ = -1;
    int savedStderrFd_ = -1;
    FILE *logFp_ = nullptr;
    bool suspended_ = false;
    std::unique_ptr<qmltui::QtMessageRouting> routing_;
};
