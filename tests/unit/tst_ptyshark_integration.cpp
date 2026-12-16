// SPDX-License-Identifier: GPL-2.0-or-later
#include <config.h>

#include <QAbstractItemModelTester>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QModelIndex>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QtTest>
#include <memory>

#include "core/capture_controller.h"
#include <ui/progress_dlg.h>

#ifndef PTYSHARK_TEST_CAPTURES_DIR
#error "PTYSHARK_TEST_CAPTURES_DIR must be defined for tst_ptyshark_integration"
#endif

namespace
{

QString capturePath(const QString &name)
{
    return QDir(QStringLiteral(PTYSHARK_TEST_CAPTURES_DIR)).filePath(name);
}

} // namespace

class TstPtysharkIntegration : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir configDir_;
    std::unique_ptr<CaptureController> controller_;

private slots:
    void initTestCase()
    {
        QVERIFY(configDir_.isValid());
        qputenv("WIRESHARK_CONFIG_DIR", configDir_.path().toUtf8());

        controller_ = std::make_unique<CaptureController>();
        const QByteArray exe = QCoreApplication::applicationFilePath().toUtf8();
        QVERIFY2(controller_->initialize(exe.constData(), Ptyshark::InterfaceDiscovery::Disabled),
                 qPrintable(controller_->status()));
    }

    void cleanupTestCase() { controller_.reset(); }

    void testFilterSuggestionServiceAndModel()
    {
        auto *model = controller_->filterSuggestions();
        QAbstractItemModelTester tester(model, QAbstractItemModelTester::FailureReportingMode::Fatal);

        // Empty query returns common protocols
        model->update(QString(), 0);
        QVERIFY(model->syntaxEmpty());
        QVERIFY(model->syntaxValid());
        QVERIFY(model->count() > 0);
        QCOMPARE(model->textAt(0), QStringLiteral("tcp"));

        // Duplicate-query short-circuit must not reset the model
        QSignalSpy resetSpy(model, &QAbstractItemModel::modelReset);
        model->update(QString(), 0);
        QCOMPARE(resetSpy.size(), 0);

        // Binary-searched protocol prefix
        model->update(QStringLiteral("http"), 4);
        QVERIFY(model->syntaxValid());
        QVERIFY(model->count() > 0);
        bool foundHttp = false;
        for (int i = 0; i < model->count(); ++i) {
            if (model->textAt(i) == QStringLiteral("http")) {
                foundHttp = true;
                break;
            }
        }
        QVERIFY(foundHttp);

        // Display filter function prefix
        model->update(QStringLiteral("len"), 3);
        bool foundLenFunc = false;
        for (int i = 0; i < model->count(); ++i) {
            if (model->textAt(i) == QStringLiteral("len()")) {
                foundLenFunc = true;
                break;
            }
        }
        QVERIFY(foundLenFunc);

        // Dotted protocol fields
        model->update(QStringLiteral("udp."), 4);
        QVERIFY(!model->syntaxValid());
        bool foundUdpPort = false;
        for (int i = 0; i < model->count(); ++i) {
            if (model->textAt(i) == QStringLiteral("udp.port")) {
                foundUdpPort = true;
                break;
            }
        }
        QVERIFY(foundUdpPort);

        // Comparison operators after field
        model->update(QStringLiteral("udp.port "), 9);
        QVERIFY(model->count() > 0);
        QCOMPARE(model->textAt(0), QStringLiteral("=="));

        // Logical operators after valid expression
        model->update(QStringLiteral("tcp "), 4);
        bool foundAnd = false;
        for (int i = 0; i < model->count(); ++i) {
            if (model->textAt(i) == QStringLiteral("and")) {
                foundAnd = true;
                break;
            }
        }
        QVERIFY(foundAnd);

        // Invalid syntax produces error string
        model->update(QStringLiteral("ip == ("), 7);
        QVERIFY(!model->syntaxValid());
        QVERIFY(!model->syntaxError().isEmpty());
    }

    void testProtoTreeModelMultiTvbAndDataSources()
    {
        QVERIFY2(controller_->open(capturePath(QStringLiteral("http-brotli.pcapng"))),
                 qPrintable(controller_->status()));
        QAbstractItemModelTester treeTester(controller_->protocol(),
                                            QAbstractItemModelTester::FailureReportingMode::Fatal);

        // Find the HTTP response packet with Brotli-decompressed body (has secondary data source tvb).
        bool foundPrimaryField = false;
        bool foundSecondaryBuffer = false;
        bool foundSecondaryField = false;
        bool foundFilterExpr = false;
        const int fieldStartRole = static_cast<int>(TuiProtoTreeModel::ProtoTreeRole::FieldStart);
        const int fieldLengthRole = static_cast<int>(TuiProtoTreeModel::ProtoTreeRole::FieldLength);
        const int dataSourceRole = static_cast<int>(TuiProtoTreeModel::ProtoTreeRole::DataSourceIndex);
        const int filterExprRole = static_cast<int>(TuiProtoTreeModel::ProtoTreeRole::FieldFilterExpr);

        for (int row = 0; row < controller_->visibleCount(); ++row) {
            controller_->selectRow(row);
            if (controller_->packetBytes()->dataSourceCount() > 1) {
                foundSecondaryBuffer = true;
            }
            auto *tree = controller_->protocol();
            QVector<QModelIndex> stack;
            for (int r = 0; r < tree->rowCount(); ++r) {
                stack.push_back(tree->index(r, 0));
            }
            while (!stack.isEmpty()) {
                const QModelIndex idx = stack.takeLast();
                const int start = tree->data(idx, fieldStartRole).toInt();
                const int length = tree->data(idx, fieldLengthRole).toInt();
                const int dsIdx = tree->data(idx, dataSourceRole).toInt();
                const QString filterExpr = tree->data(idx, filterExprRole).toString();
                if (!filterExpr.isEmpty()) {
                    foundFilterExpr = true;
                }
                if (start >= 0 && length > 0 && dsIdx == 0) {
                    foundPrimaryField = true;
                }
                if (dsIdx > 0 && start >= 0 && length > 0) {
                    foundSecondaryField = true;
                    controller_->packetBytes()->selectField(start, length, dsIdx);
                    QCOMPARE(controller_->packetBytes()->activeDataSourceIndex(), dsIdx);
                    const QModelIndex reverseIdx = controller_->selectByteAt(start);
                    QVERIFY(reverseIdx.isValid());
                }
                for (int c = 0; c < tree->rowCount(idx); ++c) {
                    stack.push_back(tree->index(c, 0, idx));
                }
            }
        }
        QVERIFY(foundPrimaryField);
        QVERIFY(foundSecondaryBuffer);
        QVERIFY2(foundSecondaryField,
                 "Expected Brotli-decompressed secondary-tvb fields to expose valid offsets and dataSourceIndex > 0");
        QVERIFY(foundFilterExpr);
        controller_->close();
    }

    void testColorizerModesAndCache()
    {
        QVERIFY(controller_->open(capturePath(QStringLiteral("http.pcap"))));
        auto *model = controller_->packets();
        auto *settings = controller_->settings();

        // Default theme is Terminal Default with Auto coloring (native ansi:* palette).
        QCOMPARE(settings->theme(), Ptyshark::ThemeId::Terminal);
        QCOMPARE(settings->colorMode(), Ptyshark::ColorMode::Auto);
        QVERIFY(!model->data(model->index(0, 0), Qt::BackgroundRole).isValid());
        QCOMPARE(model->data(model->index(0, 0), Qt::ForegroundRole).toString(), QStringLiteral("ansi:green"));

        // Auto mode follows the active UI theme: ANSI on Terminal, Dark on WS Dark, Classic on WS Light.
        settings->setTheme(Ptyshark::ThemeId::WiresharkDark);
        settings->applyCliColorMode(Ptyshark::ColorMode::Auto);
        QCOMPARE(model->data(model->index(0, 0), Qt::BackgroundRole).toString(), QStringLiteral("#2b3f20"));
        QCOMPARE(model->data(model->index(0, 0), Qt::ForegroundRole).toString(), QStringLiteral("#cff3a5"));

        settings->setTheme(Ptyshark::ThemeId::WiresharkLight);
        QCOMPARE(model->data(model->index(0, 0), Qt::BackgroundRole).toString(), QStringLiteral("#e4ffc7"));
        QCOMPARE(model->data(model->index(0, 0), Qt::ForegroundRole).toString(), QStringLiteral("#12272e"));

        settings->setTheme(Ptyshark::ThemeId::Terminal);
        QVERIFY(!model->data(model->index(0, 0), Qt::BackgroundRole).isValid());
        QCOMPARE(model->data(model->index(0, 0), Qt::ForegroundRole).toString(), QStringLiteral("ansi:green"));

        // Text mode adapts to Terminal (ansi:*) and WS Light (dark readable foreground) vs WS Dark (pastel).
        settings->applyCliColorMode(Ptyshark::ColorMode::Text);
        QVERIFY(!model->data(model->index(0, 0), Qt::BackgroundRole).isValid());
        QCOMPARE(model->data(model->index(0, 0), Qt::ForegroundRole).toString(), QStringLiteral("ansi:green"));

        settings->setTheme(Ptyshark::ThemeId::WiresharkLight);
        QVERIFY(!model->data(model->index(0, 0), Qt::BackgroundRole).isValid());
        QVERIFY(model->data(model->index(0, 0), Qt::ForegroundRole).toString() != QStringLiteral("#cff3a5"));

        settings->setTheme(Ptyshark::ThemeId::WiresharkDark);
        QVERIFY(!model->data(model->index(0, 0), Qt::BackgroundRole).isValid());
        QCOMPARE(model->data(model->index(0, 0), Qt::ForegroundRole).toString(), QStringLiteral("#cff3a5"));

        // Explicit Dark / Classic / Off overrides
        settings->applyCliColorMode(Ptyshark::ColorMode::Dark);
        const QString darkBg1 = model->data(model->index(0, 0), Qt::BackgroundRole).toString();
        const QString darkBg2 = model->data(model->index(0, 0), Qt::BackgroundRole).toString();
        QCOMPARE(darkBg1, QStringLiteral("#2b3f20"));
        QCOMPARE(darkBg2, darkBg1); // Cache hit matches

        settings->applyCliColorMode(Ptyshark::ColorMode::Classic);
        QCOMPARE(model->data(model->index(0, 0), Qt::BackgroundRole).toString(), QStringLiteral("#e4ffc7"));

        settings->applyCliColorMode(Ptyshark::ColorMode::Off);
        QVERIFY(!model->data(model->index(0, 0), Qt::BackgroundRole).isValid());
        QVERIFY(!model->data(model->index(0, 0), Qt::ForegroundRole).isValid());

        settings->setTheme(Ptyshark::ThemeId::Terminal);
        settings->applyCliColorMode(Ptyshark::ColorMode::Auto);
        controller_->close();
    }

    void testCaptureControllerWorkflowAndSelectByteAt()
    {
        QSignalSpy filenameSpy(controller_.get(), &CaptureController::filenameChanged);
        QVERIFY(controller_->open(capturePath(QStringLiteral("dhcp.pcap"))));
        QCOMPARE(controller_->filename(), QStringLiteral("dhcp.pcap"));
        QCOMPARE(controller_->totalCount(), 4);
        QCOMPARE(controller_->visibleCount(), 4);
        QVERIFY(filenameSpy.size() >= 1);

        // Select row 2 (Frame #3) and reverse-lookup byte 34 (UDP Source Port [34..35])
        controller_->selectRow(2);
        QCOMPARE(controller_->selectedFrame(), 3);
        const QModelIndex matched = controller_->selectByteAt(34);
        QVERIFY(matched.isValid());
        QCOMPARE(controller_->packetBytes()->selectedByte(), 34);
        QCOMPARE(controller_->packetBytes()->fieldStart(), 34);
        QCOMPARE(controller_->packetBytes()->fieldLength(), 2);

        // Invalid filter must fail cleanly without losing visible packets
        QVERIFY(!controller_->applyFilter(QStringLiteral("ip == (")));
        QCOMPARE(controller_->visibleCount(), 4);

        // Valid filter narrows rows and clearFilter restores all 4
        QVERIFY(controller_->applyFilter(QStringLiteral("frame.number == 3")));
        QCOMPARE(controller_->visibleCount(), 1);
        QCOMPARE(controller_->selectedFrame(), 3);

        QVERIFY(controller_->clearFilter());
        QCOMPARE(controller_->visibleCount(), 4);

        controller_->close();
        QCOMPARE(controller_->totalCount(), 0);
        QCOMPARE(controller_->visibleCount(), 0);
        QVERIFY(controller_->filename().isEmpty());
    }

    void testInterfaceListModelContract()
    {
        auto *ifaces = controller_->interfaces();
        QAbstractItemModelTester tester(ifaces, QAbstractItemModelTester::FailureReportingMode::Fatal);
        ifaces->refresh();
        QVERIFY(ifaces->interfaceNameAt(-1).isEmpty());
        QVERIFY(ifaces->interfaceNameAt(ifaces->count()).isEmpty());
    }

    void testSaveAndExportCapture()
    {
        QTemporaryDir outDir;
        QVERIFY(outDir.isValid());

        QVERIFY(controller_->open(capturePath(QStringLiteral("dhcp.pcap"))));
        QCOMPARE(controller_->totalCount(), 4);

        // Filter to 2 packets and export Displayed Only to .pcapng
        QVERIFY(controller_->applyFilter(QStringLiteral("frame.number <= 2")));
        QCOMPARE(controller_->visibleCount(), 2);

        const QString exportedPath = outDir.filePath(QStringLiteral("displayed.pcapng"));
        const QVariantMap exportRes =
            controller_->saveCapture(exportedPath, Ptyshark::SaveScope::DisplayedPackets, false);
        QVERIFY2(exportRes.value(QStringLiteral("ok")).toBool(),
                 qPrintable(exportRes.value(QStringLiteral("error")).toString()));
        QCOMPARE(exportRes.value(QStringLiteral("count")).toInt(), 2);

        // Overwrite protection rejects when allowOverwrite == false
        const QVariantMap existsRes =
            controller_->saveCapture(exportedPath, Ptyshark::SaveScope::DisplayedPackets, false);
        QVERIFY(!existsRes.value(QStringLiteral("ok")).toBool());
        QVERIFY(existsRes.value(QStringLiteral("exists")).toBool());

        // allowOverwrite == true succeeds
        const QVariantMap overwriteRes =
            controller_->saveCapture(exportedPath, Ptyshark::SaveScope::DisplayedPackets, true);
        QVERIFY(overwriteRes.value(QStringLiteral("ok")).toBool());

        // Save All to .pcap
        const QString savedAllPath = outDir.filePath(QStringLiteral("all.pcap"));
        const QVariantMap saveAllRes = controller_->saveCapture(savedAllPath, Ptyshark::SaveScope::AllPackets, false);
        QVERIFY2(saveAllRes.value(QStringLiteral("ok")).toBool(),
                 qPrintable(saveAllRes.value(QStringLiteral("error")).toString()));
        QCOMPARE(controller_->filename(), QStringLiteral("all.pcap"));

        // Verify exported displayed file really has 2 packets and saved-all has 4 packets
        QVERIFY(controller_->open(exportedPath));
        QCOMPARE(controller_->totalCount(), 2);
        QVERIFY(controller_->open(savedAllPath));
        QCOMPARE(controller_->totalCount(), 4);

        QVERIFY(!controller_->settings()->recentFiles().isEmpty());
        controller_->close();
    }

    void testFindPacketAndGoToFrame()
    {
        QVERIFY(controller_->open(capturePath(QStringLiteral("dhcp.pcap"))));
        controller_->selectRow(0);
        QCOMPARE(controller_->selectedFrame(), 1);

        auto *search = controller_->search();

        // Go to Frame #3
        QVERIFY(search->goToFrame(3));
        QCOMPARE(controller_->selectedFrame(), 3);
        QVERIFY(!search->goToFrame(0));
        QVERIFY(!search->goToFrame(99));

        // Find by Display Filter
        controller_->selectRow(0);
        QVERIFY(search->findWithOptions(QStringLiteral("frame.number == 4"), Ptyshark::FindMode::DisplayFilter,
                                        Ptyshark::FindScope::PacketDetails, false, true));
        QCOMPARE(controller_->selectedFrame(), 4);

        // Find by String in Packet Details (case-insensitive) emits matchedFieldRequested
        QSignalSpy matchSpy(controller_.get(), &CaptureController::matchedFieldRequested);
        controller_->selectRow(0);
        QVERIFY(search->findWithOptions(QStringLiteral("offer"), Ptyshark::FindMode::String,
                                        Ptyshark::FindScope::PacketDetails, false, true));
        QCOMPARE(controller_->selectedFrame(), 2);
        QVERIFY(matchSpy.size() >= 1);

        // Find by String in Packet List (summary Info column)
        controller_->selectRow(0);
        QVERIFY(search->findWithOptions(QStringLiteral("ACK"), Ptyshark::FindMode::String,
                                        Ptyshark::FindScope::PacketList, true, true));
        QCOMPARE(controller_->selectedFrame(), 4);

        // Find by Hex Bytes (DHCP magic cookie 63 82 53 63)
        controller_->selectRow(0);
        QVERIFY(search->findWithOptions(QStringLiteral("63 82 53 63"), Ptyshark::FindMode::HexBytes,
                                        Ptyshark::FindScope::PacketBytes, false, true));
        QCOMPARE(controller_->selectedFrame(), 2);
        QVERIFY(search->findNext());
        QCOMPARE(controller_->selectedFrame(), 3);
        QVERIFY(search->findPrevious());
        QCOMPARE(controller_->selectedFrame(), 2);

        // Filter hides Frame #2 -> goToFrame(2) reports hidden & returns false
        QVERIFY(controller_->applyFilter(QStringLiteral("frame.number == 1 || frame.number == 4")));
        QVERIFY(!search->goToFrame(2));
        QVERIFY(controller_->status().contains(QStringLiteral("hidden")));
        QVERIFY(search->goToFrame(4));
        QCOMPARE(controller_->selectedFrame(), 4);

        // Display filter history recorded
        QVERIFY(controller_->settings()->filterHistory().contains(
            QStringLiteral("frame.number == 1 || frame.number == 4")));

        controller_->close();
    }

    void testFollowStreamMultiProtocol()
    {
        QVERIFY(controller_->open(capturePath(QStringLiteral("http.pcap"))));
        controller_->selectRow(0);

        const auto streams = controller_->followStream()->availableStreams(
            controller_->capture(), controller_->selectedRow(), controller_->visibleCount());
        QVERIFY(streams.size() >= 2);
        QCOMPARE(streams.first().protocol, QStringLiteral("HTTP"));

        bool hasTcp = false;
        for (const auto &s : streams) {
            if (s.protocol == QStringLiteral("TCP")) {
                hasTcp = true;
            }
        }
        QVERIFY(hasTcp);

        const QVariantMap httpData = controller_->followStreamData(
            0, Ptyshark::FollowDirection::Both, Ptyshark::FollowFormat::Ascii, QStringLiteral("HTTP"));
        QVERIFY(httpData.value(QStringLiteral("valid")).toBool());
        QCOMPARE(httpData.value(QStringLiteral("proto")).toString(), QStringLiteral("HTTP"));

        const QVariantMap tcpData = controller_->followStreamData(0, Ptyshark::FollowDirection::Both,
                                                                  Ptyshark::FollowFormat::Ascii, QStringLiteral("TCP"));
        QVERIFY(tcpData.value(QStringLiteral("valid")).toBool());
        QCOMPARE(tcpData.value(QStringLiteral("proto")).toString(), QStringLiteral("TCP"));

        // Paging with tight maxLines reports truncated=true and exact sentinel line
        const QVariantMap paged = controller_->followStreamData(
            0, Ptyshark::FollowDirection::Both, Ptyshark::FollowFormat::Ascii, QStringLiteral("TCP"), 2);
        QVERIFY(paged.value(QStringLiteral("valid")).toBool());
        QVERIFY(paged.value(QStringLiteral("truncated")).toBool());
        QCOMPARE(paged.value(QStringLiteral("maxLines")).toInt(), 2);
        const QVariantList pagedLines = paged.value(QStringLiteral("lines")).toList();
        QCOMPARE(pagedLines.size(), 3);
        QVERIFY(pagedLines.last()
                    .toMap()
                    .value(QStringLiteral("text"))
                    .toString()
                    .contains(QStringLiteral("Stream truncated at 2 lines")));

        // Full export (ASCII & HexDump) + overwrite protection
        QTemporaryDir outDir;
        QVERIFY(outDir.isValid());
        const QString asciiOut = outDir.filePath(QStringLiteral("stream.txt"));
        const QVariantMap expRes = controller_->exportFollowStream(
            asciiOut, false, 0, Ptyshark::FollowDirection::Both, Ptyshark::FollowFormat::Ascii, QStringLiteral("HTTP"));
        QVERIFY2(expRes.value(QStringLiteral("ok")).toBool(),
                 qPrintable(expRes.value(QStringLiteral("error")).toString()));
        QVERIFY(expRes.value(QStringLiteral("bytes")).toLongLong() > 0);
        QFile f(asciiOut);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY(f.readAll().contains("HTTP"));
        f.close();

        // Overwrite rejected unless allowOverwrite is true
        const QVariantMap dupRes =
            controller_->exportFollowStream(asciiOut, false, 0, Ptyshark::FollowDirection::Both,
                                            Ptyshark::FollowFormat::HexDump, QStringLiteral("HTTP"));
        QVERIFY(!dupRes.value(QStringLiteral("ok")).toBool());
        QVERIFY(dupRes.value(QStringLiteral("exists")).toBool());

        const QVariantMap hexRes =
            controller_->exportFollowStream(asciiOut, true, 0, Ptyshark::FollowDirection::Both,
                                            Ptyshark::FollowFormat::HexDump, QStringLiteral("HTTP"));
        QVERIFY2(hexRes.value(QStringLiteral("ok")).toBool(),
                 qPrintable(hexRes.value(QStringLiteral("error")).toString()));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY(f.readAll().startsWith("00000000  "));
        f.close();

        controller_->close();
    }

    void testProgressAndCancellationCallbacks()
    {
        QSignalSpy progressSpy(controller_.get(), &CaptureController::progressChanged);
        bool stopFlag = false;
        progdlg_t *dlg = create_progress_dlg(nullptr, "Filtering", "packets", true, &stopFlag);
        QVERIFY(dlg != nullptr);
        QVERIFY(controller_->progressActive());
        QVERIFY(controller_->progressCancellable());
        QCOMPARE(controller_->progressTask(), QStringLiteral("Filtering packets"));
        QCOMPARE(controller_->progressPercent(), 0);
        QVERIFY(!stopFlag);

        update_progress_dlg(dlg, 0.42f, "42 of 100");
        QCOMPARE(controller_->progressPercent(), 42);
        QCOMPARE(controller_->progressStatus(), QStringLiteral("42 of 100"));

        QVERIFY(controller_->cancelOperation());
        QVERIFY(stopFlag);
        QCOMPARE(controller_->progressStatus(), QStringLiteral("Cancelling..."));

        destroy_progress_dlg(dlg);
        QVERIFY(!controller_->progressActive());
        QVERIFY(!controller_->cancelOperation());
        QVERIFY(progressSpy.size() >= 3);
    }

    void testColumnSortingAndSelectionPreservation()
    {
        QVERIFY(controller_->open(capturePath(QStringLiteral("dhcp.pcap"))));
        QCOMPARE(controller_->sortColumn(), -1);
        controller_->selectRow(1);
        QCOMPARE(controller_->selectedFrame(), 2);

        // Sort col 0 ascending then descending
        controller_->sortByColumn(0);
        QCOMPARE(controller_->sortColumn(), 0);
        QCOMPARE(controller_->sortOrder(), static_cast<int>(Qt::AscendingOrder));
        QCOMPARE(controller_->selectedFrame(), 2);
        QCOMPARE(controller_->selectedRow(), 1);
        QVERIFY(controller_->columns(120)
                    .first()
                    .toMap()
                    .value(QStringLiteral("title"))
                    .toString()
                    .contains(QStringLiteral("▲")));

        controller_->sortByColumn(0);
        QCOMPARE(controller_->sortColumn(), 0);
        QCOMPARE(controller_->sortOrder(), static_cast<int>(Qt::DescendingOrder));
        // Frame #4 is now at row 0, and selected Frame #2 moved to row 2
        QCOMPARE(controller_->packets()->data(controller_->packets()->index(0, 0), Qt::DisplayRole).toString(),
                 QStringLiteral("4"));
        QCOMPARE(controller_->selectedFrame(), 2);
        QCOMPARE(controller_->selectedRow(), 2);
        QVERIFY(controller_->columns(120)
                    .first()
                    .toMap()
                    .value(QStringLiteral("title"))
                    .toString()
                    .contains(QStringLiteral("▼")));

        // Reset restores frame order and Frame #2 back to row 1
        controller_->resetSort();
        QCOMPARE(controller_->sortColumn(), -1);
        QCOMPARE(controller_->packets()->data(controller_->packets()->index(0, 0), Qt::DisplayRole).toString(),
                 QStringLiteral("1"));
        QCOMPARE(controller_->selectedFrame(), 2);
        QCOMPARE(controller_->selectedRow(), 1);

        // Cycle sort column advances through columns
        controller_->cycleSortColumn();
        QCOMPARE(controller_->sortColumn(), 0);
        controller_->cycleSortColumn();
        QCOMPARE(controller_->sortColumn(), 1);

        controller_->close();
        QCOMPARE(controller_->sortColumn(), -1);
    }

    void testMarkAndIgnorePackets()
    {
        QVERIFY(controller_->open(capturePath(QStringLiteral("dhcp.pcap"))));
        controller_->settings()->setTheme(Ptyshark::ThemeId::WiresharkDark);
        controller_->selectRow(0);
        QCOMPARE(controller_->markedCount(), 0);
        QCOMPARE(controller_->ignoredCount(), 0);
        QVERIFY(!controller_->selectedMarked());
        QVERIFY(!controller_->selectedIgnored());

        QVERIFY(controller_->toggleMarkSelected());
        QCOMPARE(controller_->markedCount(), 1);
        QVERIFY(controller_->selectedMarked());
        QCOMPARE(controller_->packets()->data(controller_->packets()->index(0, 0), Qt::BackgroundRole).toString(),
                 QStringLiteral("#404040"));

        QVERIFY(controller_->toggleIgnoreSelected());
        QCOMPARE(controller_->ignoredCount(), 1);
        QVERIFY(controller_->selectedIgnored());
        // Ignored styling takes precedence over marked styling
        QCOMPARE(controller_->packets()->data(controller_->packets()->index(0, 0), Qt::BackgroundRole).toString(),
                 QStringLiteral("#202020"));

        controller_->clearAllIgnores();
        QCOMPARE(controller_->ignoredCount(), 0);
        QVERIFY(!controller_->selectedIgnored());
        QCOMPARE(controller_->packets()->data(controller_->packets()->index(0, 0), Qt::BackgroundRole).toString(),
                 QStringLiteral("#404040"));

        controller_->clearAllMarks();
        QCOMPARE(controller_->markedCount(), 0);
        QVERIFY(!controller_->selectedMarked());

        controller_->close();
    }
};

QTEST_MAIN(TstPtysharkIntegration)
#include "tst_ptyshark_integration.moc"
