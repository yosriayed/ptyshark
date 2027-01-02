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
#include "services/tls_keylog_session.h"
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

QString keyPath(const QString &name)
{
    return QDir(QStringLiteral(PTYSHARK_TEST_KEYS_DIR)).filePath(name);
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

    void init()
    {
        if (!session_) {
            session_ = std::make_unique<CaptureSession>(app_.get());
            QVERIFY(session_->isInitialized());
            app_->setActiveSession(session_.get());
        }
        session_->close();
        app_->settings()->resetAppearance();
        app_->settings()->resetLayout();
        app_->settings()->clearFilterHistory();
        app_->settings()->clearRecentFiles();
    }

    void cleanup()
    {
        if (session_) {
            session_->close();
        }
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

        // Parenthesized autocomplete: field suggestions after '(', operators after '(field '
        model->update(QStringLiteral("(tcp) && ("), 10);
        QVERIFY(model->count() > 0);
        bool parenFieldFound = false;
        for (int i = 0; i < model->count(); ++i) {
            if (model->textAt(i) == QStringLiteral("tcp")) {
                parenFieldFound = true;
                break;
            }
        }
        QVERIFY(parenFieldFound);

        model->update(QStringLiteral("(tcp) && (udp.port "), 19);
        QVERIFY(model->count() > 0);
        QCOMPARE(model->textAt(0), QStringLiteral("=="));
        bool parenAndFound = false;
        for (int i = 0; i < model->count(); ++i) {
            if (model->textAt(i) == QStringLiteral("and")) {
                parenAndFound = true;
                break;
            }
        }
        QVERIFY(parenAndFound);

        model->update(QStringLiteral("(tcp) && (udp.port == "), 22);
        for (int i = 0; i < model->count(); ++i) {
            QVERIFY(model->textAt(i) != QStringLiteral("and"));
            QVERIFY(model->textAt(i) != QStringLiteral("=="));
        }

        // Open quoted string suppresses completions instead of suggesting protocols/operators.
        model->update(QStringLiteral("http.host == \"tcp"), 17);
        QCOMPARE(model->count(), 0);

        // Invalid syntax produces error string; clear() resets syntax state cleanly.
        model->update(QStringLiteral("ip == ("), 7);
        QVERIFY(!model->syntaxValid());
        QVERIFY(!model->syntaxError().isEmpty());
        model->clear();
        QVERIFY(model->syntaxValid());
        QVERIFY(model->syntaxEmpty());
        QVERIFY(model->syntaxError().isEmpty());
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

        // Expensive per-node roles must stay out of roleNames() so TreeView does not
        // compute them eagerly for every visible row; protocolFieldAction() and
        // protocolFieldHighlight() serve them on demand.
        const QHash<int, QByteArray> treeRoles = session_->protocol()->roleNames();
        QVERIFY(!treeRoles.contains(fieldStartRole));
        QVERIFY(!treeRoles.contains(fieldLengthRole));
        QVERIFY(!treeRoles.contains(dataSourceRole));
        QVERIFY(!treeRoles.contains(static_cast<int>(TuiProtoTreeModel::ProtoTreeRole::FieldAbbrev)));
        QVERIFY(!treeRoles.contains(filterExprRole));
        QVERIFY(!treeRoles.contains(static_cast<int>(TuiProtoTreeModel::ProtoTreeRole::FieldValue)));
        QVERIFY(treeRoles.contains(static_cast<int>(TuiProtoTreeModel::ProtoTreeRole::ModelIndex)));

        bool foundActionInfo = false;
        QVariant savedPersistentIndex;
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
                        const QVariant modelIdxVar =
                            tree->data(idx, static_cast<int>(TuiProtoTreeModel::ProtoTreeRole::ModelIndex));
                        savedPersistentIndex = modelIdxVar;
                        const FieldActionInfo actionInfo = session_->protocolFieldAction(modelIdxVar);
                        QVERIFY(actionInfo.isValid());
                        QCOMPARE(actionInfo.filterExpr, filterExpr);
                        QVERIFY(!actionInfo.label.isEmpty());
                        const FieldHighlightRange hl = session_->protocolFieldHighlight(modelIdxVar);
                        QCOMPARE(hl.fieldStart, start);
                        QCOMPARE(hl.fieldLength, length);
                        QCOMPARE(hl.dataSourceIndex, dsIdx);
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

        // Stale QPersistentModelIndex captured before close() must return invalid safely (no UAF).
        QVERIFY(savedPersistentIndex.isValid());
        QVERIFY(!session_->protocolFieldAction(savedPersistentIndex).isValid());
        QCOMPARE(session_->protocolFieldHighlight(savedPersistentIndex).fieldStart, -1);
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

        // Valid filter narrows rows and clearFilter restores all 4;
        // totalBytes tracks true total captured bytes regardless of active display filter.
        const qint64 unfilteredBytes = session_->telemetry()->totalBytes();
        QVERIFY(unfilteredBytes > 0);
        QVERIFY(session_->applyFilter(QStringLiteral("frame.number == 3")));
        QCOMPARE(session_->visibleCount(), 1);
        QCOMPARE(session_->selectedFrame(), 3);
        QCOMPARE(session_->telemetry()->totalBytes(), unfilteredBytes);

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

        // Invalid query does not clobber lastQuery or search mode.
        const QString savedQuery = search->lastQuery();
        const auto savedMode = search->mode();
        QVERIFY(!search->findWithOptions(QStringLiteral("not-hex!!"), Ptyshark::FindMode::HexBytes,
                                         Ptyshark::FindScope::PacketBytes, false, true));
        QCOMPARE(search->lastQuery(), savedQuery);
        QCOMPARE(search->mode(), savedMode);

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

        const auto streams = session_->streamDiscovery().availableStreams(session_->capture(), session_->selectedRow(),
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

        // Case-insensitive protocol lookup succeeds; unknown explicit protocol fails cleanly.
        const FollowStreamPayload lowerHttp = session_->followStreamData(
            0, Ptyshark::FollowDirection::Both, Ptyshark::FollowFormat::Ascii, QStringLiteral("http"));
        QVERIFY(lowerHttp.valid);
        QCOMPARE(lowerHttp.proto, QStringLiteral("HTTP"));

        const FollowStreamPayload badProto = session_->followStreamData(
            0, Ptyshark::FollowDirection::Both, Ptyshark::FollowFormat::Ascii, QStringLiteral("NO_SUCH_PROTO"));
        QVERIFY(!badProto.valid);
        QVERIFY(badProto.error.contains(QStringLiteral("Unknown follow protocol")));

        // Paging with tight maxLines reports truncated=true without injecting synthetic banner lines
        const FollowStreamPayload paged = session_->followStreamData(
            0, Ptyshark::FollowDirection::Both, Ptyshark::FollowFormat::Ascii, QStringLiteral("TCP"), 2);
        QVERIFY(paged.valid);
        QVERIFY(paged.truncated);
        QCOMPARE(paged.maxLines, 2);
        QCOMPARE(paged.lines.size(), 2);
        QVERIFY(!paged.lines.last().text.contains(QStringLiteral("Stream truncated")));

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

        // toggleSortOrder() from unsorted flips straight to descending in a single sort pass.
        QSignalSpy sortSpy(session_.get(), &CaptureSession::sortChanged);
        session_->toggleSortOrder();
        QCOMPARE(sortSpy.size(), 1);
        QCOMPARE(session_->sortColumn(), 0);
        QCOMPARE(session_->sortOrder(), static_cast<int>(Qt::DescendingOrder));
        session_->resetSort();
        QCOMPARE(session_->sortColumn(), -1);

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

        // resetSort() immediately restores baseline gui_packet_list_cached_rows_max.
        session_->resetSort();
        QCOMPARE(session_->sortColumn(), -1);
        QCOMPARE(prefs.gui_packet_list_cached_rows_max, 1u);

        session_->sortByColumn(infoCol);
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

    void testNonDestructiveOpenAndStaleMarksAndMultilineReport()
    {
        // Multi-line report messages collapse onto one clean status line.
        session_->report(QStringLiteral("Capture failed\r\n  \nHint: grant CAP_NET_RAW\n"));
        QCOMPARE(session_->status(), QStringLiteral("Capture failed — Hint: grant CAP_NET_RAW"));

        QVERIFY(session_->open(capturePath(QStringLiteral("dhcp.pcap"))));
        session_->selectRow(0);
        QVERIFY(session_->toggleMarkSelected());
        QCOMPARE(session_->markedCount(), 1);
        QVERIFY(session_->applyFilter(QStringLiteral("frame.number <= 2")));
        QCOMPARE(session_->totalCount(), 4);
        QCOMPARE(session_->visibleCount(), 2);

        const QString origName = session_->filename();
        const QString origFilter = session_->filter();

        // Failing open on missing path leaves current session intact.
        QVERIFY(!session_->open(QStringLiteral("/nonexistent/ptyshark-does-not-exist.pcapng")));
        QCOMPARE(session_->filename(), origName);
        QCOMPARE(session_->totalCount(), 4);
        QCOMPARE(session_->visibleCount(), 2);
        QCOMPARE(session_->filter(), origFilter);
        QCOMPARE(session_->markedCount(), 1);

        // Failing open on invalid (non-capture) file leaves current session intact.
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString badFile = dir.filePath(QStringLiteral("not-a-capture.txt"));
        QFile f(badFile);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("definitely not a pcap file\n");
        f.close();
        QVERIFY(!session_->open(badFile));
        QCOMPARE(session_->filename(), origName);
        QCOMPARE(session_->totalCount(), 4);
        QCOMPARE(session_->visibleCount(), 2);
        QCOMPARE(session_->filter(), origFilter);
        QCOMPARE(session_->markedCount(), 1);

        // Closing explicitly clears marked/ignored counters.
        session_->close();
        QCOMPARE(session_->markedCount(), 0);
        QCOMPARE(session_->ignoredCount(), 0);
    }

    void testHttp2SubStreamFollow()
    {
        const QString cap = capturePath(QStringLiteral("http2_follow_multistream.pcapng"));
        if (!QFileInfo::exists(cap)) {
            QSKIP("http2_follow_multistream.pcapng not present in Wireshark test captures");
        }
        QVERIFY(session_->open(cap));

        // Find two packets with distinct HTTP/2 sub-stream IDs on the same connection.
        int firstSub = -1;
        int secondSub = -1;
        int firstRow = -1;
        int secondRow = -1;
        unsigned connId = 0;
        for (int r = 0; r < session_->visibleCount(); ++r) {
            session_->selectRow(r);
            const auto streams = session_->streamDiscovery().availableStreams(
                session_->capture(), session_->selectedRow(), session_->visibleCount());
            for (const auto &s : streams) {
                if (s.protocol.compare(QStringLiteral("HTTP2"), Qt::CaseInsensitive) == 0 ||
                    s.protocol.compare(QStringLiteral("HTTP/2"), Qt::CaseInsensitive) == 0) {
                    QVERIFY(s.hasSubStream);
                    if (firstSub < 0) {
                        firstSub = static_cast<int>(s.subStreamId);
                        firstRow = r;
                        connId = s.streamId;
                    } else if (s.streamId == connId && static_cast<int>(s.subStreamId) != firstSub) {
                        secondSub = static_cast<int>(s.subStreamId);
                        secondRow = r;
                        break;
                    }
                }
            }
            if (secondSub >= 0) {
                break;
            }
        }
        QVERIFY2(firstSub >= 0 && secondSub >= 0, "Expected at least two distinct HTTP/2 sub-streams");

        session_->selectRow(firstRow);
        const FollowStreamPayload p1 = session_->followStreamData(
            -1, Ptyshark::FollowDirection::Both, Ptyshark::FollowFormat::Ascii, QStringLiteral("HTTP2"));
        QVERIFY(p1.valid);
        QVERIFY(p1.hasSubStream);
        QCOMPARE(p1.subStreamId, firstSub);
        QVERIFY(p1.canPrevSubStream || p1.canNextSubStream);

        session_->selectRow(secondRow);
        const FollowStreamPayload p2 = session_->followStreamData(
            -1, Ptyshark::FollowDirection::Both, Ptyshark::FollowFormat::Ascii, QStringLiteral("HTTP2"));
        QVERIFY(p2.valid);
        QVERIFY(p2.hasSubStream);
        QCOMPARE(p2.subStreamId, secondSub);
        QVERIFY(p1.filter != p2.filter || p1.lines != p2.lines);

        // Explicit sub-stream stepping returns the neighboring sub-stream payload.
        if (p1.canNextSubStream) {
            const FollowStreamPayload pNext = session_->followStreamData(
                static_cast<int>(connId), Ptyshark::FollowDirection::Both, Ptyshark::FollowFormat::Ascii,
                QStringLiteral("HTTP2"), FollowProtocol::kDefaultPreviewLines, p1.nextSubStreamId);
            QVERIFY(pNext.valid);
            QCOMPARE(pNext.subStreamId, p1.nextSubStreamId);
            QVERIFY(pNext.canPrevSubStream);
        }

        // Export filename includes sub-stream ID.
        FollowStreamModel tmpModel;
        tmpModel.applyPayload(p1);
        QCOMPARE(tmpModel.defaultExportFilename(), QStringLiteral("%1-stream-%2-%3.txt")
                                                       .arg(p1.proto.toLower().replace('/', '-'))
                                                       .arg(p1.streamId)
                                                       .arg(p1.subStreamId));

        session_->close();
    }

    void testSortedFindPacket()
    {
        QVERIFY(session_->open(capturePath(QStringLiteral("dhcp.pcap"))));
        auto *search = session_->search();

        // Sort by No. descending -> rows are frames [4, 3, 2, 1].
        session_->sortByColumn(0);
        session_->sortByColumn(0);
        QCOMPARE(session_->sortOrder(), static_cast<int>(Qt::DescendingOrder));
        session_->selectRow(0);
        QCOMPARE(session_->selectedFrame(), 4);

        // HexBytes (DHCP magic cookie 63 82 53 63) walks visible descending order: 4 -> 3 -> 2.
        QVERIFY(search->findWithOptions(QStringLiteral("63 82 53 63"), Ptyshark::FindMode::HexBytes,
                                        Ptyshark::FindScope::PacketBytes, false, true));
        QCOMPARE(session_->selectedFrame(), 3);
        QVERIFY(search->findNext());
        QCOMPARE(session_->selectedFrame(), 2);
        QVERIFY(search->findPrevious());
        QCOMPARE(session_->selectedFrame(), 3);

        // DisplayFilter respects descending order: from frame 4, finds 2 before 1.
        session_->selectRow(0);
        QVERIFY(search->findWithOptions(QStringLiteral("frame.number <= 2"), Ptyshark::FindMode::DisplayFilter,
                                        Ptyshark::FindScope::PacketDetails, false, true));
        QCOMPARE(session_->selectedFrame(), 2);
        QVERIFY(search->findNext());
        QCOMPARE(session_->selectedFrame(), 1);

        // String in PacketList respects descending order.
        session_->selectRow(0);
        QVERIFY(search->findWithOptions(QStringLiteral("DHCP"), Ptyshark::FindMode::String,
                                        Ptyshark::FindScope::PacketList, false, true));
        QCOMPARE(session_->selectedFrame(), 3);
        QVERIFY(search->findPrevious());
        QCOMPARE(session_->selectedFrame(), 4);

        // String in PacketDetails respects descending order and highlights matched field.
        QSignalSpy matchSpy(session_.get(), &CaptureSession::matchedFieldRequested);
        session_->selectRow(0);
        QVERIFY(search->findWithOptions(QStringLiteral("request"), Ptyshark::FindMode::String,
                                        Ptyshark::FindScope::PacketDetails, false, true));
        QCOMPARE(session_->selectedFrame(), 3);
        QVERIFY(matchSpy.size() >= 1);

        // String in PacketBytes respects descending order (http-brotli.pcapng has "HTTP" in frames #4 and #6).
        QVERIFY(session_->open(capturePath(QStringLiteral("http-brotli.pcapng"))));
        session_->sortByColumn(0);
        session_->sortByColumn(0);
        QCOMPARE(session_->sortOrder(), static_cast<int>(Qt::DescendingOrder));
        session_->selectRow(0);
        QVERIFY(search->findWithOptions(QStringLiteral("http"), Ptyshark::FindMode::String,
                                        Ptyshark::FindScope::PacketBytes, false, true));
        const int firstByteHitFrame = session_->selectedFrame();
        QCOMPARE(firstByteHitFrame, 6);
        QVERIFY(session_->packetBytes()->selectedByte() >= 0);
        QVERIFY(search->findNext());
        const int secondByteHitFrame = session_->selectedFrame();
        QCOMPARE(secondByteHitFrame, 4);
        QVERIFY(secondByteHitFrame < firstByteHitFrame);
        QVERIFY(session_->packetBytes()->selectedByte() >= 0);

        session_->resetSort();
        session_->close();
    }

    void testEphemeralTlsKeylogFollowWorkerAndDsbSave()
    {
        const QString cap = capturePath(QStringLiteral("http2-data-reassembly.pcap"));
        const QString keysSrc = keyPath(QStringLiteral("http2-data-reassembly.keys"));
        if (!QFileInfo::exists(cap) || !QFileInfo::exists(keysSrc)) {
            QSKIP("http2-data-reassembly capture or keys not present in Wireshark test suite");
        }

        const auto restoreKeylog = qScopeGuard([this] {
            app_->restoreDefaultTlsKeylog();
            session_->close();
        });

        // 1. Without a keylog, HTTP/2 inside TLS cannot be decrypted.
        app_->restoreDefaultTlsKeylog();
        QVERIFY(session_->open(cap));
        QVERIFY(session_->applyFilter(QStringLiteral("http2")));
        QCOMPARE(session_->visibleCount(), 0);
        QCOMPARE(session_->tlsSecretCount(), 0);
        QVERIFY(!session_->hasTlsSecrets());
        session_->close();

        // 2. Apply an ephemeral keylog via AppContext (in-memory preference only).
        TlsKeylogSession keylog;
        QString keyErr;
        QVERIFY2(keylog.start(keyErr), qPrintable(keyErr));
        {
            QFile src(keysSrc);
            QVERIFY(src.open(QIODevice::ReadOnly));
            const QByteArray keyBytes = src.readAll();
            QVERIFY(!keyBytes.isEmpty());
            QFile dst(keylog.filePath());
            QVERIFY(dst.open(QIODevice::WriteOnly | QIODevice::Truncate));
            QCOMPARE(dst.write(keyBytes + "\n"), keyBytes.size() + 1);
            dst.close();
        }
        keylog.refresh();
        QVERIFY(keylog.keyCount() >= 1);

        QVERIFY2(app_->applySessionTlsKeylog(keylog.filePath(), keyErr), qPrintable(keyErr));
        QCOMPARE(app_->activeTlsKeylogPath(), keylog.filePath());

        QVERIFY(session_->open(cap));
        QVERIFY(session_->applyFilter(QStringLiteral("http2")));
        const int decryptedHttp2Count = session_->visibleCount();
        QVERIFY2(decryptedHttp2Count > 0, "Expected decrypted HTTP/2 frames with ephemeral tls.keylog_file");
        QVERIFY(session_->tlsSecretCount() > 0);
        QVERIFY(session_->hasTlsSecrets());

        // 3. Out-of-process --follow-worker receives tlsKeylog over stdin JSON init
        //    and returns decrypted TLS/HTTP2 stream output.
        session_->selectRow(0);
        FollowStreamModel *followModel = session_->followStream();
#ifdef _WIN32
        const QString workerBin = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("ptyshark.exe"));
#else
        const QString workerBin = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("ptyshark"));
#endif
        QVERIFY2(QFileInfo::exists(workerBin), qPrintable(workerBin));
        followModel->setWorkerExecutable(workerBin);
        QSignalSpy streamSpy(followModel, &FollowStreamModel::streamUpdated);
        followModel->openForCurrentPacket();
        QTRY_VERIFY_WITH_TIMEOUT(streamSpy.size() >= 1 && !followModel->loading(), 10000);
        QVERIFY2(followModel->valid(), qPrintable(followModel->errorMessage()));
        QVERIFY(followModel->totalBytes() > 0);
        followModel->close();

        // 4. Embedding TLS DSB into .pcap must be rejected with a clear error.
        QTemporaryDir outDir;
        QVERIFY(outDir.isValid());
        const QString badPcapPath = outDir.filePath(QStringLiteral("bad-dsb.pcap"));
        const SaveCaptureResult badRes =
            session_->saveCapture(badPcapPath, Ptyshark::SaveScope::AllPackets, true, true);
        QVERIFY(!badRes.ok);
        QVERIFY(badRes.error.contains(QStringLiteral(".pcapng")));

        // 5. Export Displayed (tls filter preserves handshake + encrypted HTTP/2 records) with DSB
        //    into .pcapng, then save All with DSB into .pcapng.
        QVERIFY(session_->applyFilter(QStringLiteral("tls")));
        QVERIFY(session_->visibleCount() > 0);
        const QString displayedDsbPath = outDir.filePath(QStringLiteral("displayed-dsb.pcapng"));
        const SaveCaptureResult dispRes =
            session_->saveCapture(displayedDsbPath, Ptyshark::SaveScope::DisplayedPackets, true, true);
        QVERIFY2(dispRes.ok, qPrintable(dispRes.error));
        QVERIFY(dispRes.message.contains(QStringLiteral("TLS DSB")));

        const QString allDsbPath = outDir.filePath(QStringLiteral("all-dsb.pcapng"));
        const SaveCaptureResult allRes = session_->saveCapture(allDsbPath, Ptyshark::SaveScope::AllPackets, true, true);
        QVERIFY2(allRes.ok, qPrintable(allRes.error));
        QVERIFY(allRes.message.contains(QStringLiteral("TLS DSB")));

        // 6. Remove the ephemeral keylog file and clear tls.keylog_file pref;
        //    reopening both DSB-embedded .pcapng files must STILL decrypt HTTP/2!
        session_->close();
        app_->restoreDefaultTlsKeylog();
        keylog.cleanup();
        QVERIFY(!QFileInfo::exists(keylog.filePath()));

        QVERIFY(session_->open(allDsbPath));
        QVERIFY(session_->applyFilter(QStringLiteral("http2")));
        QCOMPARE(session_->visibleCount(), decryptedHttp2Count);
        session_->close();

        QVERIFY(session_->open(displayedDsbPath));
        QVERIFY(session_->applyFilter(QStringLiteral("http2")));
        QVERIFY2(session_->visibleCount() > 0, "Expected displayed DSB export to remain self-decrypting");
        session_->close();
    }

    void testTlsStreamCorrelatorMatchesClientRandomDespitePidFilter()
    {
        const QString cap = capturePath(QStringLiteral("http2-data-reassembly.pcap"));
        const QString keysSrc = keyPath(QStringLiteral("http2-data-reassembly.keys"));
        if (!QFileInfo::exists(cap) || !QFileInfo::exists(keysSrc)) {
            QSKIP("http2-data-reassembly capture or keys not present in Wireshark test suite");
        }

        TlsKeylogSession keylog;
        QString keyErr;
        QVERIFY2(keylog.start(keyErr), qPrintable(keyErr));
        {
            QFile src(keysSrc);
            QVERIFY(src.open(QIODevice::ReadOnly));
            QFile dst(keylog.filePath());
            QVERIFY(dst.open(QIODevice::WriteOnly | QIODevice::Truncate));
            const QByteArray bytes = src.readAll();
            QCOMPARE(dst.write(bytes + "\n"), bytes.size() + 1);
            dst.close();
        }
        keylog.refresh();
        const QStringList randoms = keylog.clientRandoms();
        QVERIFY(!randoms.isEmpty());

        TlsStreamCorrelator *correlator = session_->tlsStreamCorrelator();
        QVERIFY(correlator != nullptr);
        const auto cleanup = qScopeGuard([this, correlator, &keylog] {
            correlator->setEnabled(false);
            correlator->reset();
            app_->restoreDefaultTlsKeylog();
            session_->close();
            keylog.cleanup();
        });

        QVERIFY(correlator->setEnabled(true));

        // Case A: Packets arrive BEFORE SSLKEYLOGFILE randoms are polled (race where ClientHello
        // is dissected first). Correlator observes the handshake random, then matches immediately
        // once setTargetClientRandoms() delivers the keylog entry.
        correlator->reset();
        correlator->setTargetClientRandoms({});
        QVERIFY(session_->open(cap));
        QVERIFY(correlator->observedRandomCount() >= 1);
        QVERIFY(correlator->matchedTcpStreams().isEmpty());

        QSignalSpy matchSpy(correlator, &TlsStreamCorrelator::matchedStreamsChanged);
        correlator->setTargetClientRandoms(randoms);
        QTRY_VERIFY(matchSpy.size() >= 1);
        QCOMPARE(correlator->matchedTcpStreams(), QVector<quint32>({0}));
        QVERIFY(correlator->matchedUdpStreams().isEmpty());
        session_->close();

        // Case B: An unmatched PID filter hides all packets (simulating dumpcap missing a short-lived
        // socket in /proc). The frame tap must STILL observe ClientHello and correlate tcp.stream 0,
        // restoring the full decrypted TLS/HTTP2 stream when folded into the PID filter.
        QVERIFY2(app_->applySessionTlsKeylog(keylog.filePath(), keyErr), qPrintable(keyErr));
        correlator->reset();
        correlator->setTargetClientRandoms(randoms);
        matchSpy.clear();

        const QString pidOnlyFilter = RunSessionController::buildProcessFilterClause(99999999);
        QVERIFY(session_->applyFilter(pidOnlyFilter));
        QVERIFY(session_->open(cap));
        QVERIFY(session_->totalCount() > 0);
        QCOMPARE(session_->visibleCount(), 0);
        QTRY_VERIFY(matchSpy.size() >= 1);
        QCOMPARE(correlator->matchedTcpStreams(), QVector<quint32>({0}));

        const QString correlatedFilter = RunSessionController::buildProcessFilterClause(
            {99999999}, correlator->matchedTcpStreams(), correlator->matchedUdpStreams());
        QVERIFY(session_->applyFilter(correlatedFilter));
        QVERIFY2(session_->visibleCount() > 0, "Correlated tcp.stream clause should reveal all TLS stream packets");
        QCOMPARE(session_->visibleCount(), session_->totalCount());
    }
};

QTEST_MAIN(TstPtysharkIntegration)
#include "tst_ptyshark_integration.moc"
