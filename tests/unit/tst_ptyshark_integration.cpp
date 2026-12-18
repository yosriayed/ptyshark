// SPDX-License-Identifier: GPL-2.0-or-later
#include <config.h>

#include <QAbstractItemModelTester>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QModelIndex>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QtTest>
#include <memory>

#include "app/app_context.h"
#include "core/capture_session.h"
#include "file.h"
#include <epan/column.h>
#include <epan/prefs.h>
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
    std::unique_ptr<AppContext> app_;
    std::unique_ptr<CaptureSession> session_;

private slots:
    void initTestCase()
    {
        QVERIFY(configDir_.isValid());
        qputenv("WIRESHARK_CONFIG_DIR", configDir_.path().toUtf8());

        app_ = std::make_unique<AppContext>();
        const QByteArray exe = QCoreApplication::applicationFilePath().toUtf8();
        QVERIFY2(app_->initialize(exe.constData(), Ptyshark::InterfaceDiscovery::Disabled),
                 qPrintable(app_->lastError()));

        session_ = std::make_unique<CaptureSession>(app_.get());
        QVERIFY(session_->isInitialized());
        app_->setActiveSession(session_.get());
    }

    void cleanupTestCase()
    {
        session_.reset();
        app_.reset();
    }

    void testFilterSuggestionServiceAndModel()
    {
        auto *model = session_->filterSuggestions();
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
        QVERIFY2(session_->open(capturePath(QStringLiteral("http-brotli.pcapng"))), qPrintable(session_->status()));
        QAbstractItemModelTester treeTester(session_->protocol(),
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

        // Expensive field-action roles must stay out of roleNames() so TreeView does not
        // compute them eagerly for every visible row; protocolFieldAction() serves them on demand.
        const QHash<int, QByteArray> treeRoles = session_->protocol()->roleNames();
        QVERIFY(!treeRoles.contains(static_cast<int>(TuiProtoTreeModel::ProtoTreeRole::FieldAbbrev)));
        QVERIFY(!treeRoles.contains(filterExprRole));
        QVERIFY(!treeRoles.contains(static_cast<int>(TuiProtoTreeModel::ProtoTreeRole::FieldValue)));
        QVERIFY(treeRoles.contains(static_cast<int>(TuiProtoTreeModel::ProtoTreeRole::ModelIndex)));

        bool foundActionInfo = false;
        for (int row = 0; row < session_->visibleCount(); ++row) {
            session_->selectRow(row);
            const int primarySize = session_->packetBytes()->frameByteCount();
            QCOMPARE(primarySize, session_->packetBytes()->byteCount());
            if (session_->packetBytes()->dataSourceCount() > 1) {
                foundSecondaryBuffer = true;
            }
            auto *tree = session_->protocol();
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
                    if (!foundActionInfo) {
                        const QVariantMap actionInfo = session_->protocolFieldAction(idx);
                        QCOMPARE(actionInfo.value(QStringLiteral("filterExpr")).toString(), filterExpr);
                        QVERIFY(!actionInfo.value(QStringLiteral("label")).toString().isEmpty());
                        foundActionInfo = true;
                    }
                }
                if (start >= 0 && length > 0 && dsIdx == 0) {
                    foundPrimaryField = true;
                }
                if (dsIdx > 0 && start >= 0 && length > 0) {
                    foundSecondaryField = true;
                    session_->packetBytes()->selectField(start, length, dsIdx);
                    QCOMPARE(session_->packetBytes()->activeDataSourceIndex(), dsIdx);
                    QCOMPARE(session_->packetBytes()->frameByteCount(), primarySize);
                    const QModelIndex reverseIdx = session_->selectByteAt(start);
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
        QVERIFY(foundActionInfo);
        session_->close();
    }

    void testColorizerModesAndCache()
    {
        QVERIFY(session_->open(capturePath(QStringLiteral("http.pcap"))));
        auto *model = session_->packets();
        auto *settings = app_->settings();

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
        session_->close();
    }

    void testCaptureSessionWorkflowAndSelectByteAt()
    {
        QSignalSpy filenameSpy(session_.get(), &CaptureSession::filenameChanged);
        QVERIFY(session_->open(capturePath(QStringLiteral("dhcp.pcap"))));
        QCOMPARE(session_->filename(), QStringLiteral("dhcp.pcap"));
        QCOMPARE(session_->totalCount(), 4);
        QCOMPARE(session_->visibleCount(), 4);
        QVERIFY(filenameSpy.size() >= 1);

        // Select row 2 (Frame #3) and reverse-lookup byte 34 (UDP Source Port [34..35])
        session_->selectRow(2);
        QCOMPARE(session_->selectedFrame(), 3);
        const QModelIndex matched = session_->selectByteAt(34);
        QVERIFY(matched.isValid());
        QCOMPARE(session_->packetBytes()->selectedByte(), 34);
        QCOMPARE(session_->packetBytes()->fieldStart(), 34);
        QCOMPARE(session_->packetBytes()->fieldLength(), 2);

        // Invalid filter must fail cleanly without losing visible packets
        QVERIFY(!session_->applyFilter(QStringLiteral("ip == (")));
        QCOMPARE(session_->visibleCount(), 4);

        // Valid filter narrows rows and clearFilter restores all 4
        QVERIFY(session_->applyFilter(QStringLiteral("frame.number == 3")));
        QCOMPARE(session_->visibleCount(), 1);
        QCOMPARE(session_->selectedFrame(), 3);

        QVERIFY(session_->clearFilter());
        QCOMPARE(session_->visibleCount(), 4);

        session_->close();
        QCOMPARE(session_->totalCount(), 0);
        QCOMPARE(session_->visibleCount(), 0);
        QVERIFY(session_->filename().isEmpty());

        // Pre-capture display filter staging (CLI `-i <iface> -Y <filter>` / `-r <file> -Y <filter>`):
        // invalid syntax fails with diagnostic status, valid filter stages cleanly while FILE_CLOSED
        // and is applied in a single pass by open(); reopening over an already-open file clears the filter.
        QVERIFY(!session_->applyFilter(QStringLiteral("ip == (")));
        QVERIFY(!session_->status().isEmpty());
        QVERIFY(session_->applyFilter(QStringLiteral("frame.number == 2")));
        QCOMPARE(session_->filter(), QStringLiteral("frame.number == 2"));
        QVERIFY(session_->open(capturePath(QStringLiteral("dhcp.pcap"))));
        QCOMPARE(session_->totalCount(), 4);
        QCOMPARE(session_->visibleCount(), 1);
        QCOMPARE(session_->selectedFrame(), 2);
        QCOMPARE(session_->filter(), QStringLiteral("frame.number == 2"));

        // Opening another file while already open clears the previous capture's filter.
        QVERIFY(session_->open(capturePath(QStringLiteral("dhcp.pcap"))));
        QCOMPARE(session_->totalCount(), 4);
        QCOMPARE(session_->visibleCount(), 4);
        QVERIFY(session_->filter().isEmpty());
        session_->close();
    }

    void testInterfaceListModelContract()
    {
        auto *ifaces = app_->interfaces();
        QAbstractItemModelTester tester(ifaces, QAbstractItemModelTester::FailureReportingMode::Fatal);
        ifaces->refresh();
        QVERIFY(ifaces->interfaceNameAt(-1).isEmpty());
        QVERIFY(ifaces->interfaceNameAt(ifaces->count()).isEmpty());
    }

    void testSaveAndExportCapture()
    {
        QTemporaryDir outDir;
        QVERIFY(outDir.isValid());

        QVERIFY(session_->open(capturePath(QStringLiteral("dhcp.pcap"))));
        QCOMPARE(session_->totalCount(), 4);

        // Filter to 2 packets and export Displayed Only to .pcapng
        QVERIFY(session_->applyFilter(QStringLiteral("frame.number <= 2")));
        QCOMPARE(session_->visibleCount(), 2);

        const QString exportedPath = outDir.filePath(QStringLiteral("displayed.pcapng"));
        const SaveCaptureResult exportRes =
            session_->saveCapture(exportedPath, Ptyshark::SaveScope::DisplayedPackets, false);
        QVERIFY2(exportRes.ok, qPrintable(exportRes.error));
        QCOMPARE(exportRes.count, 2);

        // Overwrite protection rejects when allowOverwrite == false
        const SaveCaptureResult existsRes =
            session_->saveCapture(exportedPath, Ptyshark::SaveScope::DisplayedPackets, false);
        QVERIFY(!existsRes.ok);
        QVERIFY(existsRes.exists);

        // allowOverwrite == true succeeds
        const SaveCaptureResult overwriteRes =
            session_->saveCapture(exportedPath, Ptyshark::SaveScope::DisplayedPackets, true);
        QVERIFY(overwriteRes.ok);

        // Save All to .pcap
        const QString savedAllPath = outDir.filePath(QStringLiteral("all.pcap"));
        const SaveCaptureResult saveAllRes =
            session_->saveCapture(savedAllPath, Ptyshark::SaveScope::AllPackets, false);
        QVERIFY2(saveAllRes.ok, qPrintable(saveAllRes.error));
        QCOMPARE(session_->filename(), QStringLiteral("all.pcap"));

        // Verify exported displayed file really has 2 packets and saved-all has 4 packets
        QVERIFY(session_->open(exportedPath));
        QCOMPARE(session_->totalCount(), 2);
        QVERIFY(session_->open(savedAllPath));
        QCOMPARE(session_->totalCount(), 4);

        // Unsaved temporary capture: DisplayedPackets export preserves hasUnsavedData,
        // whereas AllPackets save reloads into the target file and clears hasUnsavedData.
        const QString tempLivePath = outDir.filePath(QStringLiteral("temp_live.pcap"));
        QVERIFY(QFile::copy(capturePath(QStringLiteral("dhcp.pcap")), tempLivePath));
        QVERIFY(session_->open(tempLivePath));
        session_->capture()->is_tempfile = true;
        QVERIFY(session_->hasUnsavedData());
        QVERIFY(session_->applyFilter(QStringLiteral("frame.number <= 2")));
        const SaveCaptureResult tempDisplayed = session_->saveCapture(
            outDir.filePath(QStringLiteral("temp_displayed.pcapng")), Ptyshark::SaveScope::DisplayedPackets, false);
        QVERIFY2(tempDisplayed.ok, qPrintable(tempDisplayed.error));
        QCOMPARE(tempDisplayed.count, 2);
        QVERIFY(session_->hasUnsavedData());

        const SaveCaptureResult tempAll = session_->saveCapture(outDir.filePath(QStringLiteral("temp_saved.pcapng")),
                                                                Ptyshark::SaveScope::AllPackets, false);
        QVERIFY2(tempAll.ok, qPrintable(tempAll.error));
        QCOMPARE(tempAll.count, 4);
        QVERIFY(!session_->hasUnsavedData());

        QVERIFY(!app_->settings()->recentFiles().isEmpty());
        session_->close();
    }

    void testFindPacketAndGoToFrame()
    {
        QVERIFY(session_->open(capturePath(QStringLiteral("dhcp.pcap"))));
        session_->selectRow(0);
        QCOMPARE(session_->selectedFrame(), 1);

        auto *search = session_->search();

        // Go to Frame #3
        QVERIFY(search->goToFrame(3));
        QCOMPARE(session_->selectedFrame(), 3);
        QVERIFY(!search->goToFrame(0));
        QVERIFY(!search->goToFrame(99));

        // Find by Display Filter
        session_->selectRow(0);
        QVERIFY(search->findWithOptions(QStringLiteral("frame.number == 4"), Ptyshark::FindMode::DisplayFilter,
                                        Ptyshark::FindScope::PacketDetails, false, true));
        QCOMPARE(session_->selectedFrame(), 4);

        // Find by String in Packet Details (case-insensitive) emits matchedFieldRequested
        QSignalSpy matchSpy(session_.get(), &CaptureSession::matchedFieldRequested);
        session_->selectRow(0);
        QVERIFY(search->findWithOptions(QStringLiteral("offer"), Ptyshark::FindMode::String,
                                        Ptyshark::FindScope::PacketDetails, false, true));
        QCOMPARE(session_->selectedFrame(), 2);
        QVERIFY(matchSpy.size() >= 1);

        // Find by String in Packet List (summary Info column)
        session_->selectRow(0);
        QVERIFY(search->findWithOptions(QStringLiteral("ACK"), Ptyshark::FindMode::String,
                                        Ptyshark::FindScope::PacketList, true, true));
        QCOMPARE(session_->selectedFrame(), 4);

        // Find by Hex Bytes (DHCP magic cookie 63 82 53 63)
        session_->selectRow(0);
        QVERIFY(search->findWithOptions(QStringLiteral("63 82 53 63"), Ptyshark::FindMode::HexBytes,
                                        Ptyshark::FindScope::PacketBytes, false, true));
        QCOMPARE(session_->selectedFrame(), 2);
        QVERIFY(search->findNext());
        QCOMPARE(session_->selectedFrame(), 3);
        QVERIFY(search->findPrevious());
        QCOMPARE(session_->selectedFrame(), 2);

        // Filter hides Frame #2 -> goToFrame(2) reports hidden & returns false
        QVERIFY(session_->applyFilter(QStringLiteral("frame.number == 1 || frame.number == 4")));
        QVERIFY(!search->goToFrame(2));
        QVERIFY(session_->status().contains(QStringLiteral("hidden")));
        QVERIFY(search->goToFrame(4));
        QCOMPARE(session_->selectedFrame(), 4);

        // Display filter history recorded
        QVERIFY(app_->settings()->filterHistory().contains(QStringLiteral("frame.number == 1 || frame.number == 4")));

        // Cancelling an active search while a packet is selected must report "Search cancelled"
        // and return false rather than falsely reporting a match on the starting frame.
        QVERIFY(session_->clearFilter());
        session_->selectRow(0);
        QCOMPARE(session_->selectedFrame(), 1);
        QMetaObject::Connection cancelConn =
            connect(session_.get(), &CaptureSession::progressChanged, session_.get(), [this]() {
                if (session_->progressActive() && session_->progressCancellable()) {
                    session_->cancelOperation();
                }
            });
        const bool cancelledFound =
            search->findWithOptions(QStringLiteral("frame.number == 999"), Ptyshark::FindMode::DisplayFilter,
                                    Ptyshark::FindScope::PacketDetails, false, true);
        disconnect(cancelConn);
        QVERIFY(!cancelledFound);
        QVERIFY(!search->lastMatchFound());
        QCOMPARE(session_->status(), QStringLiteral("Search cancelled"));

        session_->close();
    }

    void testFollowStreamMultiProtocol()
    {
        QVERIFY(session_->open(capturePath(QStringLiteral("http.pcap"))));
        session_->selectRow(0);

        const auto streams = session_->followStream()->availableStreams(session_->capture(), session_->selectedRow(),
                                                                        session_->visibleCount());
        QVERIFY(streams.size() >= 2);
        QCOMPARE(streams.first().protocol, QStringLiteral("HTTP"));

        bool hasTcp = false;
        for (const auto &s : streams) {
            if (s.protocol == QStringLiteral("TCP")) {
                hasTcp = true;
            }
        }
        QVERIFY(hasTcp);

        const FollowStreamPayload httpData = session_->followStreamData(
            0, Ptyshark::FollowDirection::Both, Ptyshark::FollowFormat::Ascii, QStringLiteral("HTTP"));
        QVERIFY(httpData.valid);
        QCOMPARE(httpData.proto, QStringLiteral("HTTP"));

        const FollowStreamPayload tcpData = session_->followStreamData(
            0, Ptyshark::FollowDirection::Both, Ptyshark::FollowFormat::Ascii, QStringLiteral("TCP"));
        QVERIFY(tcpData.valid);
        QCOMPARE(tcpData.proto, QStringLiteral("TCP"));

        // Paging with tight maxLines reports truncated=true and exact sentinel line
        const FollowStreamPayload paged = session_->followStreamData(
            0, Ptyshark::FollowDirection::Both, Ptyshark::FollowFormat::Ascii, QStringLiteral("TCP"), 2);
        QVERIFY(paged.valid);
        QVERIFY(paged.truncated);
        QCOMPARE(paged.maxLines, 2);
        QCOMPARE(paged.lines.size(), 3);
        QVERIFY(paged.lines.last().text.contains(QStringLiteral("Stream truncated at 2 lines")));

        // Full export (ASCII & HexDump) + overwrite protection
        QTemporaryDir outDir;
        QVERIFY(outDir.isValid());
        const QString asciiOut = outDir.filePath(QStringLiteral("stream.txt"));
        const FollowExportResult expRes = session_->exportFollowStream(
            asciiOut, false, 0, Ptyshark::FollowDirection::Both, Ptyshark::FollowFormat::Ascii, QStringLiteral("HTTP"));
        QVERIFY2(expRes.ok, qPrintable(expRes.error));
        QVERIFY(expRes.bytes > 0);
        QFile f(asciiOut);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY(f.readAll().contains("HTTP"));
        f.close();

        // Overwrite rejected unless allowOverwrite is true
        const FollowExportResult dupRes =
            session_->exportFollowStream(asciiOut, false, 0, Ptyshark::FollowDirection::Both,
                                         Ptyshark::FollowFormat::HexDump, QStringLiteral("HTTP"));
        QVERIFY(!dupRes.ok);
        QVERIFY(dupRes.exists);

        const FollowExportResult hexRes =
            session_->exportFollowStream(asciiOut, true, 0, Ptyshark::FollowDirection::Both,
                                         Ptyshark::FollowFormat::HexDump, QStringLiteral("HTTP"));
        QVERIFY2(hexRes.ok, qPrintable(hexRes.error));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY(f.readAll().startsWith("00000000  "));
        f.close();

        // Exporting onto the currently open capture file must be rejected even with allowOverwrite=true.
        const QString tempCap = outDir.filePath(QStringLiteral("open_http.pcap"));
        QVERIFY(QFile::copy(capturePath(QStringLiteral("http.pcap")), tempCap));
        QVERIFY(session_->open(tempCap));
        session_->selectRow(0);
        const FollowExportResult selfOverwrite = session_->exportFollowStream(
            tempCap, true, 0, Ptyshark::FollowDirection::Both, Ptyshark::FollowFormat::Ascii, QStringLiteral("HTTP"));
        QVERIFY(!selfOverwrite.ok);
        QVERIFY(selfOverwrite.error.contains(QStringLiteral("currently open capture file")));

#ifndef Q_OS_WIN
        // Dangling symlink requires explicit overwrite confirmation.
        const QString danglingLink = outDir.filePath(QStringLiteral("dangling.txt"));
        if (QFile::link(outDir.filePath(QStringLiteral("nonexistent_target.txt")), danglingLink)) {
            const FollowExportResult symRes =
                session_->exportFollowStream(danglingLink, false, 0, Ptyshark::FollowDirection::Both,
                                             Ptyshark::FollowFormat::Ascii, QStringLiteral("HTTP"));
            QVERIFY(!symRes.ok);
            QVERIFY(symRes.exists);
        }
#endif

        session_->close();
    }

    void testProgressAndCancellationCallbacks()
    {
        QSignalSpy progressSpy(session_.get(), &CaptureSession::progressChanged);
        bool stopFlag = false;
        progdlg_t *dlg = create_progress_dlg(nullptr, "Filtering", "packets", true, &stopFlag);
        QVERIFY(dlg != nullptr);
        QVERIFY(session_->progressActive());
        QVERIFY(session_->progressCancellable());
        QCOMPARE(session_->progressTask(), QStringLiteral("Filtering packets"));
        QCOMPARE(session_->progressPercent(), 0);
        QVERIFY(!stopFlag);

        update_progress_dlg(dlg, 0.42f, "42 of 100");
        QCOMPARE(session_->progressPercent(), 42);
        QCOMPARE(session_->progressStatus(), QStringLiteral("42 of 100"));

        QVERIFY(session_->cancelOperation());
        QVERIFY(stopFlag);
        QCOMPARE(session_->progressStatus(), QStringLiteral("Cancelling..."));

        destroy_progress_dlg(dlg);
        QVERIFY(!session_->progressActive());
        QVERIFY(!session_->cancelOperation());
        QVERIFY(progressSpy.size() >= 3);
    }

    void testColumnSortingAndSelectionPreservation()
    {
        QVERIFY(session_->open(capturePath(QStringLiteral("dhcp.pcap"))));
        QCOMPARE(session_->sortColumn(), -1);
        session_->selectRow(1);
        QCOMPARE(session_->selectedFrame(), 2);

        // Sort col 0 ascending then descending
        session_->sortByColumn(0);
        QCOMPARE(session_->sortColumn(), 0);
        QCOMPARE(session_->sortOrder(), static_cast<int>(Qt::AscendingOrder));
        QCOMPARE(session_->selectedFrame(), 2);
        QCOMPARE(session_->selectedRow(), 1);
        QVERIFY(session_->columns(120)
                    .first()
                    .toMap()
                    .value(QStringLiteral("title"))
                    .toString()
                    .contains(QStringLiteral("▲")));

        session_->sortByColumn(0);
        QCOMPARE(session_->sortColumn(), 0);
        QCOMPARE(session_->sortOrder(), static_cast<int>(Qt::DescendingOrder));
        // Frame #4 is now at row 0, and selected Frame #2 moved to row 2
        QCOMPARE(session_->packets()->data(session_->packets()->index(0, 0), Qt::DisplayRole).toString(),
                 QStringLiteral("4"));
        QCOMPARE(session_->selectedFrame(), 2);
        QCOMPARE(session_->selectedRow(), 2);
        QVERIFY(session_->columns(120)
                    .first()
                    .toMap()
                    .value(QStringLiteral("title"))
                    .toString()
                    .contains(QStringLiteral("▼")));

        // Reset restores frame order and Frame #2 back to row 1
        session_->resetSort();
        QCOMPARE(session_->sortColumn(), -1);
        QCOMPARE(session_->packets()->data(session_->packets()->index(0, 0), Qt::DisplayRole).toString(),
                 QStringLiteral("1"));
        QCOMPARE(session_->selectedFrame(), 2);
        QCOMPARE(session_->selectedRow(), 1);

        // Cycle sort column advances through columns
        session_->cycleSortColumn();
        QCOMPARE(session_->sortColumn(), 0);
        session_->cycleSortColumn();
        QCOMPARE(session_->sortColumn(), 1);
        session_->resetSort();
        QCOMPARE(session_->sortColumn(), -1);

        // Every visible column must allocate enough width for its title + sort arrow + rightPadding
        for (const int layoutWidth : {80, 140}) {
            for (int c = 0; c < session_->packets()->columnCount(); ++c) {
                const QVariantList cols =
                    session_->columnsForLayout(layoutWidth, c, static_cast<int>(Qt::AscendingOrder));
                const QVariantMap desc = cols.at(c).toMap();
                const int colWidth = desc.value(QStringLiteral("width")).toInt();
                const int rightPad = desc.value(QStringLiteral("rightPadding")).toInt();
                const QString title = desc.value(QStringLiteral("title")).toString();
                QVERIFY(title.endsWith(QStringLiteral(" ▲")));
                if (colWidth > 0) {
                    QVERIFY2(colWidth - rightPad >= title.size(),
                             qPrintable(QStringLiteral("width=%1 col=%2 title='%3' colWidth=%4 rightPad=%5")
                                            .arg(layoutWidth)
                                            .arg(c)
                                            .arg(title)
                                            .arg(colWidth)
                                            .arg(rightPad)));
                }
            }
        }

        // Text-column sorting auto-expands the column text cache up to maxTextSortRows()
        // and restores the user's baseline gui_packet_list_cached_rows_max on close().
        const unsigned savedMaxCached = prefs.gui_packet_list_cached_rows_max;
        const unsigned savedSortLimit = session_->maxTextSortRows();
        const auto restorePrefs = qScopeGuard([this, savedMaxCached, savedSortLimit] {
            prefs.gui_packet_list_cached_rows_max = savedMaxCached;
            session_->setMaxTextSortRows(savedSortLimit);
        });
        int infoCol = -1;
        for (int c = 0; c < session_->packets()->columnCount(); ++c) {
            if (get_column_format(c) == COL_INFO) {
                infoCol = c;
                break;
            }
        }
        QVERIFY(infoCol >= 0);

        prefs.gui_packet_list_cached_rows_max = 1;
        session_->setMaxTextSortRows(10);
        session_->sortByColumn(infoCol);
        QCOMPARE(session_->sortColumn(), infoCol);
        QVERIFY(session_->status().startsWith(QStringLiteral("Sorted by")));
        QCOMPARE(prefs.gui_packet_list_cached_rows_max, static_cast<unsigned>(session_->packets()->rowCount()));

        session_->close();
        QCOMPARE(session_->sortColumn(), -1);
        QCOMPARE(prefs.gui_packet_list_cached_rows_max, 1u);

        // When visible rows exceed both gui_packet_list_cached_rows_max and maxTextSortRows(),
        // sorting a text column refuses cleanly with a ptyshark-specific diagnostic.
        QVERIFY(session_->open(capturePath(QStringLiteral("dhcp.pcap"))));
        prefs.gui_packet_list_cached_rows_max = 1;
        session_->setMaxTextSortRows(2);
        session_->sortByColumn(infoCol);
        QCOMPARE(session_->sortColumn(), -1);
        QVERIFY(session_->status().contains(QStringLiteral("apply a display filter")));
        QVERIFY(!session_->status().startsWith(QStringLiteral("Sorted by")));

        session_->close();
        QCOMPARE(session_->sortColumn(), -1);
    }

    void testMarkAndIgnorePackets()
    {
        QVERIFY(session_->open(capturePath(QStringLiteral("dhcp.pcap"))));
        app_->settings()->setTheme(Ptyshark::ThemeId::WiresharkDark);
        session_->selectRow(0);
        QCOMPARE(session_->markedCount(), 0);
        QCOMPARE(session_->ignoredCount(), 0);
        QVERIFY(!session_->selectedMarked());
        QVERIFY(!session_->selectedIgnored());

        QVERIFY(session_->toggleMarkSelected());
        QCOMPARE(session_->markedCount(), 1);
        QVERIFY(session_->selectedMarked());
        QCOMPARE(session_->packets()->data(session_->packets()->index(0, 0), Qt::BackgroundRole).toString(),
                 QStringLiteral("#404040"));

        QVERIFY(session_->toggleIgnoreSelected());
        QCOMPARE(session_->ignoredCount(), 1);
        QVERIFY(session_->selectedIgnored());
        // Ignored styling takes precedence over marked styling
        QCOMPARE(session_->packets()->data(session_->packets()->index(0, 0), Qt::BackgroundRole).toString(),
                 QStringLiteral("#202020"));

        session_->clearAllIgnores();
        QCOMPARE(session_->ignoredCount(), 0);
        QVERIFY(!session_->selectedIgnored());
        QCOMPARE(session_->packets()->data(session_->packets()->index(0, 0), Qt::BackgroundRole).toString(),
                 QStringLiteral("#404040"));

        session_->clearAllMarks();
        QCOMPARE(session_->markedCount(), 0);
        QVERIFY(!session_->selectedMarked());

        session_->close();
    }

    void testMultipleCaptureSessionsOnSingleAppContext()
    {
        // Primary session opens dhcp.pcap and selects frame #2.
        QVERIFY(session_->open(capturePath(QStringLiteral("dhcp.pcap"))));
        session_->selectRow(1);
        QCOMPARE(session_->selectedFrame(), 2);

        // Callback filtering: cf_cb_file_closing for a foreign capture_file must
        // not disturb this session's selection, while its own capture_file does.
        capture_file foreignCf = {};
        session_->handleCaptureFileEvent(cf_cb_file_closing, &foreignCf);
        QCOMPARE(session_->selectedFrame(), 2);
        QCOMPARE(session_->totalCount(), 4);
        session_->handleCaptureFileEvent(cf_cb_file_closing, session_->capture());
        QCOMPARE(session_->selectedFrame(), 0);
        session_->selectRow(1);
        QCOMPARE(session_->selectedFrame(), 2);

        // Tear down primary session while AppContext/WiresharkRuntime stays alive.
        // (Wireshark's PacketListModel enforces a single live instance via glbl_plist_model.)
        session_.reset();
        QCOMPARE(app_->activeSession(), nullptr);
        QVERIFY(app_->isInitialized());

        // SettingsStore updates while no session is active still take effect on new sessions.
        app_->settings()->setTheme(Ptyshark::ThemeId::WiresharkLight);

        // Create and use a brand-new CaptureSession on the same AppContext without
        // re-initializing epan/wtap.
        {
            CaptureSession secondary(app_.get());
            QVERIFY(secondary.isInitialized());
            QCOMPARE(secondary.colorizer().theme(), Ptyshark::ThemeId::WiresharkLight);
            QCOMPARE(secondary.colorizer().colorMode(), app_->settings()->colorMode());

            app_->setActiveSession(&secondary);
            QCOMPARE(app_->activeSession(), &secondary);
            QVERIFY(secondary.open(capturePath(QStringLiteral("http-brotli.pcapng"))));
            QCOMPARE(secondary.totalCount(), 10);
            QVERIFY(secondary.applyFilter(QStringLiteral("http")));
            QVERIFY(secondary.visibleCount() > 0);

            // Live settings updates propagate immediately to the active session.
            app_->settings()->setTheme(Ptyshark::ThemeId::WiresharkDark);
            QCOMPARE(secondary.colorizer().theme(), Ptyshark::ThemeId::WiresharkDark);
        }

        // Secondary destroyed while active -> AppContext cleared activeSession automatically
        // and WiresharkRuntime remains initialized for subsequent sessions.
        QCOMPARE(app_->activeSession(), nullptr);
        QVERIFY(app_->isInitialized());

        // Recreate session_ on the same AppContext and verify full functionality.
        session_ = std::make_unique<CaptureSession>(app_.get());
        QVERIFY(session_->isInitialized());
        app_->setActiveSession(session_.get());
        QCOMPARE(app_->activeSession(), session_.get());
        QCOMPARE(session_->colorizer().theme(), Ptyshark::ThemeId::WiresharkDark);

        QVERIFY(session_->open(capturePath(QStringLiteral("dhcp.pcap"))));
        QVERIFY(session_->applyFilter(QStringLiteral("frame.number == 2")));
        QCOMPARE(session_->visibleCount(), 1);
        QCOMPARE(session_->selectedFrame(), 2);

        app_->settings()->resetAppearance();
        session_->close();
    }
};

QTEST_MAIN(TstPtysharkIntegration)
#include "tst_ptyshark_integration.moc"
