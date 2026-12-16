// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "inspect_harness.h"

#include "app/log_redirection.h"
#include "core/capture_controller.h"

#include <QAbstractItemModelTester>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVector>
#include <algorithm>
#include <cstdio>

namespace
{

QJsonArray treeLabels(QAbstractItemModel *model)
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

} // namespace

namespace PtysharkTest
{

bool runExerciseChecks(CaptureController &controller, const QString &inputFile)
{
    QAbstractItemModelTester packetSourceTester(&controller.packetSource(),
                                                QAbstractItemModelTester::FailureReportingMode::Fatal);
    QAbstractItemModelTester packetTester(controller.packets(), QAbstractItemModelTester::FailureReportingMode::Fatal);
    QAbstractItemModelTester treeTester(controller.protocol(), QAbstractItemModelTester::FailureReportingMode::Fatal);
    QAbstractItemModelTester ifaceTester(controller.interfaces(),
                                         QAbstractItemModelTester::FailureReportingMode::Fatal);
    QAbstractItemModelTester suggestionTester(controller.filterSuggestions(),
                                              QAbstractItemModelTester::FailureReportingMode::Fatal);
    QAbstractItemModelTester followTester(controller.followStream(),
                                          QAbstractItemModelTester::FailureReportingMode::Fatal);

    const int count = controller.packets()->rowCount();
    for (int n = 0; n < 3; ++n) {
        if (count) {
            controller.selectRow(count - 1);
        }
        if (controller.applyFilter(QStringLiteral("ip == ("))) {
            return false;
        }
        if (controller.packets()->rowCount() != count) {
            return false;
        }
        if (!controller.applyFilter(QStringLiteral("frame.number == 0"))) {
            return false;
        }
        if (controller.packets()->rowCount() || controller.protocol()->rowCount() ||
            !controller.packetBytes()->rawBytes().isEmpty()) {
            return false;
        }
        if (!controller.applyFilter(QString()) || controller.packets()->rowCount() != count) {
            return false;
        }
        controller.close();
        if (controller.packets()->rowCount() || controller.protocol()->rowCount()) {
            return false;
        }
        if (!controller.open(inputFile)) {
            return false;
        }
    }
    return true;
}

int runInspectOutput(CaptureController &controller, const InspectOptions &options, const LogRedirection &log)
{
    auto *model = controller.packets();
    QJsonArray rows;
    for (int row = 0; row < (std::min)(256, model->rowCount()); ++row) {
        QJsonArray columns;
        for (int col = 0; col < model->columnCount(); ++col) {
            columns.append(model->data(model->index(row, col)).toString());
        }
        const QVariant bg = model->data(model->index(row, 0), Qt::BackgroundRole);
        const QVariant fg = model->data(model->index(row, 0), Qt::ForegroundRole);
        const frame_data *fdata = controller.packetProxy().getRowFdata(row);
        rows.append(QJsonObject{
            {QStringLiteral("frame"), fdata ? static_cast<qint64>(fdata->num) : 0},
            {QStringLiteral("columns"), columns},
            {QStringLiteral("bg"), bg.isValid() ? bg.toString() : QString()},
            {QStringLiteral("fg"), fg.isValid() ? fg.toString() : QString()},
        });
    }

    auto *settings = controller.settings();
    QJsonArray followProtos;
    const auto streams = controller.followStream()->availableStreams(controller.capture(), controller.selectedRow(),
                                                                     controller.visibleCount());
    for (const auto &s : streams) {
        followProtos.append(s.protocol);
    }

    QJsonObject result = {
        {QStringLiteral("count"), model->rowCount()},
        {QStringLiteral("rows"), rows},
        {QStringLiteral("tree"), treeLabels(controller.protocol())},
        {QStringLiteral("bytes"), QString::fromLatin1(controller.packetBytes()->rawBytes().toHex())},
        {QStringLiteral("data_source_count"), controller.packetBytes()->dataSourceCount()},
        {QStringLiteral("init_ms"), options.initMs},
        {QStringLiteral("load_ms"), options.loadMs},
        {QStringLiteral("filter_ms"), options.filterMs},
        {QStringLiteral("selected_protocol"), controller.selectedProtocol()},
        {QStringLiteral("selected_stream"), controller.selectedStream()},
        {QStringLiteral("selected_stream_id"), controller.selectedStreamId()},
        {QStringLiteral("selected_stream_proto"), controller.selectedStreamProto()},
        {QStringLiteral("available_follow_protocols"), followProtos},
        {QStringLiteral("color_mode"), settings->colorModeName()},
        {QStringLiteral("theme"), Ptyshark::themeKey(settings->theme())},
        {QStringLiteral("layout_preset"), Ptyshark::layoutPresetKey(settings->layoutPreset())},
        {QStringLiteral("no_mouse"), controller.noMouse()},
    };

    if (options.inspectFollow) {
        int updates = 0;
        const auto c1 =
            QObject::connect(&controller, &CaptureController::statusChanged, &controller, [&updates] { ++updates; });
        const auto c2 = QObject::connect(&controller, &CaptureController::selectedPacketChanged, &controller,
                                         [&updates] { ++updates; });
        const auto c3 = QObject::connect(&controller, &CaptureController::totalCountChanged, &controller,
                                         [&updates] { ++updates; });
        QElapsedTimer timer;
        timer.start();
        result[QStringLiteral("follow")] = QJsonObject::fromVariantMap(controller.followStreamData());
        result[QStringLiteral("follow_ms")] = timer.elapsed();
        result[QStringLiteral("follow_updates")] = updates;
        QObject::disconnect(c1);
        QObject::disconnect(c2);
        QObject::disconnect(c3);
        result[QStringLiteral("follow_hex")] = QJsonObject::fromVariantMap(
            controller.followStreamData(-1, Ptyshark::FollowDirection::Both, Ptyshark::FollowFormat::HexDump));
        controller.followStream()->close();
    }

    if (options.benchmark && model->rowCount()) {
        QVector<qint64> reads;
        QVector<qint64> navigation;
        QElapsedTimer timer;
        for (int i = 0; i < 1000; ++i) {
            const int row = i % (std::min)(100, model->rowCount());
            for (int col = 0; col < model->columnCount(); ++col) {
                model->data(model->index(row, col));
            }
            timer.start();
            for (int col = 0; col < model->columnCount(); ++col) {
                model->data(model->index(row, col));
            }
            reads.append(timer.nsecsElapsed());
            timer.restart();
            controller.selectRow(row);
            navigation.append(timer.nsecsElapsed());
        }
        std::sort(reads.begin(), reads.end());
        std::sort(navigation.begin(), navigation.end());
        result[QStringLiteral("cached_row_p95_us")] = reads[949] / 1000.0;
        result[QStringLiteral("selection_p95_us")] = navigation[949] / 1000.0;
    }

    const QByteArray json = QJsonDocument(result).toJson();
    if (std::fwrite(json.constData(), 1, static_cast<size_t>(json.size()), stdout) !=
            static_cast<size_t>(json.size()) ||
        std::fflush(stdout) != 0) {
        return log.reportStartupError(1, QStringLiteral("Failed to write inspect output"));
    }
    return 0;
}

} // namespace PtysharkTest
