// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "app/log_redirection.h"
#include "app/version_info.h"

#include <QDateTime>
#include <QFile>
#include <cerrno>
#include <cstring>

#include <wsutil/file_util.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <io.h>
#include <process.h>
#include <windows.h>
#endif

namespace
{

int wsDup2(int oldFd, int newFd)
{
#ifdef _WIN32
    return _dup2(oldFd, newFd);
#else
    int res = 0;
    do {
        res = ::dup2(oldFd, newFd);
    } while (res < 0 && errno == EINTR);
    return res;
#endif
}

int openLogFileNoFollow(const QString &logPath)
{
#ifdef _WIN32
    const std::wstring widePath = logPath.toStdWString();
    const DWORD attrs = GetFileAttributesW(widePath.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        return -1;
    }
    HANDLE handle = CreateFileW(widePath.c_str(), FILE_APPEND_DATA | FILE_READ_ATTRIBUTES | SYNCHRONIZE,
                                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return -1;
    }
    BY_HANDLE_FILE_INFORMATION info = {};
    if (!GetFileInformationByHandle(handle, &info) || (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        CloseHandle(handle);
        return -1;
    }
    const int fd = _open_osfhandle(reinterpret_cast<intptr_t>(handle), _O_WRONLY | _O_APPEND);
    if (fd < 0) {
        CloseHandle(handle);
    }
    return fd;
#else
    const QByteArray encodedPath = QFile::encodeName(logPath);
    return ws_open(encodedPath.constData(), O_WRONLY | O_CREAT | O_APPEND | O_NOFOLLOW, 0600);
#endif
}

} // namespace

LogRedirection::~LogRedirection()
{
    routing_.reset();
    std::fflush(stderr);
    if (savedStderrFd_ >= 0 && stderrFd_ >= 0) {
        wsDup2(savedStderrFd_, stderrFd_);
        ws_close(savedStderrFd_);
        savedStderrFd_ = -1;
    }
    if (logFp_) {
        std::fclose(logFp_);
        logFp_ = nullptr;
    }
}

bool LogRedirection::setup(const QString &requestedLogPath, Mode mode, QString &resolvedLogPathOut, QString &errorOut)
{
    const bool isInteractive = (mode == Mode::Interactive);
    const bool isInspect = (mode == Mode::Inspect);
    QString logPath = requestedLogPath;
    const bool disableLogRedirection =
        (logPath == QLatin1String("-") || logPath.compare(QLatin1String("stderr"), Qt::CaseInsensitive) == 0);
    if (disableLogRedirection) {
        logPath.clear();
    }
    resolvedLogPathOut = logPath;

    const bool explicitLogRequested = !disableLogRedirection && !logPath.isEmpty();
    stderrFd_ = ws_fileno(stderr);
    const bool redirectStderr = (stderrFd_ >= 0) && !disableLogRedirection && (explicitLogRequested || isInteractive);

    if (explicitLogRequested && stderrFd_ < 0) {
        errorOut = QStringLiteral("Cannot redirect diagnostics to log file '%1': stderr unavailable").arg(logPath);
        return false;
    }

    if (redirectStderr) {
        int logFd = -1;
        if (explicitLogRequested) {
            logFd = openLogFileNoFollow(logPath);
            if (logFd < 0) {
                errorOut = QStringLiteral("Cannot open log file '%1' (symlinks are not permitted): %2")
                               .arg(logPath, QString::fromLocal8Bit(std::strerror(errno)));
                return false;
            }
        } else {
#ifdef _WIN32
            logFd = ws_open("NUL", O_WRONLY, 0);
#else
            logFd = ws_open("/dev/null", O_WRONLY, 0);
#endif
        }
        if (logFd >= 0) {
            savedStderrFd_ = ws_dup(stderrFd_);
            if (savedStderrFd_ < 0) {
                ws_close(logFd);
                if (explicitLogRequested) {
                    errorOut = QStringLiteral("Failed to duplicate stderr for log file '%1'").arg(logPath);
                    return false;
                }
            } else {
                logFp_ = ws_fdopen(logFd, "a");
                if (!logFp_) {
                    ws_close(logFd);
                    ws_close(savedStderrFd_);
                    savedStderrFd_ = -1;
                    if (explicitLogRequested) {
                        errorOut = QStringLiteral("Failed to attach stream for log file '%1'").arg(logPath);
                        return false;
                    }
                } else if (wsDup2(ws_fileno(logFp_), stderrFd_) < 0) {
                    std::fclose(logFp_);
                    logFp_ = nullptr;
                    ws_close(savedStderrFd_);
                    savedStderrFd_ = -1;
                    if (explicitLogRequested) {
                        errorOut = QStringLiteral("Failed to redirect stderr to log file '%1'").arg(logPath);
                        return false;
                    }
                } else {
                    std::setvbuf(stderr, nullptr, _IONBF, 0);
                    if (explicitLogRequested) {
                        const QString timeStr = QDateTime::currentDateTimeUtc().toString("yyyy-MM-dd hh:mm:ss.zzz");
                        std::fprintf(stderr, "\n=== ptyshark session started at %s (%s, PID %d) ===\n",
                                     qPrintable(timeStr), qPrintable(PtysharkApp::versionShortSummary()),
                                     static_cast<int>(ws_getpid()));
                        std::fflush(stderr);
                    }
                }
            }
        }
    }

    routing_ = qmltui::QtMessageRouting::install(
        [isInspect](const qmltui::QtMessage &msg) {
            if (isInspect) {
                std::fprintf(stderr, "%s\n", qPrintable(msg.message));
                std::fflush(stderr);
                return;
            }
            const char *levelStr = "INFO";
            switch (msg.type) {
            case QtDebugMsg:
                levelStr = "DEBUG";
                break;
            case QtInfoMsg:
                levelStr = "INFO";
                break;
            case QtWarningMsg:
                levelStr = "WARN";
                break;
            case QtCriticalMsg:
                levelStr = "CRITICAL";
                break;
            case QtFatalMsg:
                levelStr = "FATAL";
                break;
            }
            const QString timeStr = msg.timestampUtc.toString("yyyy-MM-dd hh:mm:ss.zzz");
            std::fprintf(stderr, "%s [Qt %s] %s\n", qPrintable(timeStr), levelStr, qPrintable(msg.message));
            std::fflush(stderr);
        },
        [this](const qmltui::QtMessage &msg) {
            if (savedStderrFd_ >= 0) {
                const QByteArray bytes = msg.formattedMessage().toLocal8Bit() + "\n";
                const auto written =
                    ws_write(savedStderrFd_, bytes.constData(), static_cast<ws_file_size_t>(bytes.size()));
                Q_UNUSED(written);
            } else {
                std::fprintf(stderr, "%s\n", qPrintable(msg.formattedMessage()));
                std::fflush(stderr);
            }
        });
    return true;
}

int LogRedirection::reportStartupError(int exitCode, const QString &message) const
{
    if (!message.isEmpty()) {
        std::fprintf(stderr, "%s\n", qPrintable(message));
        if (savedStderrFd_ >= 0) {
            const QByteArray bytes = message.toLocal8Bit() + "\n";
            const auto written = ws_write(savedStderrFd_, bytes.constData(), static_cast<ws_file_size_t>(bytes.size()));
            Q_UNUSED(written);
        }
    }
    return exitCode;
}
