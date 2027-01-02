// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include <QCommandLineOption>
#include <QElapsedTimer>

#include "app/app_bootstrap.h"
#include "core/capture_session.h"
#include "inspect_harness.h"

int main(int argc, char **argv)
{
    PtysharkApp::AppRunHooks hooks;
    hooks.applicationName = QStringLiteral("ptyshark_harness");

    hooks.addExtraOptions = [](QCommandLineParser &parser) {
        auto addHiddenOption = [&](QCommandLineOption option) {
            option.setFlags(QCommandLineOption::HiddenFromHelp);
            parser.addOption(option);
        };
        addHiddenOption({QStringLiteral("inspect"), QStringLiteral("Print model data as JSON without starting TUI")});
        addHiddenOption(
            {QStringLiteral("inspect-follow"), QStringLiteral("Include ASCII and hex stream data with --inspect")});
        addHiddenOption({QStringLiteral("row"), QStringLiteral("Zero-based row to inspect"), QStringLiteral("row"),
                         QStringLiteral("0")});
        addHiddenOption({QStringLiteral("exercise"),
                         QStringLiteral("Exercise filtering and repeated close/reopen before inspecting")});
        addHiddenOption({QStringLiteral("benchmark"),
                         QStringLiteral("Measure cached model reads and navigation (with --inspect)")});
        addHiddenOption({QStringLiteral("run-no-capture"),
                         QStringLiteral("Skip dumpcap live capture in --run/--shell (for unprivileged UI tests)")});
    };

    hooks.logModeOverride = [](const QCommandLineParser &parser) -> std::optional<LogRedirection::Mode> {
        if (parser.isSet(QStringLiteral("inspect"))) {
            return LogRedirection::Mode::Inspect;
        }
        return std::nullopt;
    };

    hooks.validateEarly = [](const QCommandLineParser &parser, const QString &inputFile, QString &errorOut) -> bool {
        if (parser.isSet(QStringLiteral("inspect")) && inputFile.isEmpty()) {
            errorOut = QStringLiteral("Missing -r with --inspect");
            return false;
        }
        bool validRow = false;
        const int requestedRow = parser.value(QStringLiteral("row")).toInt(&validRow);
        if (!validRow || requestedRow < 0) {
            errorOut = QStringLiteral("Invalid --row");
            return false;
        }
        return true;
    };

    hooks.deferInitialFilter = [](const QCommandLineParser &parser) -> bool {
        return parser.isSet(QStringLiteral("exercise"));
    };

    hooks.skipRunLiveCapture = [](const QCommandLineParser &parser) -> bool {
        return parser.isSet(QStringLiteral("run-no-capture"));
    };

    hooks.afterSessionOpened = [](const QCommandLineParser &parser, AppContext &appContext, CaptureSession &session,
                                  const QString &inputFile, qint64 initMs, qint64 loadMs,
                                  const LogRedirection &log) -> std::optional<int> {
        const bool isExercise = parser.isSet(QStringLiteral("exercise"));
        if (isExercise && !inputFile.isEmpty()) {
            if (!PtysharkTest::runExerciseChecks(appContext, session, inputFile)) {
                return 3;
            }
        }

        const bool hasFilter = parser.isSet(QStringLiteral("filter"));
        QElapsedTimer filterTimer;
        filterTimer.start();
        if (hasFilter && isExercise && !session.applyFilter(parser.value(QStringLiteral("filter")))) {
            return log.reportStartupError(2, session.status());
        }
        const qint64 filterMs = (hasFilter && isExercise) ? filterTimer.elapsed() : 0;

        const int requestedRow = parser.value(QStringLiteral("row")).toInt();
        if (requestedRow > 0 && requestedRow >= session.packets()->rowCount()) {
            return log.reportStartupError(2, QStringLiteral("Row outside the filtered capture"));
        }
        if (session.packets()->rowCount() > 0) {
            session.selectRow(requestedRow);
        }

        if (parser.isSet(QStringLiteral("inspect"))) {
            PtysharkTest::InspectOptions opts;
            opts.inputFile = inputFile;
            opts.inspectFollow = parser.isSet(QStringLiteral("inspect-follow"));
            opts.benchmark = parser.isSet(QStringLiteral("benchmark"));
            opts.initMs = initMs;
            opts.loadMs = loadMs;
            opts.filterMs = filterMs;
            return PtysharkTest::runInspectOutput(appContext, session, opts, log);
        }
        return std::nullopt;
    };

    return PtysharkApp::runApplication(argc, argv, hooks);
}
