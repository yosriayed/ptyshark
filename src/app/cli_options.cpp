// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/cli_options.h"

#include "core/ptyshark_types.h"

#include <QDir>

#ifndef _WIN32
#include <pwd.h>
#include <unistd.h>
#endif

namespace PtysharkApp
{

SplitCliArgs splitCliArguments(const QStringList &rawArgs)
{
    SplitCliArgs result;
    for (qsizetype i = 0; i < rawArgs.size(); ++i) {
        if (i > 0 && rawArgs.at(i) == QLatin1String("--")) {
            result.hasDoubleDash = true;
            result.ptysharkArgs = rawArgs.mid(0, i);
            result.commandArgs = rawArgs.mid(i + 1);
            return result;
        }
    }
    result.ptysharkArgs = rawArgs;
    return result;
}

QString resolveDefaultUserShell()
{
#ifdef _WIN32
    const QString comspec = qEnvironmentVariable("COMSPEC");
    return comspec.isEmpty() ? QStringLiteral("cmd.exe") : comspec;
#else
    const QString envShell = qEnvironmentVariable("SHELL").trimmed();
    if (!envShell.isEmpty()) {
        return envShell;
    }
    if (struct passwd *pw = ::getpwuid(::getuid())) {
        if (pw->pw_shell && pw->pw_shell[0] != '\0') {
            return QString::fromLocal8Bit(pw->pw_shell);
        }
    }
    return QStringLiteral("/bin/sh");
#endif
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
    parser.addOption(
        {QStringLiteral("run"),
         QStringLiteral("Run a command under live capture with auto-TLS decryption (-- <cmd> [args...])")});
    parser.addOption({QStringLiteral("shell"),
                      QStringLiteral("Open an interactive login shell under live capture with auto-TLS decryption")});
    parser.addOption(
        {QStringLiteral("wait"),
         QStringLiteral("With --run, keep the command attached to the native terminal and open TUI on exit")});
    parser.addOption(
        {QStringLiteral("no-decrypt"),
         QStringLiteral("Disable automatic ephemeral TLS keylog injection (SSLKEYLOGFILE / NODE_OPTIONS)")});
    parser.addOption({QStringLiteral("no-process-filter"),
                      QStringLiteral("Disable automatic frame.process.pid display filtering with --run / --shell")});
    parser.addOption(
        {QStringLiteral("embed-secrets"),
         QStringLiteral("Default 'Embed TLS Secrets (DSB)' on in Save dialog and embed into -w .pcapng files")});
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
    parser.addPositionalArgument(QStringLiteral("infile"),
                                 QStringLiteral("Capture file to read (or command after --run --)"),
                                 QStringLiteral("[infile]"));
}

bool validateAndBuildRunConfig(const QCommandLineParser &parser, const SplitCliArgs &split, bool ptyViewAvailable,
                               bool skipLiveCapture, RunSessionConfig &outConfig, QString &outInputFile,
                               QString &errorOut)
{
    outConfig = RunSessionConfig{};
    outInputFile.clear();
    errorOut.clear();

    const bool hasRun = parser.isSet(QStringLiteral("run"));
    const bool hasShell = parser.isSet(QStringLiteral("shell"));
    const bool hasWait = parser.isSet(QStringLiteral("wait"));
    const bool hasNoDecrypt = parser.isSet(QStringLiteral("no-decrypt"));
    const bool hasNoProcFilter = parser.isSet(QStringLiteral("no-process-filter"));
    const bool hasEmbedSecrets = parser.isSet(QStringLiteral("embed-secrets"));
    const bool hasRead = parser.isSet(QStringLiteral("read"));
    const QStringList positionalArgs = parser.positionalArguments();

    if (hasRun && hasShell) {
        errorOut = QStringLiteral("Cannot combine --run and --shell");
        return false;
    }
    if (hasWait && !hasRun) {
        errorOut = QStringLiteral("--wait requires --run");
        return false;
    }
    if ((hasNoDecrypt || hasNoProcFilter) && !hasRun && !hasShell) {
        errorOut = QStringLiteral("--no-decrypt and --no-process-filter require --run or --shell");
        return false;
    }

    int captureCount = 0;
    if (parser.isSet(QStringLiteral("count"))) {
        bool validCount = false;
        captureCount = parser.value(QStringLiteral("count")).toInt(&validCount);
        if (!validCount || captureCount <= 0) {
            errorOut = QStringLiteral("Invalid --count '%1' (must be a positive integer)")
                           .arg(parser.value(QStringLiteral("count")));
            return false;
        }
    }

    if (hasRun || hasShell) {
        if (hasRead) {
            errorOut = QStringLiteral("Cannot combine -r/--read with --run or --shell");
            return false;
        }
        outConfig.interfaces = parser.values(QStringLiteral("interface"));
        outConfig.captureFilter = parser.value(QStringLiteral("capture-filter"));
        outConfig.maxPackets = captureCount;
        outConfig.writeFile = parser.value(QStringLiteral("write"));
        outConfig.userDisplayFilter = parser.value(QStringLiteral("filter"));
        outConfig.decryptEnabled = !hasNoDecrypt;
        outConfig.processFilterEnabled = !hasNoProcFilter;
        outConfig.embedSecretsDefault = hasEmbedSecrets;
        outConfig.skipLiveCapture = skipLiveCapture;
        outConfig.workingDirectory = QDir::currentPath();

        if (hasShell) {
            if (!ptyViewAvailable) {
                errorOut = QStringLiteral("--shell requires QmlTui.PtyView (supported on Linux and macOS)");
                return false;
            }
            if (!positionalArgs.isEmpty() || !split.commandArgs.isEmpty()) {
                errorOut = QStringLiteral("--shell does not take command arguments (use --run -- <cmd> instead)");
                return false;
            }
            outConfig.mode = Ptyshark::RunMode::Shell;
            outConfig.program = resolveDefaultUserShell();
            outConfig.autoStopOnExit = true;
            return true;
        }

        QStringList cmdArgs;
        if (split.hasDoubleDash) {
            if (!positionalArgs.isEmpty()) {
                errorOut = QStringLiteral("Unexpected positional argument before '--' with --run");
                return false;
            }
            cmdArgs = split.commandArgs;
        } else {
            cmdArgs = positionalArgs;
        }
        if (cmdArgs.isEmpty() || cmdArgs.first().trimmed().isEmpty()) {
            errorOut = QStringLiteral("--run requires a command (e.g. ptyshark --run -- curl https://example.com)");
            return false;
        }
        outConfig.program = cmdArgs.first();
        outConfig.arguments = cmdArgs.mid(1);
        outConfig.mode = (hasWait || !ptyViewAvailable) ? Ptyshark::RunMode::CommandWait : Ptyshark::RunMode::Command;
        outConfig.autoStopOnExit = true;
        return true;
    }

    QStringList fileArgs = positionalArgs;
    if (split.hasDoubleDash) {
        fileArgs.append(split.commandArgs);
    }
    if (fileArgs.size() > 1) {
        errorOut = QStringLiteral("Only one capture file may be specified");
        return false;
    }
    if (hasRead && !fileArgs.isEmpty()) {
        errorOut = QStringLiteral("Cannot specify both -r and a positional capture file");
        return false;
    }
    outInputFile =
        hasRead ? parser.value(QStringLiteral("read")) : (!fileArgs.isEmpty() ? fileArgs.first() : QString());
    if ((parser.isSet(QStringLiteral("count")) || parser.isSet(QStringLiteral("capture-filter")) ||
         parser.isSet(QStringLiteral("write"))) &&
        !parser.isSet(QStringLiteral("interface"))) {
        errorOut = QStringLiteral("-c/--count, -f/--capture-filter, and -w/--write require -i/--interface");
        return false;
    }
    outConfig.embedSecretsDefault = hasEmbedSecrets;
    return true;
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

} // namespace PtysharkApp
