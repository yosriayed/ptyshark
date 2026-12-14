// SPDX-License-Identifier: GPL-2.0-or-later
#include <config.h>

#include <QAbstractItemModelTester>
#include <QCoreApplication>
#include <QDir>
#include <QModelIndex>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QtTest>
#include <memory>

#include "core/capture_controller.h"

#ifndef WSTUI_TEST_CAPTURES_DIR
#error "WSTUI_TEST_CAPTURES_DIR must be defined for tst_wstui_integration"
#endif

namespace
{

QString capturePath(const QString &name)
{
    return QDir(QStringLiteral(WSTUI_TEST_CAPTURES_DIR)).filePath(name);
}

} // namespace

class TstWstuiIntegration : public QObject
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
        QVERIFY2(controller_->initialize(exe.constData(), Wstui::InterfaceDiscovery::Disabled),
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

    void testProtoTreeModelMultiTvbFiltering()
    {
        QVERIFY2(controller_->open(capturePath(QStringLiteral("http-brotli.pcapng"))),
                 qPrintable(controller_->status()));
        QAbstractItemModelTester treeTester(controller_->protocol(),
                                            QAbstractItemModelTester::FailureReportingMode::Fatal);

        // Find the HTTP response packet with Brotli-decompressed body (has secondary tvb).
        bool foundPrimaryField = false;
        bool foundSecondaryFilteredField = false;
        const int fieldStartRole = static_cast<int>(TuiProtoTreeModel::ProtoTreeRole::FieldStart);
        const int fieldLengthRole = static_cast<int>(TuiProtoTreeModel::ProtoTreeRole::FieldLength);

        for (int row = 0; row < controller_->visibleCount(); ++row) {
            controller_->selectRow(row);
            auto *tree = controller_->protocol();
            QVector<QModelIndex> stack;
            for (int r = 0; r < tree->rowCount(); ++r) {
                stack.push_back(tree->index(r, 0));
            }
            while (!stack.isEmpty()) {
                const QModelIndex idx = stack.takeLast();
                const int start = tree->data(idx, fieldStartRole).toInt();
                const int length = tree->data(idx, fieldLengthRole).toInt();
                const QString label = tree->data(idx, Qt::DisplayRole).toString();
                if (start >= 0 && length > 0) {
                    foundPrimaryField = true;
                }
                if (label.contains(QStringLiteral("Line-based text data")) ||
                    label.contains(QStringLiteral("Content-encoded entity body"))) {
                    if (start == -1 && length == 0) {
                        foundSecondaryFilteredField = true;
                    }
                }
                for (int c = 0; c < tree->rowCount(idx); ++c) {
                    stack.push_back(tree->index(c, 0, idx));
                }
            }
        }
        QVERIFY(foundPrimaryField);
        QVERIFY2(foundSecondaryFilteredField,
                 "Expected Brotli-decompressed secondary-tvb fields to return (-1, 0) instead of primary offsets");
        controller_->close();
    }

    void testColorizerModesAndCache()
    {
        QVERIFY(controller_->open(capturePath(QStringLiteral("http.pcap"))));
        auto *model = controller_->packets();
        auto *settings = controller_->settings();

        // Auto mode follows the active UI theme: Dark on WS Dark, Classic on WS Light, ANSI on Terminal.
        settings->setTheme(Wstui::ThemeId::WiresharkDark);
        settings->applyCliColorMode(Wstui::ColorMode::Auto);
        QCOMPARE(model->data(model->index(0, 0), Qt::BackgroundRole).toString(), QStringLiteral("#2b3f20"));
        QCOMPARE(model->data(model->index(0, 0), Qt::ForegroundRole).toString(), QStringLiteral("#cff3a5"));

        settings->setTheme(Wstui::ThemeId::WiresharkLight);
        QCOMPARE(model->data(model->index(0, 0), Qt::BackgroundRole).toString(), QStringLiteral("#e4ffc7"));
        QCOMPARE(model->data(model->index(0, 0), Qt::ForegroundRole).toString(), QStringLiteral("#12272e"));

        settings->setTheme(Wstui::ThemeId::Terminal);
        QVERIFY(!model->data(model->index(0, 0), Qt::BackgroundRole).isValid());
        QCOMPARE(model->data(model->index(0, 0), Qt::ForegroundRole).toString(), QStringLiteral("ansi:green"));

        // Text mode adapts to Terminal (ansi:*) and WS Light (dark readable foreground) vs WS Dark (pastel).
        settings->applyCliColorMode(Wstui::ColorMode::Text);
        QVERIFY(!model->data(model->index(0, 0), Qt::BackgroundRole).isValid());
        QCOMPARE(model->data(model->index(0, 0), Qt::ForegroundRole).toString(), QStringLiteral("ansi:green"));

        settings->setTheme(Wstui::ThemeId::WiresharkLight);
        QVERIFY(!model->data(model->index(0, 0), Qt::BackgroundRole).isValid());
        QVERIFY(model->data(model->index(0, 0), Qt::ForegroundRole).toString() != QStringLiteral("#cff3a5"));

        settings->setTheme(Wstui::ThemeId::WiresharkDark);
        QVERIFY(!model->data(model->index(0, 0), Qt::BackgroundRole).isValid());
        QCOMPARE(model->data(model->index(0, 0), Qt::ForegroundRole).toString(), QStringLiteral("#cff3a5"));

        // Explicit Dark / Classic / Off overrides
        settings->applyCliColorMode(Wstui::ColorMode::Dark);
        const QString darkBg1 = model->data(model->index(0, 0), Qt::BackgroundRole).toString();
        const QString darkBg2 = model->data(model->index(0, 0), Qt::BackgroundRole).toString();
        QCOMPARE(darkBg1, QStringLiteral("#2b3f20"));
        QCOMPARE(darkBg2, darkBg1); // Cache hit matches

        settings->applyCliColorMode(Wstui::ColorMode::Classic);
        QCOMPARE(model->data(model->index(0, 0), Qt::BackgroundRole).toString(), QStringLiteral("#e4ffc7"));

        settings->applyCliColorMode(Wstui::ColorMode::Off);
        QVERIFY(!model->data(model->index(0, 0), Qt::BackgroundRole).isValid());
        QVERIFY(!model->data(model->index(0, 0), Qt::ForegroundRole).isValid());

        settings->applyCliColorMode(Wstui::ColorMode::Auto);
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
};

QTEST_MAIN(TstWstuiIntegration)
#include "tst_wstui_integration.moc"
