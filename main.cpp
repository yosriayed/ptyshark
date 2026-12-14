// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include <QCoreApplication>
#include <QCommandLineParser>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QTimer>
#include <QScopeGuard>
#include <QStringList>
#include <algorithm>
#include <cerrno>
#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include "capture_controller.h"
#include "file.h"
#include <app/application_flavor.h>
#include <epan/epan.h>
#include <ui/qt/glib_mainloop_on_qeventloop.h>
#include <wsutil/feature_list.h>
#include <wsutil/file_util.h>
#include <wsutil/socket.h>
#include <wsutil/version_info.h>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <process.h>
#ifdef HAVE_LIBPCAP
#include <capture/capture-wpcap.h>
#endif
#endif
#include <QmlTui/Core/Engine/QtMessageRouting.h>
#ifdef QMLTUI_MODEL_TESTS
#include <QAbstractItemModelTester>
#endif

static int wsDup2(int oldFd, int newFd)
{
#ifdef _WIN32
    return _dup2(oldFd, newFd);
#else
    return ::dup2(oldFd, newFd);
#endif
}

static int openLogFileNoFollow(const QString &logPath)
{
#ifdef _WIN32
    const std::wstring widePath = logPath.toStdWString();
    const DWORD attrs = GetFileAttributesW(widePath.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        return -1;
    }
    HANDLE handle = CreateFileW(
        widePath.c_str(),
        FILE_APPEND_DATA | FILE_READ_ATTRIBUTES | SYNCHRONIZE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT,
        nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return -1;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(handle, &info) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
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

static void gatherTuiCompileInfo(feature_list l)
{
    epan_gather_compile_info(l);
    with_feature(l, "Qt %s", QT_VERSION_STR);
}

static void gatherTuiRuntimeInfo(feature_list l)
{
    epan_gather_runtime_info(l);
    with_feature(l, "Qt %s", qVersion());
}

static QJsonArray treeLabels(QAbstractItemModel *model)
{
    struct Frame {
        QModelIndex parent;
        int nextRow = 0;
        QString label;
        QJsonArray children;
    };
    QVector<Frame> stack;
    stack.push_back(Frame{QModelIndex{}, 0, QString{}, QJsonArray{}});
    while (!stack.isEmpty()) {
        Frame &top = stack.last();
        const int rows = model->rowCount(top.parent);
        if (top.nextRow < rows) {
            const QModelIndex idx = model->index(top.nextRow++, 0, top.parent);
            stack.push_back(Frame{idx, 0, model->data(idx).toString(), QJsonArray{}});
        } else {
            Frame finished = std::move(stack.last());
            stack.pop_back();
            if (stack.isEmpty()) {
                return finished.children;
            }
            stack.last().children.append(QJsonObject{
                {QStringLiteral("label"), finished.label},
                {QStringLiteral("children"), finished.children},
            });
        }
    }
    return QJsonArray{};
}

// A separate process owns all dissection state. The TUI only exchanges bounded
// previews with it; stdin closing (or cancellation by the parent) ends its life.
static int runFollowWorker(CaptureController &controller, const QJsonObject &source)
{
    const qint64 frames = source.value("frames").toInteger();
    if (frames <= 0 || frames > UINT32_MAX || source.value("path").toString().isEmpty()) {
        fprintf(stderr, "Invalid stream source\n");
        return 2;
    }
    // A live capture may keep growing. Read only the frames known when the
    // popup opened so the worker has a stable snapshot and always finishes.
    cf_set_max_records(static_cast<unsigned>(frames));
    const bool opened = controller.open(source.value("path").toString());
    // cf_read reports an error when the record limit is reached, or when a
    // live file ends in an incomplete next record. The known prefix is usable.
    if ((!opened && controller.totalCount() != frames) || controller.totalCount() < frames) {
        fprintf(stderr, "%s\n", qPrintable(controller.status()));
        return 2;
    }

    const int stdinFd = ws_fileno(stdin);
    if (stdinFd < 0) {
        return 2;
    }
#ifdef _WIN32
    _setmode(stdinFd, _O_BINARY);
    const int stdoutFd = ws_fileno(stdout);
    if (stdoutFd >= 0) {
        _setmode(stdoutFd, _O_BINARY);
    }
#endif

    QByteArray input;
    char buffer[4096];
    for (;;) {
        const ws_file_ssize_t count = ws_read(stdinFd, buffer, static_cast<ws_file_size_t>(sizeof(buffer)));
        if (count < 0) {
            if (errno == EINTR) continue;
            return 0;
        }
        if (count == 0) {
            return 0;
        }
        input.append(buffer, count);
        qsizetype newline;
        while ((newline = input.indexOf('\n')) >= 0) {
            const auto doc = QJsonDocument::fromJson(input.left(newline));
            input.remove(0, newline + 1);
            if (!doc.isObject()) {
                return 2;
            }
            const auto command = doc.object();
            const int stream = command.value("stream").toInt(-1);
            const int direction = command.value("direction").toInt(-1);
            const int format = command.value("format").toInt(-1);
            if (stream < 0 || direction < 0 || direction > 2 || format < 0 || format > 1 ||
                command.value("proto").toString().isEmpty()) {
                return 2;
            }
            const qint64 targetFrames = command.value("frames").toInteger(0);
            if (targetFrames > controller.totalCount()) {
                cf_set_max_records(static_cast<unsigned>(std::min<qint64>(targetFrames, UINT32_MAX)));
                controller.open(source.value("path").toString());
                controller.clearFollowStreamCache();
            }
            const auto data = controller.getFollowStreamData(stream, direction, format, command.value("proto").toString());
            const QByteArray response = QJsonDocument(QJsonObject{
                {"request", command.value("request")}, {"data", QJsonObject::fromVariantMap(data)}
            }).toJson(QJsonDocument::Compact) + '\n';
            if (fwrite(response.constData(), 1, size_t(response.size()), stdout) != size_t(response.size()) || fflush(stdout)) {
                return 2;
            }
        }
        if (input.size() > 4096) return 2;
    }
}

int main(int argc, char **argv)
{
#ifdef _WIN32
    std::setlocale(LC_ALL, ".UTF-8");
    create_app_running_mutex();
    const auto appMutexCleanup = qScopeGuard([] { close_app_running_mutex(); });
    ws_init_dll_search_path();
#ifdef HAVE_LIBPCAP
    load_wpcap();
#endif
#else
    std::setlocale(LC_ALL, "");
#endif

    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("wstui");

    const QString canonicalExePath = QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath();
    const QString appDir = canonicalExePath.isEmpty()
        ? QCoreApplication::applicationDirPath()
        : QFileInfo(canonicalExePath).absolutePath();

    // Support relocatable/bundled installs (e.g., <prefix>/bin/wstui with
    // ../share/wireshark): auto-point WIRESHARK_DATA_DIR when unset.
    if (qEnvironmentVariableIsEmpty("WIRESHARK_DATA_DIR")) {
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
    QCommandLineParser parser;
    parser.setApplicationDescription("Interactively capture and analyze network traffic in a terminal");
    parser.addHelpOption();
    parser.addOption({{"v", "version"}, "Display version information and exit"});
    parser.addOption({{"r", "read"}, "Capture file to read", "file"});
    parser.addOption({{"i", "interface"}, "Name or index of interface to capture from", "interface"});
    parser.addOption({{"f", "capture-filter"}, "Packet capture filter (BPF syntax)", "expression"});
    parser.addOption({{"c", "count"}, "Stop after capturing <count> packets", "count"});
    parser.addOption({{"D", "list-interfaces"}, "Print a list of available network interfaces and exit"});
    parser.addOption({{"Y", "filter"}, "Initial display filter", "expression"});
    parser.addOption({"color-mode", "Packet coloring mode: dark (default), text, classic, off", "mode", "dark"});
    parser.addOption({"no-mouse", "Disable mouse tracking to enable native terminal mouse text selection"});
    parser.addOption({{"l", "log-file"}, "Write diagnostic and stderr output to <file> (use '-' or 'stderr' to disable redirection)", "file"});
    auto addHiddenOption = [&](QCommandLineOption option) {
        option.setFlags(QCommandLineOption::HiddenFromHelp);
        parser.addOption(option);
        return option;
    };
    const auto inspectOption = addHiddenOption({"inspect", "Print model data as JSON without starting the terminal"});
    const auto inspectFollowOption = addHiddenOption({"inspect-follow", "Include ASCII and hex stream data with --inspect"});
    const auto followWorkerOption = addHiddenOption({"follow-worker", "Internal stream loader", "source"});
    const auto rowOption = addHiddenOption({"row", "Zero-based row to inspect", "row", "0"});
    const auto exerciseOption = addHiddenOption({"exercise", "Exercise filtering and repeated close/reopen before inspecting"});
    const auto benchmarkOption = addHiddenOption({"benchmark", "Measure cached model reads and packet navigation (with --inspect)"});
    parser.addPositionalArgument("infile", "Capture file to read", "[infile]");
    parser.process(app);

    ws_init_version_info("Wireshark TUI", application_flavor_name_proper(),
                         application_get_vcs_version_info,
                         gatherTuiCompileInfo, gatherTuiRuntimeInfo);
    if (parser.isSet("version")) {
        show_version();
        return 0;
    }

    const bool isInspect = parser.isSet(inspectOption);
    const bool isListInterfaces = parser.isSet("list-interfaces");
    const bool isFollowWorker = parser.isSet(followWorkerOption);
    const bool isInteractive = !isInspect && !isListInterfaces && !isFollowWorker;

    QString logPath;
    if (parser.isSet("log-file")) {
        logPath = parser.value("log-file");
    } else if (qEnvironmentVariableIsSet("WIRESHARK_TUI_LOG")) {
        logPath = qEnvironmentVariable("WIRESHARK_TUI_LOG");
    }

    const bool disableLogRedirection = (logPath == "-" || logPath.compare("stderr", Qt::CaseInsensitive) == 0);
    if (disableLogRedirection) {
        logPath.clear();
    }

    const int stderrFd = ws_fileno(stderr);
    int savedStderrFd = -1;
    // File pointer for persistent session log (if redirection enabled)
    FILE *logFp = nullptr;
    const bool redirectStderr = (stderrFd >= 0) && !disableLogRedirection && (!logPath.isEmpty() || isInteractive);
    if (redirectStderr) {
        savedStderrFd = ws_dup(stderrFd);
        int logFd = -1;
        if (!logPath.isEmpty()) {
            logFd = openLogFileNoFollow(logPath);
            if (logFd < 0) {
                logPath.clear();
            }
        }
        if (logFd < 0) {
#ifdef _WIN32
            logFd = ws_open("NUL", O_WRONLY, 0);
#else
            logFd = ws_open("/dev/null", O_WRONLY, 0);
#endif
        }
        if (logFd >= 0) {
            logFp = ws_fdopen(logFd, "a");
            if (!logFp) {
                ws_close(logFd);
                logPath.clear();
            }
        }
        if (logFp) {
            wsDup2(ws_fileno(logFp), stderrFd);
            std::setvbuf(stderr, nullptr, _IONBF, 0);
            if (!logPath.isEmpty()) {
                const QString timeStr = QDateTime::currentDateTimeUtc().toString("yyyy-MM-dd hh:mm:ss.zzz");
                fprintf(stderr, "\n=== wstui session started at %s (PID %d) ===\n",
                        qPrintable(timeStr), static_cast<int>(ws_getpid()));
                fflush(stderr);
            }
        }
    }

    // Restores original stderr descriptor and closes session log when main() exits.
    const auto logCleanup = qScopeGuard([&] {
        std::fflush(stderr);
        if (savedStderrFd >= 0) {
            wsDup2(savedStderrFd, stderrFd);
            ws_close(savedStderrFd);
            savedStderrFd = -1;
        }
        if (logFp) {
            std::fclose(logFp);
            logFp = nullptr;
        }
    });

    auto routing = qmltui::QtMessageRouting::install(
        [&](const qmltui::QtMessage &msg) {
            if (isInspect) {
                std::fprintf(stderr, "%s\n", qPrintable(msg.message));
                std::fflush(stderr);
                return;
            }
            const char *levelStr = "INFO";
            switch (msg.type) {
            case QtDebugMsg:    levelStr = "DEBUG"; break;
            case QtInfoMsg:     levelStr = "INFO"; break;
            case QtWarningMsg:  levelStr = "WARN"; break;
            case QtCriticalMsg: levelStr = "CRITICAL"; break;
            case QtFatalMsg:    levelStr = "FATAL"; break;
            }
            const QString timeStr = msg.timestampUtc.toString("yyyy-MM-dd hh:mm:ss.zzz");
            // stderr already targets the session log when redirection is enabled.
            std::fprintf(stderr, "%s [Qt %s] %s\n", qPrintable(timeStr), levelStr, qPrintable(msg.message));
            std::fflush(stderr);
        },
        [&](const qmltui::QtMessage &msg) {
            if (savedStderrFd >= 0) {
                const QByteArray bytes = msg.formattedMessage().toLocal8Bit() + "\n";
                const auto written = ws_write(savedStderrFd, bytes.constData(), static_cast<ws_file_size_t>(bytes.size()));
                Q_UNUSED(written);
            } else {
                std::fprintf(stderr, "%s\n", qPrintable(msg.formattedMessage()));
                std::fflush(stderr);
            }
        }
    );

    auto reportStartupError = [&](int exitCode, const QString &msg) {
        if (!msg.isEmpty()) {
            fprintf(stderr, "%s\n", qPrintable(msg));
            if (savedStderrFd >= 0 && ws_isatty(savedStderrFd)) {
                const QByteArray bytes = msg.toLocal8Bit() + "\n";
                const auto written = ws_write(savedStderrFd, bytes.constData(), static_cast<ws_file_size_t>(bytes.size()));
                Q_UNUSED(written);
            }
        }
        return exitCode;
    };

    if (char *sockErr = ws_init_sockets()) {
        const QString errMsg = QString::fromUtf8(sockErr);
        g_free(sockErr);
        return reportStartupError(1, errMsg);
    }
    const auto socketCleanup = qScopeGuard([] { ws_cleanup_sockets(); });

    const QStringList positionalArgs = parser.positionalArguments();
    if (positionalArgs.size() > 1) {
        return reportStartupError(2, QStringLiteral("Only one capture file may be specified"));
    }
    if (parser.isSet("read") && !positionalArgs.isEmpty()) {
        return reportStartupError(2, QStringLiteral("Cannot specify both -r and a positional capture file"));
    }
    const QString inputFile = parser.isSet("read")
        ? parser.value("read")
        : (!positionalArgs.isEmpty() ? positionalArgs.first() : QString());

    if (isInspect && inputFile.isEmpty()) {
        return reportStartupError(2, QStringLiteral("Missing -r with --inspect"));
    }

    const QByteArray executablePath = (canonicalExePath.isEmpty()
        ? QCoreApplication::applicationFilePath()
        : canonicalExePath).toUtf8();
    CaptureController controller;
    controller.setLogPath(logPath);
    if (!controller.initialize(executablePath.isEmpty() ? argv[0] : executablePath.constData(), !isFollowWorker)) {
        return reportStartupError(1, controller.status());
    }
    if (isFollowWorker) {
        const auto doc = QJsonDocument::fromJson(parser.value(followWorkerOption).toUtf8());
        if (!doc.isObject()) {
            return reportStartupError(2, QStringLiteral("Invalid follow-worker specification"));
        }
        return runFollowWorker(controller, doc.object());
    }

    if (parser.isSet("color-mode")) {
        const QString modeStr = parser.value("color-mode").toLower();
        if (modeStr == "text") {
            controller.setColorMode(TuiPacketColorizer::ColorText, false);
        } else if (modeStr == "classic") {
            controller.setColorMode(TuiPacketColorizer::ColorClassic, false);
        } else if (modeStr == "off") {
            controller.setColorMode(TuiPacketColorizer::ColorOff, false);
        } else {
            controller.setColorMode(TuiPacketColorizer::ColorDark, false);
        }
    }

    if (parser.isSet("list-interfaces")) {
        const auto ifaces = controller.refreshInterfaces();
        for (qsizetype i = 0; i < ifaces.size(); ++i) {
            const auto map = ifaces[i].toMap();
            const QString name = map["name"].toString();
            const QString desc = map["description"].toString();
            if (!desc.isEmpty() && desc != name) {
                printf("%d. %s (%s)\n", static_cast<int>(i + 1), qPrintable(name), qPrintable(desc));
            } else {
                printf("%d. %s\n", static_cast<int>(i + 1), qPrintable(name));
            }
        }
        return 0;
    }

    bool validRow = false;
    const int requestedRow = parser.value(rowOption).toInt(&validRow);
    if (!validRow || requestedRow < 0) {
        return reportStartupError(2, "Invalid --row");
    }

    if (parser.isSet("no-mouse")) {
        controller.setNoMouse(true);
    }

    QElapsedTimer startup;
    startup.start();
    const auto initMs = startup.elapsed();

    if (!inputFile.isEmpty()) {
        if (!controller.open(inputFile)) {
            return reportStartupError(2, controller.status());
        }
    } else if (parser.isSet("interface")) {
        const QString iface = parser.value("interface");
        const QString cfilter = parser.value("capture-filter");
        const int count = parser.value("count").toInt();
        if (!controller.startCapture(iface, cfilter, count)) {
            return reportStartupError(2, controller.status());
        }
    } else {
        // No file or interface supplied: open interface picker dialog in TUI
        controller.setInterfacePickerOpen(true);
    }
    const auto loadMs = startup.elapsed() - initMs;

    if (parser.isSet(exerciseOption) && !inputFile.isEmpty()) {
#ifdef QMLTUI_MODEL_TESTS
        QAbstractItemModelTester packetSourceTester(&controller.packetSource(), QAbstractItemModelTester::FailureReportingMode::Fatal);
        QAbstractItemModelTester packetTester(controller.packets(), QAbstractItemModelTester::FailureReportingMode::Fatal);
        QAbstractItemModelTester treeTester(controller.protocol(), QAbstractItemModelTester::FailureReportingMode::Fatal);
#endif
        const int count = controller.packets()->rowCount();
        for (int n = 0; n < 3; ++n) {
            if (count) controller.selectRow(count - 1);
            if (controller.applyFilter("ip == (")) return 3;
            if (controller.packets()->rowCount() != count) return 3;
            if (!controller.applyFilter("frame.number == 0")) return 3;
            if (controller.packets()->rowCount() || controller.protocol()->rowCount() || !controller.rawBytes().isEmpty()) return 3;
            if (!controller.applyFilter("") || controller.packets()->rowCount() != count) return 3;
            controller.close();
            if (controller.packets()->rowCount() || controller.protocol()->rowCount()) return 3;
            if (!controller.open(inputFile)) return 3;
        }
    }

    QElapsedTimer filterTimer;
    filterTimer.start();
    if (parser.isSet("filter") && !controller.applyFilter(parser.value("filter"))) {
        return reportStartupError(2, controller.status());
    }
    const auto filterMs = filterTimer.elapsed();

    if (controller.packets()->rowCount() > 0) {
        if (requestedRow >= controller.packets()->rowCount() && requestedRow != 0) {
            return reportStartupError(2, "Row outside the filtered capture");
        }
        controller.selectRow(requestedRow);
    }

    if (isInspect) {
        auto *model = controller.packets();
        QJsonArray rows;
        for (int row = 0; row < std::min(256, model->rowCount()); ++row) {
            QJsonArray columns;
            for (int col = 0; col < model->columnCount(); ++col) columns.append(model->data(model->index(row, col)).toString());
            QVariant bg = model->data(model->index(row, 0), Qt::BackgroundRole);
            QVariant fg = model->data(model->index(row, 0), Qt::ForegroundRole);
            rows.append(QJsonObject{
                {"frame", int(controller.packetProxy().getRowFdata(row)->num)},
                {"columns", columns},
                {"bg", bg.isValid() ? bg.toString() : ""},
                {"fg", fg.isValid() ? fg.toString() : ""}
            });
        }
        QJsonObject result{{"count", model->rowCount()}, {"rows", rows},
            {"tree", treeLabels(controller.protocol())}, {"bytes", QString::fromLatin1(controller.rawBytes().toHex())},
            {"init_ms", initMs}, {"load_ms", loadMs}, {"filter_ms", filterMs},
            {"selected_protocol", controller.selectedProtocol()},
            {"selected_stream", controller.selectedStream()},
            {"selected_stream_id", controller.selectedStreamId()},
            {"selected_stream_proto", controller.selectedStreamProto()},
            {"color_mode", controller.colorModeName()},
            {"no_mouse", controller.noMouse()}};
        if (parser.isSet(inspectFollowOption)) {
            int updates = 0;
            const auto connection = QObject::connect(&controller, &CaptureController::changed,
                                                      &controller, [&updates] { ++updates; });
            QElapsedTimer timer;
            timer.start();
            result["follow"] = QJsonObject::fromVariantMap(controller.getFollowStreamData());
            result["follow_ms"] = timer.elapsed();
            result["follow_updates"] = updates;
            QObject::disconnect(connection);
            result["follow_hex"] = QJsonObject::fromVariantMap(controller.getFollowStreamData(-1, 0, 1));
            controller.closeFollowStream();
        }
        if (parser.isSet(benchmarkOption) && model->rowCount()) {
            QVector<qint64> reads, navigation;
            QElapsedTimer timer;
            for (int i = 0; i < 1000; ++i) {
                const int row = i % std::min(100, model->rowCount());
                for (int col = 0; col < model->columnCount(); ++col) model->data(model->index(row, col));
                timer.start();
                for (int col = 0; col < model->columnCount(); ++col) model->data(model->index(row, col));
                reads.append(timer.nsecsElapsed());
                timer.restart();
                controller.selectRow(row);
                navigation.append(timer.nsecsElapsed());
            }
            std::sort(reads.begin(), reads.end());
            std::sort(navigation.begin(), navigation.end());
            result["cached_row_p95_us"] = reads[949] / 1000.0;
            result["selection_p95_us"] = navigation[949] / 1000.0;
        }
        const auto json = QJsonDocument(result).toJson();
        fwrite(json.constData(), 1, size_t(json.size()), stdout);
        return 0;
    }

    int ret = 0;
    {
        QObject glibMainloopParent;
        GLibMainloopOnQEventLoop::setup(&glibMainloopParent);
        QQmlApplicationEngine engine;
        bool addedLocalQmlPath = false;
        {
            const QString bundledQmlDir = QDir::cleanPath(
                QDir(appDir).filePath(QStringLiteral("../qml")));
            if (QDir(bundledQmlDir).exists(QStringLiteral("QmlTui/qmldir"))) {
                engine.addImportPath(bundledQmlDir);
                addedLocalQmlPath = true;
            }
        }
#ifdef WIRESHARK_TUI_INSTALLED_QML_REL_PATH
        if (!addedLocalQmlPath) {
            const QString installedQmlDir = QDir::cleanPath(
                QDir(appDir)
                    .filePath(QStringLiteral(WIRESHARK_TUI_INSTALLED_QML_REL_PATH)));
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
        engine.setInitialProperties({{"controller", QVariant::fromValue(&controller)}});
        engine.loadFromModule("WiresharkTerminal", "Main");
        if (engine.rootObjects().isEmpty()) {
            return reportStartupError(1, "Failed to load QML root object");
        }
        qInfo("Wireshark Terminal UI started");
        ret = app.exec();
    }
    qInfo("Wireshark Terminal UI stopped");
    return ret;
}
