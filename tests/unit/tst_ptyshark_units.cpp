// SPDX-License-Identifier: GPL-2.0-or-later
#include <config.h>

#include <QAbstractItemModelTester>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QtTest>

#include <QmlTui/Core/Primitives/Color.h>
#include <QmlTui/Core/Primitives/TerminalCapabilities.h>
#include <QmlTui/Core/Primitives/TextGridBuffer.h>

#include "app/app_context.h"
#include "app/cli_options.h"
#include "app/version_info.h"
#include "core/packet_list_layout.h"
#include "core/path_utils.h"
#include "core/ptyshark_types.h"
#include "core/terminal_color_util.h"
#include "models/file_browser_model.h"
#include "models/follow_stream_model.h"
#include "models/packet_bytes_controller.h"
#include "models/tui_packet_colorizer.h"
#include "services/live_capture_controller.h"
#include "services/packet_search_controller.h"
#include "services/run_session_controller.h"
#include "services/settings_store.h"
#include "services/tls_keylog_session.h"
#include "services/traffic_telemetry.h"
#include "views/activity_sparkline.h"
#include "views/dim_scrim.h"
#include "views/packet_bytes_view.h"
#include "ptyshark_version.h"

#include <epan/epan.h>
#include <wsutil/version_info.h>

namespace
{

// Expose protected Item::paint() for direct unit testing of cell output.
class TestablePacketBytesView : public PacketBytesView
{
public:
    using PacketBytesView::PacketBytesView;
    void renderInto(qmltui::TextGridBuffer &buf, int x, int y, const qmltui::ClipRect &clip) const
    {
        paint(buf, x, y, clip);
    }
};

class TestableActivitySparkline : public ActivitySparkline
{
public:
    using ActivitySparkline::ActivitySparkline;
    void renderInto(qmltui::TextGridBuffer &buf, int x, int y, const qmltui::ClipRect &clip) const
    {
        paint(buf, x, y, clip);
    }
};

class TestableDimScrim : public DimScrim
{
public:
    using DimScrim::DimScrim;
    void renderInto(qmltui::TextGridBuffer &buf, int x, int y, const qmltui::ClipRect &clip) const
    {
        paint(buf, x, y, clip);
    }
};

QString rowText(const qmltui::TextGridBuffer &buf, int y)
{
    QString out;
    out.reserve(buf.width());
    for (int x = 0; x < buf.width(); ++x) {
        const auto ch = buf.cellAt(x, y).character();
        out.append(ch.isEmpty() ? QStringLiteral(" ")
                                : QString::fromUtf8(ch.data(), static_cast<qsizetype>(ch.size())));
    }
    return out;
}

} // namespace

class TstPtysharkUnits : public QObject
{
    Q_OBJECT

private slots:
    void testEnumRoundTrips()
    {
        QCOMPARE(Ptyshark::themeFromKey(QStringLiteral("ws-dark")), Ptyshark::ThemeId::WiresharkDark);
        QCOMPARE(Ptyshark::themeFromKey(QStringLiteral("ws-light")), Ptyshark::ThemeId::WiresharkLight);
        QCOMPARE(Ptyshark::themeFromKey(QStringLiteral("terminal")), Ptyshark::ThemeId::Terminal);
        QVERIFY(!Ptyshark::themeFromKey(QStringLiteral("dracula")).has_value());

        QCOMPARE(Ptyshark::colorModeFromKey(QStringLiteral("auto")), Ptyshark::ColorMode::Auto);
        QCOMPARE(Ptyshark::colorModeFromKey(QStringLiteral("dark")), Ptyshark::ColorMode::Dark);
        QCOMPARE(Ptyshark::colorModeFromKey(QStringLiteral("TEXT")), Ptyshark::ColorMode::Text);
        QCOMPARE(Ptyshark::colorModeFromKey(QStringLiteral("classic")), Ptyshark::ColorMode::Classic);
        QCOMPARE(Ptyshark::colorModeFromKey(QStringLiteral("off")), Ptyshark::ColorMode::Off);
        QVERIFY(!Ptyshark::colorModeFromKey(QStringLiteral("neon")).has_value());
        QVERIFY(!Ptyshark::colorModeFromInt(-1).has_value());
        QVERIFY(!Ptyshark::colorModeFromInt(99).has_value());

        const QStringList modeKeys = Ptyshark::colorModeKeys();
        QCOMPARE(modeKeys.size(), Ptyshark::kColorModeCount);
        for (int i = 0; i < Ptyshark::kColorModeCount; ++i) {
            QCOMPARE(Ptyshark::colorModeFromKey(modeKeys.at(i)), static_cast<Ptyshark::ColorMode>(i));
        }

        QCOMPARE(Ptyshark::layoutPresetFromKey(QStringLiteral("auto")), Ptyshark::LayoutPreset::Auto);
        QCOMPARE(Ptyshark::layoutPresetFromKey(QStringLiteral("stacked")), Ptyshark::LayoutPreset::Stacked);
        QCOMPARE(Ptyshark::layoutPresetFromKey(QStringLiteral("columns")), Ptyshark::LayoutPreset::Columns);
        QCOMPARE(Ptyshark::layoutPresetFromKey(QStringLiteral("tabbed")), Ptyshark::LayoutPreset::Tabbed);
        QCOMPARE(Ptyshark::layoutPresetFromKey(QStringLiteral("custom")), Ptyshark::LayoutPreset::Custom);
        QVERIFY(!Ptyshark::layoutPresetFromKey(QStringLiteral("unknown")).has_value());

        QVERIFY(Ptyshark::followDirectionFromInt(0).has_value());
        QVERIFY(Ptyshark::followDirectionFromInt(2).has_value());
        QVERIFY(!Ptyshark::followDirectionFromInt(3).has_value());
        QVERIFY(Ptyshark::followFormatFromInt(0).has_value());
        QVERIFY(Ptyshark::followFormatFromInt(1).has_value());
        QVERIFY(!Ptyshark::followFormatFromInt(2).has_value());
        QVERIFY(Ptyshark::themeFromInt(0).has_value());
        QVERIFY(!Ptyshark::themeFromInt(Ptyshark::kThemeCount).has_value());
        QVERIFY(Ptyshark::layoutPresetFromInt(0).has_value());
        QVERIFY(!Ptyshark::layoutPresetFromInt(Ptyshark::kLayoutPresetCount).has_value());
        QVERIFY(Ptyshark::findModeFromInt(0).has_value());
        QVERIFY(!Ptyshark::findModeFromInt(Ptyshark::kFindModeCount).has_value());
        QVERIFY(Ptyshark::findScopeFromInt(0).has_value());
        QVERIFY(!Ptyshark::findScopeFromInt(Ptyshark::kFindScopeCount).has_value());
    }

    void testPacketBytesLayout()
    {
        QCOMPARE(PacketBytesLayout::rowCountForBytes(0), 0);
        QCOMPARE(PacketBytesLayout::rowCountForBytes(1), 1);
        QCOMPARE(PacketBytesLayout::rowCountForBytes(16), 1);
        QCOMPARE(PacketBytesLayout::rowCountForBytes(17), 2);
        QCOMPARE(PacketBytesLayout::headerText(69), QStringLiteral("Hex / ASCII"));
        QVERIFY(PacketBytesLayout::headerText(70).startsWith(QStringLiteral("Offset  00 01")));

        // Hex columns: 8..55 (3 cols per byte)
        QCOMPARE(PacketBytesLayout::byteOffsetAt(7, 0, 32), -1);
        QCOMPARE(PacketBytesLayout::byteOffsetAt(8, 0, 32), 0);
        QCOMPARE(PacketBytesLayout::byteOffsetAt(10, 0, 32), 0);
        QCOMPARE(PacketBytesLayout::byteOffsetAt(11, 0, 32), 1);
        QCOMPARE(PacketBytesLayout::byteOffsetAt(55, 0, 32), 15);
        QCOMPARE(PacketBytesLayout::byteOffsetAt(56, 0, 32), -1); // separator column
        // ASCII columns: 57..72
        QCOMPARE(PacketBytesLayout::byteOffsetAt(57, 0, 32), 0);
        QCOMPARE(PacketBytesLayout::byteOffsetAt(72, 0, 32), 15);
        QCOMPARE(PacketBytesLayout::byteOffsetAt(73, 0, 32), -1);
        // Second row, overflow protection, and out-of-range
        QCOMPARE(PacketBytesLayout::byteOffsetAt(8, 1, 32), 16);
        QCOMPARE(PacketBytesLayout::byteOffsetAt(8, 2, 32), -1);
        QCOMPARE(PacketBytesLayout::byteOffsetAt(8, -1, 32), -1);
        QCOMPARE(PacketBytesLayout::byteOffsetAt(8, (std::numeric_limits<int>::max)() / 4, 32), -1);
        QCOMPARE(PacketBytesLayout::rowCountForBytes((std::numeric_limits<int>::max)()),
                 (((std::numeric_limits<int>::max)() - 1) / 16) + 1);
    }

    void testPacketBytesControllerCoalescing()
    {
        PacketBytesController ctrl;
        QSignalSpy displaySpy(&ctrl, &PacketBytesController::displayChanged);
        QSignalSpy highlightSpy(&ctrl, &PacketBytesController::highlightChanged);
        QSignalSpy byteSpy(&ctrl, &PacketBytesController::selectedByteChanged);

        ctrl.setBytes(QByteArray::fromHex("deadbeef01020304"));
        QCOMPARE(ctrl.byteCount(), 8);
        QCOMPARE(ctrl.rowCount(), 1);
        QCOMPARE(ctrl.selectedBytesHex(), QStringLiteral("de ad be ef 01 02 03 04"));

        displaySpy.clear();
        highlightSpy.clear();
        byteSpy.clear();

        // Atomic selectByteAndField must emit displayChanged exactly ONCE.
        ctrl.selectByteAndField(2, 1, 3);
        QCOMPARE(ctrl.selectedByte(), 2);
        QCOMPARE(ctrl.fieldStart(), 1);
        QCOMPARE(ctrl.fieldLength(), 3);
        QCOMPARE(ctrl.selectedBytesHex(), QStringLiteral("ad be ef"));
        QCOMPARE(displaySpy.size(), 1);
        QCOMPARE(highlightSpy.size(), 1);
        QCOMPARE(byteSpy.size(), 1);

        // Selecting a disjoint field clears selectedByte cleanly.
        ctrl.selectField(4, 2);
        QCOMPARE(ctrl.selectedByte(), -1);
        QCOMPARE(ctrl.selectedBytesHex(), QStringLiteral("01 02"));

        // Oversized wire length (start + length > INT_MAX) must not overflow signed int
        // and must clamp to remaining buffer bytes.
        ctrl.selectByteAndField(5, 4, (std::numeric_limits<int>::max)());
        QCOMPARE(ctrl.selectedByte(), 5);
        QCOMPARE(ctrl.fieldStart(), 4);
        QCOMPARE(ctrl.fieldLength(), 4);
        ctrl.selectField(4, (std::numeric_limits<int>::max)());
        QCOMPARE(ctrl.selectedByte(), 5);
        QCOMPARE(ctrl.fieldLength(), 4);

        // Out-of-bounds field/byte selections normalize cleanly to unset.
        ctrl.selectField(99, 2);
        QCOMPARE(ctrl.fieldStart(), -1);
        QCOMPARE(ctrl.fieldLength(), 0);
        ctrl.selectByte(99);
        QCOMPARE(ctrl.selectedByte(), -1);

        ctrl.clear();
        QCOMPARE(ctrl.byteCount(), 0);
        QCOMPARE(ctrl.fieldStart(), -1);
        QCOMPARE(ctrl.fieldLength(), 0);

        // Setting empty sources when already empty is a no-op (no spurious signals).
        QSignalSpy dsSpy(&ctrl, &PacketBytesController::dataSourcesChanged);
        ctrl.setDataSources({});
        QCOMPARE(dsSpy.size(), 0);
    }

    void testSettingsStoreSchemaV1()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString iniPath = dir.filePath(QStringLiteral("ptyshark.ini"));

        SettingsStore store;
        QCOMPARE(store.defaultTheme(), Ptyshark::kDefaultTheme);
        QCOMPARE(store.defaultColorMode(), Ptyshark::kDefaultColorMode);
        QCOMPARE(store.defaultLayoutPreset(), Ptyshark::kDefaultLayoutPreset);
        QCOMPARE(store.theme(), Ptyshark::kDefaultTheme);
        QCOMPARE(store.colorMode(), Ptyshark::kDefaultColorMode);
        store.setSettingsPathOverride(iniPath);
        // CLI color-mode override updates in-memory state without persisting even
        // when another setting is modified and flushed.
        store.applyCliColorMode(Ptyshark::ColorMode::Off);
        QCOMPARE(store.colorMode(), Ptyshark::ColorMode::Off);
        store.flush();
        QVERIFY(!QFile::exists(iniPath));

        store.setTheme(Ptyshark::ThemeId::WiresharkLight);
        store.flush();
        {
            SettingsStore verifyCli;
            verifyCli.setSettingsPathOverride(iniPath);
            verifyCli.load();
            QCOMPARE(verifyCli.theme(), Ptyshark::ThemeId::WiresharkLight);
            QCOMPARE(verifyCli.colorMode(), Ptyshark::kDefaultColorMode);
        }

        // Explicit user color-mode change clears CLI override and persists.
        store.setColorMode(Ptyshark::ColorMode::Text);
        store.setLayoutPreset(Ptyshark::LayoutPreset::Tabbed);
        store.setLayout(QStringLiteral("{\"version\":1}"));
        store.flush();

        // Reload into a fresh store
        SettingsStore store2;
        store2.setSettingsPathOverride(iniPath);
        store2.load();
        QCOMPARE(store2.theme(), Ptyshark::ThemeId::WiresharkLight);
        QCOMPARE(store2.colorMode(), Ptyshark::ColorMode::Text);
        QCOMPARE(store2.layoutPreset(), Ptyshark::LayoutPreset::Tabbed);
        QCOMPARE(store2.layout(), QStringLiteral("{\"version\":1}"));

        // Reset appearance restores kDefaultTheme and kDefaultColorMode
        store2.resetAppearance();
        QCOMPARE(store2.theme(), Ptyshark::kDefaultTheme);
        QCOMPARE(store2.colorMode(), Ptyshark::kDefaultColorMode);

        // Reset layout clears layout and persists Auto
        store2.resetLayout();
        QCOMPARE(store2.layoutPreset(), Ptyshark::kDefaultLayoutPreset);
        QVERIFY(store2.layout().isEmpty());

        // Malformed Base64 layout is ignored safely
        QFile badFile(iniPath);
        if (!badFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            QFAIL("Failed to open temporary settings file for malformed Base64 test");
        }
        badFile.write("[General]\nschema_version=1\ntheme=ws-dark\ncolor_mode=classic\nlayout_b64=***not-b64***\n");
        badFile.close();

        SettingsStore store3;
        store3.setSettingsPathOverride(iniPath);
        store3.load();
        QCOMPARE(store3.theme(), Ptyshark::ThemeId::WiresharkDark);
        QCOMPARE(store3.colorMode(), Ptyshark::ColorMode::Classic);
        QVERIFY(store3.layout().isEmpty());

        // Unsupported schema_version is ignored AND blocks overwriting the newer file on flush.
        if (!badFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            QFAIL("Failed to open temporary settings file for schema version test");
        }
        const QByteArray futureIni = "[General]\nschema_version=42\ntheme=ws-dark\ncolor_mode=off\n";
        badFile.write(futureIni);
        badFile.close();

        SettingsStore store4;
        store4.setSettingsPathOverride(iniPath);
        QSignalSpy warnSpy(&store4, &SettingsStore::warningReported);
        store4.load();
        QVERIFY(store4.isPersistenceBlocked());
        QCOMPARE(warnSpy.size(), 1);
        QCOMPARE(store4.theme(), Ptyshark::ThemeId::Terminal);
        QCOMPARE(store4.colorMode(), Ptyshark::ColorMode::Auto);
        store4.setTheme(Ptyshark::ThemeId::WiresharkLight);
        store4.flush();
        QVERIFY(badFile.open(QIODevice::ReadOnly));
        QCOMPARE(badFile.readAll(), futureIni);
        badFile.close();

        // Out-of-range enum casts are ignored safely.
        const auto prevTheme = store3.theme();
        const auto prevPreset = store3.layoutPreset();
        store3.setTheme(static_cast<Ptyshark::ThemeId>(99));
        store3.setLayoutPreset(static_cast<Ptyshark::LayoutPreset>(99));
        QCOMPARE(store3.theme(), prevTheme);
        QCOMPARE(store3.layoutPreset(), prevPreset);
    }

    void testResolveTerminalSelectedFg()
    {
        SettingsStore store;

        auto makeCaps = [](const char *bgHex, const char *blackHex, const char *blueHex, const char *brightWhiteHex,
                           qmltui::ColorDepth depth = qmltui::ColorDepth::TrueColor) {
            qmltui::TerminalCapabilities caps;
            caps.colorDepth = depth;
            if (bgHex) {
                caps.defaultBackgroundColor = qmltui::Color::fromString(QLatin1String(bgHex));
            }
            if (blackHex) {
                caps.ansiPalette[0] = qmltui::Color::fromString(QLatin1String(blackHex));
            }
            if (blueHex) {
                caps.ansiPalette[4] = qmltui::Color::fromString(QLatin1String(blueHex));
            }
            if (brightWhiteHex) {
                caps.ansiPalette[15] = qmltui::Color::fromString(QLatin1String(brightWhiteHex));
            }
            return caps;
        };

        const auto ansiBlack = qmltui::Color::fromAnsiIndex(0);
        const auto ansiBrightWhite = qmltui::Color::fromAnsiIndex(15);

        // Unreported OSC 4 palette falls back to ansi:brightwhite.
        QCOMPARE(store.resolveTerminalSelectedFg(qmltui::TerminalCapabilities{}), ansiBrightWhite);

        // Pastel-blue dark themes prefer pure ansi:black (>= 4.5:1 WCAG AA).
        QCOMPARE(store.resolveTerminalSelectedFg(makeCaps("#1a1b26", "#15161e", "#7aa2f7", "#c0caf5")),
                 ansiBlack); // Tokyo Night
        QCOMPARE(store.resolveTerminalSelectedFg(makeCaps("#282a36", "#21222c", "#bd93f9", "#ffffff")),
                 ansiBlack); // Dracula
        QCOMPARE(store.resolveTerminalSelectedFg(makeCaps("#1f1f28", "#090618", "#7e9cd8", "#dcd7ba")),
                 ansiBlack); // Kanagawa

        // Deep-blue themes prefer pure ansi:brightwhite.
        QCOMPARE(store.resolveTerminalSelectedFg(makeCaps("#191724", "#26233a", "#31748f", "#e0def4")),
                 ansiBrightWhite); // Rose Pine
        QCOMPARE(store.resolveTerminalSelectedFg(makeCaps("#000000", "#000000", "#0000ee", "#ffffff")),
                 ansiBrightWhite); // Classic xterm

        // When neither ANSI token meets WCAG AA (4.5:1), use host OSC 11 bg on 256/truecolor
        // if it yields stronger contrast, but keep pure ANSI on 16-color terminals.
        const auto catMocha = makeCaps("#1e1e2e", "#45475a", "#89b4fa", "#a6adc8", qmltui::ColorDepth::TrueColor);
        QCOMPARE(store.resolveTerminalSelectedFg(catMocha), qmltui::Color::fromString(QStringLiteral("#1e1e2e")));

        const auto catMocha16 = makeCaps("#1e1e2e", "#45475a", "#89b4fa", "#a6adc8", qmltui::ColorDepth::Basic16);
        QCOMPARE(store.resolveTerminalSelectedFg(catMocha16), ansiBlack);

        const auto catLatte = makeCaps("#eff1f5", "#5c5f77", "#1e66f5", "#bcc0cc", qmltui::ColorDepth::TrueColor);
        QCOMPARE(store.resolveTerminalSelectedFg(catLatte), qmltui::Color::fromString(QStringLiteral("#eff1f5")));

        // Partial OSC 4 reply (only ansi:blue reported) falls back cleanly via WCAG midpoint.
        QCOMPARE(store.resolveTerminalSelectedFg(makeCaps(nullptr, nullptr, "#7aa2f7", nullptr)), ansiBlack);
        QCOMPARE(store.resolveTerminalSelectedFg(makeCaps(nullptr, nullptr, "#0000ee", nullptr)), ansiBrightWhite);
    }

    void testTrafficTelemetryFormatting()
    {
        QCOMPARE(Ptyshark::formatByteSize(-1), QString());
        QCOMPARE(Ptyshark::formatByteSize(0), QStringLiteral("0 B"));
        QCOMPARE(FileBrowserModel::formatFileSize(1536), QStringLiteral("1.5 KiB"));
        QCOMPARE(TrafficTelemetry::formatBytes(-5), QStringLiteral("0 B"));
        QCOMPARE(TrafficTelemetry::formatBytes(0), QStringLiteral("0 B"));
        QCOMPARE(TrafficTelemetry::formatBytes(512), QStringLiteral("512 B"));
        QCOMPARE(TrafficTelemetry::formatBytes(1536), QStringLiteral("1.5 KiB"));
        QCOMPARE(TrafficTelemetry::formatBytes(2LL * 1024 * 1024), QStringLiteral("2.0 MiB"));
        QCOMPARE(TrafficTelemetry::formatBytes(3LL * 1024 * 1024 * 1024), QStringLiteral("3.00 GiB"));

        TrafficTelemetry telemetry;
        telemetry.setLoadMs(12);
        telemetry.setFilterMs(4);
        QCOMPARE(telemetry.loadMs(), 12);
        QCOMPARE(telemetry.filterMs(), 4);
        telemetry.clearTimings();
        QCOMPARE(telemetry.loadMs(), 0);
        QCOMPARE(telemetry.filterMs(), 0);
    }

    void testPacketBytesViewVirtualizedPaint()
    {
        PacketBytesController ctrl;
        QByteArray data(256, '\0');
        for (int i = 0; i < data.size(); ++i) {
            data[i] = static_cast<char>(i);
        }
        ctrl.setBytes(data);
        ctrl.selectByteAndField(0x41, 0x40, 4);

        TestablePacketBytesView view;
        view.setSource(&ctrl);
        view.setWidth(PacketBytesLayout::kRowWidth);
        view.setHeight(16);
        view.setOffsetColor(qmltui::Color::fromString(QStringLiteral("#8b949e")));
        view.setTextColor(qmltui::Color::fromString(QStringLiteral("#e6edf3")));
        view.setFieldFg(qmltui::Color::fromString(QStringLiteral("#e6edf5")));
        view.setFieldBg(qmltui::Color::fromString(QStringLiteral("#2a4068")));
        view.setByteFg(qmltui::Color::fromString(QStringLiteral("#0a1828")));
        view.setByteBg(qmltui::Color::fromString(QStringLiteral("#5b9ee6")));

        QCOMPARE(view.implicitHeight(), 16);
        QCOMPARE(view.byteOffsetAt(8, 4), 0x40);

        // Simulate ScrollView scrolled down 4 rows with a 4-row viewport (absY = -4).
        qmltui::TextGridBuffer buf;
        QVERIFY(buf.resize(PacketBytesLayout::kRowWidth, 4));
        view.renderInto(buf, 0, -4, qmltui::ClipRect{0, 0, PacketBytesLayout::kRowWidth, 4});

        const QString line0 = rowText(buf, 0);
        QVERIFY2(line0.startsWith(QStringLiteral("000040  40 41 42 43")), qPrintable(line0));
        QVERIFY2(line0.contains(QStringLiteral("@ABC")), qPrintable(line0));

        // Byte 0x40 (col 8) gets fieldBg; Byte 0x41 (col 11) gets byteBg; Byte 0x44 (col 20) is plain.
        QCOMPARE(buf.cellAt(8, 0).bgColor, qmltui::Color::fromString(QStringLiteral("#2a4068")).paintedArgb32());
        QCOMPARE(buf.cellAt(11, 0).bgColor, qmltui::Color::fromString(QStringLiteral("#5b9ee6")).paintedArgb32());
        QCOMPARE(buf.cellAt(20, 0).bgColor, qmltui::Color::DefaultTag);

        // Transparent highlight backgrounds fall back to Underline (field) and Reversed (selected byte).
        view.setFieldBg(qmltui::Color::transparent());
        view.setByteBg(qmltui::Color::transparent());
        buf.clear();
        view.renderInto(buf, 0, -4, qmltui::ClipRect{0, 0, PacketBytesLayout::kRowWidth, 4});
        // Transparent/default highlight foregrounds fall back to plain textColor instead of DefaultTag.
        const uint32_t expectedPlainFg = qmltui::Color::fromString(QStringLiteral("#e6edf3")).paintedArgb32();
        view.setFieldFg(qmltui::Color::transparent());
        view.setByteFg(qmltui::Color());
        buf.clear();
        view.renderInto(buf, 0, -4, qmltui::ClipRect{0, 0, PacketBytesLayout::kRowWidth, 4});
        QCOMPARE(buf.cellAt(8, 0).fgColor, expectedPlainFg);
        QCOMPARE(buf.cellAt(11, 0).fgColor, expectedPlainFg);
        QVERIFY((buf.cellAt(8, 0).attributes & qmltui::TextAttribute::Underline) != qmltui::TextAttribute::None);
        QVERIFY((buf.cellAt(11, 0).attributes & qmltui::TextAttribute::Reversed) != qmltui::TextAttribute::None);
    }

    void testActivitySparklinePaint()
    {
        TestableActivitySparkline spark;
        spark.setWidth(5);
        spark.setHeight(1);
        spark.setPoints({0, 10, 100, 600, 2500});

        qmltui::TextGridBuffer buf;
        QVERIFY(buf.resize(8, 1));
        spark.renderInto(buf, 1, 0, qmltui::ClipRect{1, 0, 5, 1});

        // Col 1 is value 0 -> space; col 5 is max (2500) -> full block U+2588.
        QCOMPARE(buf.cellAt(1, 0).character(), QByteArrayView(" "));
        QCOMPARE(buf.cellAt(1, 0).bgColor, qmltui::Color::DefaultTag);
        QCOMPARE(buf.cellAt(5, 0).character(), QByteArrayView("\xE2\x96\x88"));
        // Outside clipRect remains untouched.
        QCOMPARE(buf.cellAt(0, 0).character(), QByteArrayView(" "));

        // Custom theme colors override ANSI fallbacks (e.g. for WiresharkLight contrast).
        const auto lowCol = qmltui::Color::fromString(QStringLiteral("#1a7f37"));
        const auto critCol = qmltui::Color::fromString(QStringLiteral("#cf222e"));
        spark.setLowColor(lowCol);
        spark.setCriticalColor(critCol);
        buf.clear();
        spark.renderInto(buf, 1, 0, qmltui::ClipRect{1, 0, 5, 1});
        QCOMPARE(buf.cellAt(2, 0).fgColor, lowCol.paintedArgb32());
        QCOMPARE(buf.cellAt(5, 0).fgColor, critCol.paintedArgb32());
        QCOMPARE(buf.cellAt(5, 0).bgColor, qmltui::Color::DefaultTag);

        // Selecting a sparkline with transparent selectedColor preserves tier colors;
        // Color::Default uses terminal default foreground on selected rows.
        spark.setSelected(true);
        spark.setSelectedColor(qmltui::Color::transparent());
        buf.clear();
        spark.renderInto(buf, 1, 0, qmltui::ClipRect{1, 0, 5, 1});
        QCOMPARE(buf.cellAt(2, 0).fgColor, lowCol.paintedArgb32());
        QCOMPARE(buf.cellAt(5, 0).fgColor, critCol.paintedArgb32());

        spark.setSelectedColor(qmltui::Color::defaultColor());
        buf.clear();
        spark.renderInto(buf, 1, 0, qmltui::ClipRect{1, 0, 5, 1});
        QCOMPARE(buf.cellAt(5, 0).fgColor, qmltui::Color::DefaultTag);

        // Gap markers (-1) render distinctly from zero (0) using dim middle dot on baseline.
        spark.setSelected(false);
        spark.setPoints({0, -1, 100});
        spark.setWidth(3);
        spark.setHeight(2);
        qmltui::TextGridBuffer multiBuf;
        QVERIFY(multiBuf.resize(5, 2));
        spark.renderInto(multiBuf, 1, 0, qmltui::ClipRect{1, 0, 3, 2});
        QCOMPARE(multiBuf.cellAt(1, 1).character(), QByteArrayView(" "));
        QCOMPARE(multiBuf.cellAt(2, 0).character(), QByteArrayView(" "));
        QCOMPARE(multiBuf.cellAt(2, 1).character(), QByteArrayView("\xC2\xB7"));
        QVERIFY((multiBuf.cellAt(2, 1).attributes & qmltui::TextAttribute::Dim) != qmltui::TextAttribute::None);
        // Multi-row height > 1 fills both top and bottom rows for max value.
        QCOMPARE(multiBuf.cellAt(3, 0).character(), QByteArrayView("\xE2\x96\x88"));
        QCOMPARE(multiBuf.cellAt(3, 1).character(), QByteArrayView("\xE2\x96\x88"));
    }

    void testDimScrimPaint()
    {
        TestableDimScrim scrim;
        scrim.setWidth(3);
        scrim.setHeight(2);

        qmltui::TextGridBuffer buf;
        QVERIFY(buf.resize(5, 3));

        const uint32_t rgbBg = qmltui::Color::fromString(QStringLiteral("#50a0f0")).paintedArgb32();
        const uint32_t ansiBg = qmltui::Color::fromAnsiIndex(4).argb32();
        const uint32_t fg = qmltui::Color::fromString(QStringLiteral("#e6edf3")).paintedArgb32();

        // Cell (0,0) outside scrim stays untouched; (1,0) RGB bg + Bold+Underline;
        // (2,0) ANSI bg + Bold; (3,0) default bg + Bold; (1,1) clipped out.
        buf.setGrapheme(0, 0, QByteArrayView("A"), 1, fg, rgbBg, qmltui::TextAttribute::Bold);
        buf.setGrapheme(1, 0, QByteArrayView("B"), 1, fg, rgbBg,
                        qmltui::TextAttribute::Bold | qmltui::TextAttribute::Underline);
        buf.setGrapheme(2, 0, QByteArrayView("C"), 1, fg, ansiBg, qmltui::TextAttribute::Bold);
        buf.setGrapheme(3, 0, QByteArrayView("D"), 1, fg, qmltui::Color::DefaultTag, qmltui::TextAttribute::Bold);
        buf.setGrapheme(1, 1, QByteArrayView("E"), 1, fg, rgbBg, qmltui::TextAttribute::Bold);

        scrim.renderInto(buf, 1, 0, qmltui::ClipRect{1, 0, 3, 1});

        // Outside scrim bounds
        QCOMPARE(buf.cellAt(0, 0).bgColor, rgbBg);
        QCOMPARE(buf.cellAt(0, 0).attributes, qmltui::TextAttribute::Bold);

        // Inside scrim + clip: RGB dimmed to 3/5 (#306090), Bold cleared, Underline preserved, Dim set
        QCOMPARE(buf.cellAt(1, 0).bgColor, qmltui::Color::fromString(QStringLiteral("#306090")).paintedArgb32());
        QCOMPARE(buf.cellAt(1, 0).attributes, qmltui::TextAttribute::Underline | qmltui::TextAttribute::Dim);

        // ANSI and default backgrounds stay untouched, attributes switch from Bold to Dim
        QCOMPARE(buf.cellAt(2, 0).bgColor, ansiBg);
        QCOMPARE(buf.cellAt(2, 0).attributes, qmltui::TextAttribute::Dim);
        QCOMPARE(buf.cellAt(3, 0).bgColor, qmltui::Color::DefaultTag);
        QCOMPARE(buf.cellAt(3, 0).attributes, qmltui::TextAttribute::Dim);

        // Outside clipRect stays untouched
        QCOMPARE(buf.cellAt(1, 1).bgColor, rgbBg);
        QCOMPARE(buf.cellAt(1, 1).attributes, qmltui::TextAttribute::Bold);

        // Hidden scrim is a no-op
        scrim.setVisible(false);
        scrim.renderInto(buf, 0, 0, qmltui::ClipRect{0, 0, 5, 3});
        QCOMPARE(buf.cellAt(0, 0).attributes, qmltui::TextAttribute::Bold);

        // Wide 2-column glyphs straddling horizontal clip edges must stay paired (unsplit).
        scrim.setVisible(true);
        qmltui::TextGridBuffer wideBuf;
        QVERIFY(wideBuf.resize(6, 1));
        // Place wide glyph at (0,0)-(1,0), narrow at (2,0), wide glyph at (3,0)-(4,0).
        wideBuf.setGrapheme(0, 0, QByteArrayView("\xE4\xB8\xAD"), 2, fg, rgbBg, qmltui::TextAttribute::Bold);
        wideBuf.setGrapheme(2, 0, QByteArrayView("X"), 1, fg, rgbBg, qmltui::TextAttribute::Bold);
        wideBuf.setGrapheme(3, 0, QByteArrayView("\xE4\xB8\xAD"), 2, fg, rgbBg, qmltui::TextAttribute::Bold);
        // Clip [1..4) cuts right through both wide glyphs (col 1 is continuation, col 3 is lead).
        scrim.setWidth(3);
        scrim.setHeight(1);
        scrim.renderInto(wideBuf, 1, 0, qmltui::ClipRect{1, 0, 3, 1});
        // Only narrow col 2 is dimmed; straddled wide glyph cells at 1 and 3 remain Bold/undimmed.
        QCOMPARE(wideBuf.cellAt(0, 0).attributes, qmltui::TextAttribute::Bold);
        QCOMPARE(wideBuf.cellAt(1, 0).attributes, qmltui::TextAttribute::Bold);
        QCOMPARE(wideBuf.cellAt(2, 0).attributes, qmltui::TextAttribute::Dim);
        QCOMPARE(wideBuf.cellAt(3, 0).attributes, qmltui::TextAttribute::Bold);
        QCOMPARE(wideBuf.cellAt(4, 0).attributes, qmltui::TextAttribute::Bold);
    }

    void testFollowStreamModelIncrementalAppend()
    {
        FollowStreamModel model;
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::Fatal);

        QSignalSpy resetSpy(&model, &QAbstractItemModel::modelReset);
        QSignalSpy insertSpy(&model, &QAbstractItemModel::rowsInserted);

        auto makePayload = [](const QStringList &texts, qint64 totalBytes) {
            FollowStreamPayload payload;
            payload.valid = true;
            payload.proto = QStringLiteral("TCP");
            payload.streamId = 0;
            payload.streamCount = 1;
            payload.filter = QStringLiteral("tcp.stream eq 0");
            payload.clientEndpoint = QStringLiteral("10.0.0.1:1234");
            payload.serverEndpoint = QStringLiteral("10.0.0.2:80");
            payload.clientBytes = totalBytes / 2;
            payload.serverBytes = totalBytes / 2;
            payload.totalBytes = totalBytes;
            for (int i = 0; i < texts.size(); ++i) {
                payload.lines.push_back(FollowStreamLine{texts.at(i), (i % 2) == 1, static_cast<unsigned>(i + 1)});
            }
            return payload;
        };

        // JSON codec round-trip preserves payload fields and lines
        const FollowStreamPayload sample =
            makePayload({QStringLiteral("GET / HTTP/1.1"), QStringLiteral("HTTP/1.1 200 OK")}, 100);
        const FollowStreamPayload decoded = FollowStreamPayload::fromJson(sample.toJson());
        QVERIFY(decoded.valid);
        QCOMPARE(decoded.proto, sample.proto);
        QCOMPARE(decoded.streamId, sample.streamId);
        QCOMPARE(decoded.totalBytes, sample.totalBytes);
        QCOMPARE(decoded.lines, sample.lines);

        // Sub-stream metadata round-trips cleanly without changing the baseline sample used below
        FollowStreamPayload subSample = sample;
        subSample.hasSubStream = true;
        subSample.subStreamId = 13;
        subSample.canPrevSubStream = true;
        subSample.canNextSubStream = true;
        subSample.prevSubStreamId = 11;
        subSample.nextSubStreamId = 15;
        const FollowStreamPayload decodedSub = FollowStreamPayload::fromJson(subSample.toJson());
        QVERIFY(decodedSub.valid);
        QCOMPARE(decodedSub.hasSubStream, true);
        QCOMPARE(decodedSub.subStreamId, qint64{13});
        QCOMPARE(decodedSub.canPrevSubStream, true);
        QCOMPARE(decodedSub.canNextSubStream, true);
        QCOMPARE(decodedSub.prevSubStreamId, qint64{11});
        QCOMPARE(decodedSub.nextSubStreamId, qint64{15});

        FollowExportResult exportSample;
        exportSample.ok = true;
        exportSample.path = QStringLiteral("/tmp/out.txt");
        exportSample.bytes = 42;
        exportSample.lines = 2;
        exportSample.message = QStringLiteral("Exported 42 B to out.txt");
        const FollowExportResult decodedExport = FollowExportResult::fromJson(exportSample.toJson());
        QVERIFY(decodedExport.ok);
        QCOMPARE(decodedExport.path, exportSample.path);
        QCOMPARE(decodedExport.bytes, exportSample.bytes);
        QCOMPARE(decodedExport.lines, exportSample.lines);
        QCOMPARE(decodedExport.message, exportSample.message);

        // Initial load triggers a model reset.
        model.applyPayload(sample);
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(resetSpy.size(), 1);
        QCOMPARE(insertSpy.size(), 0);

        // Identical live refresh triggers neither reset nor insert.
        model.applyPayload(sample);
        QCOMPARE(resetSpy.size(), 1);
        QCOMPARE(insertSpy.size(), 0);

        // Tail growth on the same stream triggers incremental rowsInserted (NOT modelReset!).
        model.applyPayload(makePayload(
            {QStringLiteral("GET / HTTP/1.1"), QStringLiteral("HTTP/1.1 200 OK"), QStringLiteral("body line")}, 150));
        QCOMPARE(model.rowCount(), 3);
        QCOMPARE(resetSpy.size(), 1);
        QCOMPARE(insertSpy.size(), 1);
        QCOMPARE(insertSpy.first().at(1).toInt(), 2);
        QCOMPARE(insertSpy.first().at(2).toInt(), 2);

        // Clipboard helpers
        QCOMPARE(model.textForRow(1), QStringLiteral("HTTP/1.1 200 OK"));
        QCOMPARE(model.textForRange(1, 2), QStringLiteral("HTTP/1.1 200 OK\nbody line"));
        QCOMPARE(model.textForAll(), QStringLiteral("GET / HTTP/1.1\nHTTP/1.1 200 OK\nbody line"));
        QVERIFY(model.textForRow(99).isEmpty());

        // Live-update error preserves existing valid stream lines and sets statusMessage.
        FollowStreamPayload liveErr;
        liveErr.valid = false;
        liveErr.isLiveUpdate = true;
        liveErr.streamId = 0;
        liveErr.error = QStringLiteral("Temporary read error");
        model.applyPayload(liveErr);
        QVERIFY(model.valid());
        QCOMPARE(model.rowCount(), 3);
        QCOMPARE(model.statusMessage(), QStringLiteral("Temporary read error"));
        QVERIFY(model.errorMessage().isEmpty());

        // Non-live error exposes errorMessage outside lines_ so clipboard stays clean.
        FollowStreamPayload hardErr;
        hardErr.valid = false;
        hardErr.isLiveUpdate = false;
        hardErr.error = QStringLiteral("Stream read failed");
        model.applyPayload(hardErr);
        QVERIFY(!model.valid());
        QCOMPARE(model.rowCount(), 0);
        QCOMPARE(model.errorMessage(), QStringLiteral("Stream read failed"));
        QVERIFY(model.textForAll().isEmpty());

        // Non-zero column index returns invalid QVariant.
        model.applyPayload(sample);
        QVERIFY(!model.data(model.index(0, 0).sibling(0, 1), Qt::DisplayRole).isValid());
    }

    void testFieldFilterComposition()
    {
        const QString expr = QStringLiteral("ip.src == 10.0.0.1");
        const QString cur = QStringLiteral("tcp.port == 80");

        QCOMPARE(PacketSearchController::composeFieldFilter(QString(), expr, Ptyshark::FieldFilterAction::Selected),
                 expr);
        QCOMPARE(PacketSearchController::composeFieldFilter(cur, expr, Ptyshark::FieldFilterAction::NotSelected),
                 QStringLiteral("!(ip.src == 10.0.0.1)"));
        QCOMPARE(PacketSearchController::composeFieldFilter(QString(), expr, Ptyshark::FieldFilterAction::AndSelected),
                 expr);
        QCOMPARE(PacketSearchController::composeFieldFilter(cur, expr, Ptyshark::FieldFilterAction::AndSelected),
                 QStringLiteral("(tcp.port == 80) && (ip.src == 10.0.0.1)"));
        QCOMPARE(PacketSearchController::composeFieldFilter(cur, expr, Ptyshark::FieldFilterAction::OrSelected),
                 QStringLiteral("(tcp.port == 80) || (ip.src == 10.0.0.1)"));
        QCOMPARE(PacketSearchController::composeFieldFilter(cur, expr, Ptyshark::FieldFilterAction::AndNotSelected),
                 QStringLiteral("(tcp.port == 80) && !(ip.src == 10.0.0.1)"));
        QCOMPARE(PacketSearchController::composeFieldFilter(cur, expr, Ptyshark::FieldFilterAction::OrNotSelected),
                 QStringLiteral("(tcp.port == 80) || !(ip.src == 10.0.0.1)"));
    }

    void testSettingsStoreHistoryAndRecents()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString iniPath = dir.filePath(QStringLiteral("ptyshark.ini"));

        {
            SettingsStore store;
            store.setSettingsPathOverride(iniPath);
            store.recordFilterHistory(QStringLiteral("tcp"));
            store.recordFilterHistory(QStringLiteral("dns"));
            store.recordFilterHistory(QStringLiteral("tcp")); // deduplicated to front
            QCOMPARE_EQ(store.filterHistory(), QStringList({QStringLiteral("tcp"), QStringLiteral("dns")}));

            const QString f1 = dir.filePath(QStringLiteral("a.pcapng"));
            const QString f2 = dir.filePath(QStringLiteral("b.pcap"));
            store.recordRecentFile(f1);
            store.recordRecentFile(f2);
            store.recordRecentFile(f1);
            QCOMPARE(store.recentFiles().size(), 2);
            QVERIFY(store.recentFiles().first().endsWith(QStringLiteral("a.pcapng")));
            store.flush();
        }

        {
            SettingsStore reloaded;
            reloaded.setSettingsPathOverride(iniPath);
            reloaded.load();
            QCOMPARE_EQ(reloaded.filterHistory(), QStringList({QStringLiteral("tcp"), QStringLiteral("dns")}));
            QCOMPARE(reloaded.recentFiles().size(), 2);
            QVERIFY(reloaded.recentFiles().first().endsWith(QStringLiteral("a.pcapng")));
        }
    }

    void testFileBrowserModel()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("subdir")));

        auto touch = [&](const QString &name) -> bool {
            QFile f(dir.filePath(name));
            return f.open(QIODevice::WriteOnly) && f.write("test", 4) == 4;
        };
        QVERIFY(touch(QStringLiteral("notes.txt")));
        QVERIFY(touch(QStringLiteral("capture.pcapng")));
        QVERIFY(touch(QStringLiteral("archive.pcap.gz")));

        FileBrowserModel model;
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::Fatal);

        QVERIFY(FileBrowserModel::isCaptureFileName(QStringLiteral("test.pcapng")));
        QVERIFY(FileBrowserModel::isCaptureFileName(QStringLiteral("test.pcap.gz")));
        QVERIFY(!FileBrowserModel::isCaptureFileName(QStringLiteral("readme.md")));

        QVERIFY(model.navigateTo(dir.path()));
        QVERIFY(model.count() >= 4);

        // Expect directories first ("..", "subdir/"), then capture files, then plain files.
        QStringList names;
        for (int i = 0; i < model.count(); ++i) {
            names.append(model.data(model.index(i, 0), static_cast<int>(FileBrowserModel::Role::Name)).toString());
        }
        const int subIdx = names.indexOf(QStringLiteral("subdir/"));
        const int capIdx = names.indexOf(QStringLiteral("capture.pcapng"));
        const int txtIdx = names.indexOf(QStringLiteral("notes.txt"));
        QVERIFY(subIdx >= 0 && capIdx > subIdx && txtIdx > capIdx);

        QVERIFY(model.navigateTo(dir.filePath(QStringLiteral("subdir"))));
        QVERIFY(model.canGoUp());
        QVERIFY(model.goUp());
        QCOMPARE(model.currentDir(), QDir::cleanPath(dir.path()));
    }

    void testPacketBytesMultiBuffer()
    {
        PacketBytesController ctrl;
        QVector<DataSourceBuffer> sources;
        sources.push_back(DataSourceBuffer{QStringLiteral("Frame"), QByteArray("AAAA")});
        sources.push_back(DataSourceBuffer{QStringLiteral("Decompressed"), QByteArray("HELLO WORLD")});
        ctrl.setDataSources(std::move(sources));

        QCOMPARE(ctrl.dataSourceCount(), 2);
        QCOMPARE(ctrl.activeDataSourceIndex(), 0);
        QCOMPARE(ctrl.activeDataSourceName(), QStringLiteral("Frame"));
        QCOMPARE(ctrl.byteCount(), 4);
        const QList<DataSourceInfo> dsList = ctrl.dataSources();
        QCOMPARE(dsList.size(), 2);
        QCOMPARE(dsList.at(0).index, 0);
        QCOMPARE(dsList.at(0).name, QStringLiteral("Frame"));
        QCOMPARE(dsList.at(0).length, 4);
        QCOMPARE(dsList.at(1).index, 1);
        QCOMPARE(dsList.at(1).name, QStringLiteral("Decompressed"));
        QCOMPARE(dsList.at(1).length, 11);

        // Selecting a field on secondary data source auto-switches active buffer.
        ctrl.selectField(6, 5, 1);
        QCOMPARE(ctrl.activeDataSourceIndex(), 1);
        QCOMPARE(ctrl.activeDataSourceName(), QStringLiteral("Decompressed"));
        QCOMPARE(ctrl.byteCount(), 11);
        QCOMPARE(ctrl.selectedBytesHex(), QStringLiteral("57 4f 52 4c 44")); // "WORLD"

        // Manual cycling wraps cleanly
        ctrl.nextDataSource();
        QCOMPARE(ctrl.activeDataSourceIndex(), 0);
        ctrl.prevDataSource();
        QCOMPARE(ctrl.activeDataSourceIndex(), 1);
    }

    void testFollowStreamModelSearchAndPacketAt()
    {
        FollowStreamModel model;
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::Fatal);

        const QVector<FollowStreamLine> lines = {
            {QStringLiteral("GET /alpha HTTP/1.1"), false, 4},
            {QStringLiteral("Host: example.com"), false, 4},
            {QStringLiteral("HTTP/1.1 200 OK alpha"), true, 6},
        };
        FollowStreamPayload httpPayload;
        httpPayload.valid = true;
        httpPayload.proto = QStringLiteral("HTTP");
        httpPayload.streamId = 0;
        httpPayload.streamCount = 1;
        httpPayload.filter = QStringLiteral("tcp.stream eq 0");
        httpPayload.lines = lines;
        model.applyPayload(httpPayload);

        QCOMPARE(model.packetAt(0), 4);
        QCOMPARE(model.packetAt(2), 6);
        QCOMPARE(model.packetAt(99), 0);

        const int first = model.setSearchQuery(QStringLiteral("ALPHA"));
        QCOMPARE(first, 0);
        QCOMPARE(model.searchMatchCount(), 2);
        QCOMPARE(model.currentSearchMatch(), 1);
        QCOMPARE(model.data(model.index(0, 0), static_cast<int>(FollowStreamModel::Role::IsSearchMatch)).toBool(),
                 true);
        QCOMPARE(
            model.data(model.index(0, 0), static_cast<int>(FollowStreamModel::Role::IsCurrentSearchMatch)).toBool(),
            true);
        QCOMPARE(model.data(model.index(1, 0), static_cast<int>(FollowStreamModel::Role::IsSearchMatch)).toBool(),
                 false);

        QCOMPARE(model.nextSearchMatch(0), 2);
        QCOMPARE(model.currentSearchMatch(), 2);
        QCOMPARE(model.nextSearchMatch(2), 0); // wraps
        QCOMPARE(model.prevSearchMatch(0), 2); // wraps backward

        model.clearSearch();
        QCOMPARE(model.searchMatchCount(), 0);
        QCOMPARE(model.currentSearchMatch(), 0);

        // Truncated flag, canLoadMore, and defaultExportFilename
        QVERIFY(!model.truncated());
        QVERIFY(!model.canLoadMore());
        QCOMPARE(model.defaultExportFilename(), QStringLiteral("http-stream-0.txt"));

        FollowStreamPayload http2Payload;
        http2Payload.valid = true;
        http2Payload.proto = QStringLiteral("HTTP/2");
        http2Payload.streamId = 3;
        http2Payload.streamCount = 5;
        http2Payload.hasSubStream = true;
        http2Payload.subStreamId = 13;
        http2Payload.canPrevSubStream = true;
        http2Payload.canNextSubStream = true;
        http2Payload.prevSubStreamId = 11;
        http2Payload.nextSubStreamId = 15;
        http2Payload.filter = QStringLiteral("http2.streamid eq 3");
        http2Payload.truncated = true;
        http2Payload.maxLines = 5000;
        http2Payload.lines = lines;
        model.applyPayload(http2Payload);
        QVERIFY(model.truncated());
        QVERIFY(model.canLoadMore());
        QVERIFY(model.hasSubStream());
        QCOMPARE(model.subStreamId(), qint64{13});
        QVERIFY(model.canPrevSubStream());
        QVERIFY(model.canNextSubStream());
        QCOMPARE(model.maxLines(), 5000);
        QCOMPARE(model.defaultExportFilename(), QStringLiteral("http-2-stream-3-13.txt"));

        // Active search query syncs statusMessage across stream/sub-stream payload switches
        QCOMPARE(model.setSearchQuery(QStringLiteral("ALPHA")), 0);
        FollowStreamPayload switchedMatch = http2Payload;
        switchedMatch.subStreamId = 15;
        switchedMatch.lines = {{QStringLiteral("no hit"), false, 10}, {QStringLiteral("alpha hit"), true, 11}};
        model.applyPayload(switchedMatch);
        QCOMPARE(model.searchMatchCount(), 1);
        QCOMPARE(model.statusMessage(), QStringLiteral("Match 1/1"));

        FollowStreamPayload switchedNoMatch = http2Payload;
        switchedNoMatch.subStreamId = 17;
        switchedNoMatch.lines = {{QStringLiteral("nothing here"), false, 12}};
        model.applyPayload(switchedNoMatch);
        QCOMPARE(model.searchMatchCount(), 0);
        QCOMPARE(model.statusMessage(), QStringLiteral("No matches for \"ALPHA\""));
    }

    void testVersionInfo()
    {
        QCOMPARE(PtysharkApp::appVersion(), QStringLiteral(PTYSHARK_VERSION));
        QVERIFY(!PtysharkApp::appVersion().isEmpty());
        QVERIFY(PtysharkApp::appDisplayVersion().startsWith(PtysharkApp::appVersion()));

        const QString wsRuntime = QString::fromUtf8(epan_get_version());
        QVERIFY(!wsRuntime.isEmpty());
        QCOMPARE(PtysharkApp::wiresharkVersion(), wsRuntime);
        QVERIFY(!PtysharkApp::wiresharkCompileVersion().isEmpty());
        QVERIFY(PtysharkApp::wiresharkVcsVersion().contains(PtysharkApp::wiresharkCompileVersion()));

        const QString headline = PtysharkApp::versionHeadline();
        QVERIFY(headline.startsWith(QStringLiteral("ptyshark ") + PtysharkApp::appDisplayVersion() +
                                    QStringLiteral(" (Wireshark ") + PtysharkApp::wiresharkCompileVersion()));
        QVERIFY(headline.endsWith(QLatin1Char(')')));

        const QString summary = PtysharkApp::versionSummary();
        QVERIFY(summary.contains(PtysharkApp::appDisplayVersion()));
        QVERIFY(summary.contains(QStringLiteral("Wireshark ") + PtysharkApp::wiresharkCompileVersion()));

        const QString shortSummary = PtysharkApp::versionShortSummary();
        QVERIFY(shortSummary.contains(PtysharkApp::appDisplayVersion()));
        QVERIFY(shortSummary.contains(QStringLiteral("Wireshark ") + wsRuntime));

        PtysharkApp::initVersionInfo();
        QCOMPARE(QString::fromUtf8(get_appname_and_version()), headline);

        AppContext ctx;
        QCOMPARE(ctx.appVersion(), PtysharkApp::appDisplayVersion());
        QCOMPARE(ctx.wiresharkVersion(), wsRuntime);
        QCOMPARE(ctx.wiresharkVcsVersion(), PtysharkApp::wiresharkVcsVersion());
        QCOMPARE(ctx.versionSummary(), summary);
    }

    void testLiveCaptureControllerGuardsAndPendingActions()
    {
        class StubLiveCaptureHost final : public ILiveCaptureHost
        {
        public:
            capture_file cf = {};
            bool initialized = true;
            bool busy = false;
            quint64 serial = 0;
            QString lastReport;

            StubLiveCaptureHost() { cf.state = FILE_CLOSED; }
            capture_file *captureFile() override { return &cf; }
            InterfaceListModel *interfaces() override { return nullptr; }
            TrafficTelemetry *telemetry() override { return nullptr; }
            bool isInitialized() const override { return initialized; }
            bool isBusy() const override { return busy; }
            void setBusy(bool b) override { busy = b; }
            quint64 reportSerial() const override { return serial; }
            void report(const QString &msg) override
            {
                ++serial;
                lastReport = msg;
            }
            void closeCapture() override {}
            void openCapture(const QString &) override {}
            void setFilename(const QString &) override {}
            QString displayFilter() const override { return QString(); }
            bool applyDisplayFilter(const QString &) override { return true; }
            void onLivePacketsArrived() override {}
            void onCaptureFinished() override {}
        };

        StubLiveCaptureHost host;
        LiveCaptureController ctrl;
        ctrl.bindHost(&host);

        // startCapture() before initializeSession() fails safely instead of UB.
        QVERIFY(!ctrl.startCapture(QStringLiteral("lo")));
        QVERIFY(!ctrl.isCapturing());
        QVERIFY(!ctrl.isStopping());

        // toggleCapture() when idle requests the interface picker instead of mutating model state.
        QSignalSpy pickerSpy(&ctrl, &LiveCaptureController::interfacePickerRequested);
        ctrl.toggleCapture();
        QCOMPARE(pickerSpy.size(), 1);

        // stopForGuardedAction() when not capturing emits guardedStopFinished immediately.
        QSignalSpy finishedSpy(&ctrl, &LiveCaptureController::guardedStopFinished);
        ctrl.stopForGuardedAction(QStringLiteral("quit"));
        QCOMPARE(finishedSpy.size(), 1);
        QCOMPARE(finishedSpy.first().first().toString(), QStringLiteral("quit"));

        // clearInterfaceState() resets interface/stopped/writeFile cleanly.
        ctrl.clearInterfaceState();
        QVERIFY(ctrl.captureInterface().isEmpty());
        QVERIFY(!ctrl.isCaptureStopped());
        QVERIFY(!ctrl.hasWriteFile());
    }

    void testPathUtilsAndPresetLayoutJson()
    {
        QCOMPARE(PathUtils::expandHome(QStringLiteral("~")), QDir::homePath());
        QCOMPARE(PathUtils::expandHome(QStringLiteral("~/captures")), QDir::homePath() + QStringLiteral("/captures"));
        QVERIFY(PathUtils::isCaptureFileName(QStringLiteral("trace.pcapng.zst")));
        QVERIFY(!PathUtils::isCaptureFileName(QStringLiteral("notes.txt")));
        QCOMPARE(PathUtils::defaultSaveFilename(QStringLiteral("sample.pcap"), false),
                 QStringLiteral("sample-export.pcapng"));
        QVERIFY(PathUtils::defaultSaveFilename(QStringLiteral("live:lo"), true).startsWith(QStringLiteral("capture-")));
        QVERIFY(PathUtils::defaultSaveFilename(QString(), false).endsWith(QStringLiteral(".pcapng")));

        SettingsStore store;
        const QString autoWide = store.buildPresetLayoutJson(Ptyshark::LayoutPreset::Auto, true,
                                                             {QStringLiteral("bytes")}, QStringLiteral("details"));
        const QJsonObject wideRoot = QJsonDocument::fromJson(autoWide.toUtf8()).object();
        QCOMPARE(wideRoot.value(QStringLiteral("version")).toInt(), 1);
        QCOMPARE(wideRoot.value(QStringLiteral("activePaneId")).toString(), QStringLiteral("details"));
        const QJsonObject wideSecond =
            wideRoot.value(QStringLiteral("root")).toObject().value(QStringLiteral("second")).toObject();
        QCOMPARE(wideSecond.value(QStringLiteral("orientation")).toString(), QStringLiteral("horizontal"));
        QCOMPARE(wideSecond.value(QStringLiteral("second")).toObject().value(QStringLiteral("collapsed")).toBool(),
                 true);

        const QString tabbed =
            store.buildPresetLayoutJson(Ptyshark::LayoutPreset::Tabbed, false, {}, QStringLiteral("bytes"));
        const QJsonObject tabbedSecond = QJsonDocument::fromJson(tabbed.toUtf8())
                                             .object()
                                             .value(QStringLiteral("root"))
                                             .toObject()
                                             .value(QStringLiteral("second"))
                                             .toObject();
        QCOMPARE(tabbedSecond.value(QStringLiteral("type")).toString(), QStringLiteral("leaf"));
        QCOMPARE(tabbedSecond.value(QStringLiteral("currentPaneId")).toString(), QStringLiteral("bytes"));
    }

    void testFollowStreamSplitSignalsAndDebounce()
    {
        FollowStreamModel model;
        QSignalSpy idSpy(&model, &FollowStreamModel::streamIdentityChanged);
        QSignalSpy statsSpy(&model, &FollowStreamModel::byteStatsChanged);
        QSignalSpy pagingSpy(&model, &FollowStreamModel::pagingChanged);
        QSignalSpy errSpy(&model, &FollowStreamModel::errorMessageChanged);

        FollowStreamPayload p;
        p.valid = true;
        p.proto = QStringLiteral("TCP");
        p.streamId = 0;
        p.streamCount = 1;
        p.filter = QStringLiteral("tcp.stream eq 0");
        p.clientBytes = 10;
        p.serverBytes = 20;
        p.totalBytes = 30;
        p.lines = {{QStringLiteral("hello"), false, 1}};
        model.applyPayload(p);
        QCOMPARE(idSpy.size(), 1);
        QCOMPARE(statsSpy.size(), 1);
        QCOMPARE(pagingSpy.size(), 0);
        QCOMPARE(errSpy.size(), 0);

        // Live byte growth on same stream only emits byteStatsChanged (not streamIdentityChanged or pagingChanged).
        idSpy.clear();
        statsSpy.clear();
        pagingSpy.clear();
        p.serverBytes = 40;
        p.totalBytes = 50;
        p.lines.push_back({QStringLiteral("world"), true, 2});
        model.applyPayload(p);
        QCOMPARE(idSpy.size(), 0);
        QCOMPARE(statsSpy.size(), 1);
        QCOMPARE(pagingSpy.size(), 0);
        QCOMPARE(errSpy.size(), 0);

        // Truncation change emits pagingChanged without identity churn.
        statsSpy.clear();
        p.truncated = true;
        model.applyPayload(p);
        QCOMPARE(idSpy.size(), 0);
        QCOMPARE(statsSpy.size(), 0);
        QCOMPARE(pagingSpy.size(), 1);

        // C++ live-refresh debounce schedules when open and cancels cleanly on close().
        model.setLiveRefreshDebounce(std::chrono::milliseconds(5000));
        model.openForCurrentPacket();
        QVERIFY(!model.isLiveRefreshScheduled());
        model.notifyLiveCaptureProgress(true);
        QVERIFY(model.isLiveRefreshScheduled());
        model.close();
        QVERIFY(!model.isLiveRefreshScheduled());
    }

    void testGoToFrameTextValidation()
    {
        class StubSearchHost final : public IPacketSearchHost
        {
        public:
            QString lastReport;
            capture_file *captureFile() override { return nullptr; }
            PacketListProxyModel *packetProxy() override { return nullptr; }
            PacketBytesController *packetBytes() override { return nullptr; }
            bool isInitialized() const override { return false; }
            bool isBusy() const override { return false; }
            void setBusy(bool) override {}
            int selectedRow() const override { return -1; }
            int sortColumn() const override { return -1; }
            void selectRow(int) override {}
            void selectRowDuringSearch(int) override {}
            void selectMatchedField(field_info *) override {}
            void beginProgress(const QString &, bool, bool *) override {}
            void updateProgress(int, const QString &) override {}
            void endProgress() override {}
            void report(const QString &msg) override { lastReport = msg; }
        };

        StubSearchHost host;
        PacketSearchController ctrl;
        ctrl.bindHost(&host);

        QVERIFY(!ctrl.goToFrameText(QStringLiteral("   ")));
        QCOMPARE(host.lastReport, QStringLiteral("Enter a frame number"));

        QVERIFY(!ctrl.goToFrameText(QStringLiteral("abc")));
        QCOMPARE(host.lastReport, QStringLiteral("Invalid frame number: abc"));

        QVERIFY(!ctrl.goToFrameText(QStringLiteral("0")));
        QCOMPARE(host.lastReport, QStringLiteral("Invalid frame number: 0"));

        QVERIFY(!ctrl.goToFrameText(QStringLiteral("-5")));
        QCOMPARE(host.lastReport, QStringLiteral("Invalid frame number: -5"));
    }

    void testCliSplitAndRunConfigValidation()
    {
        const auto split = PtysharkApp::splitCliArguments(
            {QStringLiteral("ptyshark"), QStringLiteral("--run"), QStringLiteral("-Y"), QStringLiteral("http2"),
             QStringLiteral("--"), QStringLiteral("curl"), QStringLiteral("-v"), QStringLiteral("-r"),
             QStringLiteral("0-10"), QStringLiteral("https://example.com")});
        QVERIFY(split.hasDoubleDash);
        QCOMPARE(split.ptysharkArgs, QStringList({QStringLiteral("ptyshark"), QStringLiteral("--run"),
                                                  QStringLiteral("-Y"), QStringLiteral("http2")}));
        QCOMPARE(split.commandArgs, QStringList({QStringLiteral("curl"), QStringLiteral("-v"), QStringLiteral("-r"),
                                                 QStringLiteral("0-10"), QStringLiteral("https://example.com")}));

        auto parseAndValidate = [](const QStringList &rawArgs, bool ptyAvail, bool skipCap, RunSessionConfig &cfg,
                                   QString &inFile, QString &err) -> bool {
            const auto sp = PtysharkApp::splitCliArguments(rawArgs);
            QCommandLineParser parser;
            PtysharkApp::addCommonCliOptions(parser);
            if (!parser.parse(sp.ptysharkArgs)) {
                err = parser.errorText();
                return false;
            }
            return PtysharkApp::validateAndBuildRunConfig(parser, sp, ptyAvail, skipCap, cfg, inFile, err);
        };

        RunSessionConfig cfg;
        QString inFile;
        QString err;

        // --run with PtyView available -> Command mode
        QVERIFY2(parseAndValidate({QStringLiteral("ptyshark"), QStringLiteral("--run"), QStringLiteral("-Y"),
                                   QStringLiteral("http2"), QStringLiteral("--"), QStringLiteral("curl"),
                                   QStringLiteral("-v"), QStringLiteral("https://example.com")},
                                  true, false, cfg, inFile, err),
                 qPrintable(err));
        QCOMPARE(cfg.mode, Ptyshark::RunMode::Command);
        QCOMPARE(cfg.program, QStringLiteral("curl"));
        QCOMPARE(cfg.arguments, QStringList({QStringLiteral("-v"), QStringLiteral("https://example.com")}));
        QCOMPARE(cfg.userDisplayFilter, QStringLiteral("http2"));
        QVERIFY(cfg.decryptEnabled);
        QVERIFY(cfg.processFilterEnabled);
        QVERIFY(!cfg.embedSecretsDefault);

        // --run when PtyView unavailable -> falls back automatically to CommandWait
        QVERIFY2(parseAndValidate({QStringLiteral("ptyshark"), QStringLiteral("--run"), QStringLiteral("--"),
                                   QStringLiteral("curl"), QStringLiteral("https://example.com")},
                                  false, false, cfg, inFile, err),
                 qPrintable(err));
        QCOMPARE(cfg.mode, Ptyshark::RunMode::CommandWait);

        // --run --wait --no-decrypt --no-process-filter --embed-secrets
        QVERIFY2(parseAndValidate({QStringLiteral("ptyshark"), QStringLiteral("--run"), QStringLiteral("--wait"),
                                   QStringLiteral("--no-decrypt"), QStringLiteral("--no-process-filter"),
                                   QStringLiteral("--embed-secrets"), QStringLiteral("--"), QStringLiteral("echo"),
                                   QStringLiteral("hi")},
                                  true, false, cfg, inFile, err),
                 qPrintable(err));
        QCOMPARE(cfg.mode, Ptyshark::RunMode::CommandWait);
        QVERIFY(!cfg.decryptEnabled);
        QVERIFY(!cfg.processFilterEnabled);
        QVERIFY(cfg.embedSecretsDefault);

        // --shell succeeds with PtyView and errors without it
        QVERIFY2(
            parseAndValidate({QStringLiteral("ptyshark"), QStringLiteral("--shell")}, true, false, cfg, inFile, err),
            qPrintable(err));
        QCOMPARE(cfg.mode, Ptyshark::RunMode::Shell);
        QVERIFY(!cfg.program.isEmpty());
        QVERIFY(
            !parseAndValidate({QStringLiteral("ptyshark"), QStringLiteral("--shell")}, false, false, cfg, inFile, err));
        QVERIFY(err.contains(QStringLiteral("QmlTui.PtyView")));

        // Conflict checks
        QVERIFY(!parseAndValidate({QStringLiteral("ptyshark"), QStringLiteral("--run"), QStringLiteral("--shell")},
                                  true, false, cfg, inFile, err));
        QVERIFY(
            !parseAndValidate({QStringLiteral("ptyshark"), QStringLiteral("--wait")}, true, false, cfg, inFile, err));
        QVERIFY(!parseAndValidate({QStringLiteral("ptyshark"), QStringLiteral("--no-decrypt")}, true, false, cfg,
                                  inFile, err));
        QVERIFY(!parseAndValidate({QStringLiteral("ptyshark"), QStringLiteral("--run"), QStringLiteral("-r"),
                                   QStringLiteral("a.pcap"), QStringLiteral("--"), QStringLiteral("echo")},
                                  true, false, cfg, inFile, err));
        QVERIFY(
            !parseAndValidate({QStringLiteral("ptyshark"), QStringLiteral("--run")}, true, false, cfg, inFile, err));
        QVERIFY(!parseAndValidate({QStringLiteral("ptyshark"), QStringLiteral("--run"), QStringLiteral("stray"),
                                   QStringLiteral("--"), QStringLiteral("echo")},
                                  true, false, cfg, inFile, err));
        QVERIFY(!parseAndValidate({QStringLiteral("ptyshark"), QStringLiteral("--shell"), QStringLiteral("extra")},
                                  true, false, cfg, inFile, err));

        // Normal capture file after '--' still works
        QVERIFY2(parseAndValidate({QStringLiteral("ptyshark"), QStringLiteral("--"), QStringLiteral("-weird.pcap")},
                                  true, false, cfg, inFile, err),
                 qPrintable(err));
        QCOMPARE(cfg.mode, Ptyshark::RunMode::None);
        QCOMPARE(inFile, QStringLiteral("-weird.pcap"));
    }

    void testTlsKeylogSessionLifecycleAndParsing()
    {
        QCOMPARE(TlsKeylogSession::mergeNodeOptions(QString(), QStringLiteral("/run/user/1000/key.log")),
                 QStringLiteral("--tls-keylog=/run/user/1000/key.log"));
        QCOMPARE(TlsKeylogSession::mergeNodeOptions(QString(), QStringLiteral("/tmp/my keys/key.log")),
                 QStringLiteral("--tls-keylog=\"/tmp/my keys/key.log\""));
        QCOMPARE(TlsKeylogSession::mergeNodeOptions(
                     QStringLiteral("--max-old-space-size=4096 --tls-keylog=/old.log --trace-warnings"),
                     QStringLiteral("/new.log")),
                 QStringLiteral("--max-old-space-size=4096 --trace-warnings --tls-keylog=/new.log"));
        QCOMPARE(TlsKeylogSession::mergeNodeOptions(QStringLiteral("--tls-keylog /old.log --inspect"),
                                                    QStringLiteral("/new.log")),
                 QStringLiteral("--inspect --tls-keylog=/new.log"));

        QString cr;
        QVERIFY(!TlsKeylogSession::parseKeylogLine(QStringLiteral("# comment"), &cr));
        QVERIFY(!TlsKeylogSession::parseKeylogLine(QStringLiteral("   "), &cr));
        QVERIFY(!TlsKeylogSession::parseKeylogLine(QStringLiteral("UNKNOWN_LABEL 1234 5678"), &cr));
        QVERIFY(!TlsKeylogSession::parseKeylogLine(QStringLiteral("CLIENT_RANDOM nothex 1234567890abcdef"), &cr));

        const QString crHex = QStringLiteral("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef");
        const QString secHex = QStringLiteral("aabbccddeeff00112233445566778899aabbccddeeff00112233445566778899");
        QVERIFY(
            TlsKeylogSession::parseKeylogLine(QStringLiteral("CLIENT_RANDOM %1 %2").arg(crHex.toUpper(), secHex), &cr));
        QCOMPARE(cr, crHex);
        QVERIFY(TlsKeylogSession::parseKeylogLine(
            QStringLiteral("CLIENT_HANDSHAKE_TRAFFIC_SECRET %1 %2").arg(crHex, secHex), &cr));
        QCOMPARE(cr, crHex);

        TlsKeylogSession session;
        QString err;
        QVERIFY2(session.start(err), qPrintable(err));
        QVERIFY(session.isActive());
        const QString path = session.filePath();
        const QString dirPath = session.directoryPath();
        QVERIFY(QFileInfo::exists(path));
#ifndef _WIN32
        const QFileDevice::Permissions fPerms = QFileInfo(path).permissions();
        QVERIFY((fPerms & QFileDevice::ReadGroup) == 0);
        QVERIFY((fPerms & QFileDevice::WriteGroup) == 0);
        QVERIFY((fPerms & QFileDevice::ReadOther) == 0);
        QVERIFY((fPerms & QFileDevice::WriteOther) == 0);
#endif
        QProcessEnvironment baseEnv;
        baseEnv.insert(QStringLiteral("NODE_OPTIONS"), QStringLiteral("--enable-source-maps"));
        const QVariantMap overrides = session.childEnvironmentOverrides(baseEnv);
        QCOMPARE(overrides.value(QStringLiteral("SSLKEYLOGFILE")).toString(), path);
        QVERIFY(overrides.value(QStringLiteral("NODE_OPTIONS"))
                    .toString()
                    .contains(QStringLiteral("--enable-source-maps")));
        QVERIFY(overrides.value(QStringLiteral("NODE_OPTIONS")).toString().contains(QStringLiteral("--tls-keylog=")));

        QSignalSpy keySpy(&session, &TlsKeylogSession::keysUpdated);
        {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Append));
            f.write(QStringLiteral("# header\nCLIENT_RANDOM %1 %2\nCLIENT_TRAFFIC_SECRET_0 %1 %2\n")
                        .arg(crHex, secHex)
                        .toUtf8());
            f.close();
        }
        session.refresh();
        QCOMPARE(session.keyCount(), 2);
        QCOMPARE(session.clientRandoms(), QStringList({crHex}));
        QCOMPARE(keySpy.size(), 1);

        session.cleanup();
        QVERIFY(!session.isActive());
        QVERIFY(!QFileInfo::exists(path));
        QVERIFY(!QFileInfo::exists(dirPath));
    }

    void testRunSessionControllerAndWrapLayout()
    {
        QCOMPARE(RunSessionController::buildProcessFilterClause(4242),
                 QStringLiteral("(frame.process.pid == 4242 || frame.process.ppid == 4242)"));
        QCOMPARE(RunSessionController::buildProcessFilterClause({4242}, {0}, {}),
                 QStringLiteral("(frame.process.pid == 4242 || frame.process.ppid == 4242 || tcp.stream == 0)"));
        QCOMPARE(RunSessionController::buildProcessFilterClause({4242}, {3, 0, 3}, {2, 1}),
                 QStringLiteral("(frame.process.pid == 4242 || frame.process.ppid == 4242 || tcp.stream in {0, 3} || "
                                "udp.stream in {1, 2})"));
        QCOMPARE(
            RunSessionController::buildProcessFilterClause({200, 100, 200}, {5}, {}),
            QStringLiteral("(frame.process.pid in {100, 200} || frame.process.ppid in {100, 200} || tcp.stream == 5)"));
        QCOMPARE(RunSessionController::buildProcessFilterClause({}, {0}, {}), QStringLiteral("(tcp.stream == 0)"));
        QCOMPARE(RunSessionController::composeRunDisplayFilter(4242, true, QString()),
                 QStringLiteral("(frame.process.pid == 4242 || frame.process.ppid == 4242)"));
        QCOMPARE(RunSessionController::composeRunDisplayFilter(4242, true, QStringLiteral("http2 || dns")),
                 QStringLiteral("(frame.process.pid == 4242 || frame.process.ppid == 4242) && (http2 || dns)"));
        QCOMPARE(RunSessionController::composeRunDisplayFilter({4242}, {0}, {}, true, QStringLiteral("http2")),
                 QStringLiteral("(frame.process.pid == 4242 || frame.process.ppid == 4242 || tcp.stream == 0) && "
                                "(http2)"));
        QCOMPARE(RunSessionController::composeRunDisplayFilter(4242, false, QStringLiteral("http2")),
                 QStringLiteral("http2"));

        // Descendant parent PID collection: leaf children stay implicit via ppid == rootPid,
        // while intermediate parents with their own children (grandchild subtrees) are added.
        {
            QHash<qint64, QVector<qint64>> leafOnly;
            leafOnly.insert(100, {101, 102});
            QCOMPARE(RunSessionController::collectDescendantParentPidsFromMap(100, leafOnly), QVector<qint64>({100}));

            QHash<qint64, QVector<qint64>> deepTree;
            deepTree.insert(100, {101, 104});
            deepTree.insert(101, {102});
            deepTree.insert(102, {103});
            QCOMPARE(RunSessionController::collectDescendantParentPidsFromMap(100, deepTree),
                     QVector<qint64>({100, 101, 102}));

            // Cycle resilience & maxCount cap
            QHash<qint64, QVector<qint64>> cyclic;
            cyclic.insert(100, {101});
            cyclic.insert(101, {102, 100});
            cyclic.insert(102, {103});
            QCOMPARE(RunSessionController::collectDescendantParentPidsFromMap(100, cyclic, 2),
                     QVector<qint64>({100, 101}));
        }

        SettingsStore store;
        const QString base =
            store.buildPresetLayoutJson(Ptyshark::LayoutPreset::Auto, true, {}, QStringLiteral("packets"));
        const QString wrapped =
            store.wrapLayoutWithPane(base, QStringLiteral("process"), 0.66, QStringLiteral("process"));
        const QJsonObject obj = QJsonDocument::fromJson(wrapped.toUtf8()).object();
        QCOMPARE(obj.value(QStringLiteral("activePaneId")).toString(), QStringLiteral("process"));
        const QJsonObject rootNode = obj.value(QStringLiteral("root")).toObject();
        QCOMPARE(rootNode.value(QStringLiteral("orientation")).toString(), QStringLiteral("vertical"));
        const QJsonObject secondLeaf = rootNode.value(QStringLiteral("second")).toObject();
        QCOMPARE(secondLeaf.value(QStringLiteral("type")).toString(), QStringLiteral("leaf"));
        QCOMPARE(secondLeaf.value(QStringLiteral("currentPaneId")).toString(), QStringLiteral("process"));

        class StubRunHost final : public IRunSessionHost
        {
        public:
            QString activeFilter;
            QString lastReport;
            AppContext *appContext() override { return nullptr; }
            LiveCaptureController *liveCapture() override { return nullptr; }
            InterfaceListModel *interfaces() override { return nullptr; }
            bool applyDisplayFilter(const QString &f) override
            {
                activeFilter = f;
                return true;
            }
            QString displayFilter() const override { return activeFilter; }
            void report(const QString &msg) override { lastReport = msg; }
            void refreshTlsSecrets() override {}
            bool embedSecretsIntoFile(const QString &) override { return true; }
        };

        StubRunHost host;
        RunSessionController ctrl;
        ctrl.bindHost(&host);

        RunSessionConfig cfg;
        cfg.mode = Ptyshark::RunMode::Command;
        cfg.program = QStringLiteral("echo");
        cfg.arguments = {QStringLiteral("hello")};
        cfg.decryptEnabled = true;
        cfg.processFilterEnabled = true;
        cfg.skipLiveCapture = true;
        ctrl.configure(cfg);

        QVERIFY(ctrl.isActive());
        QCOMPARE(ctrl.commandDisplay(), QStringLiteral("echo hello"));
        QSignalSpy launchSpy(&ctrl, &RunSessionController::launchChildRequested);
        QVERIFY(ctrl.beginRun());
        QVERIFY(ctrl.decryptActive());
        QCOMPARE(ctrl.state(), Ptyshark::RunState::WaitingForCapture);
        QTRY_COMPARE(launchSpy.size(), 1);

        ctrl.notifyChildStarted(12345);
        QCOMPARE(ctrl.state(), Ptyshark::RunState::Running);
        QCOMPARE(ctrl.childPid(), qint64{12345});
        QVERIFY(!ctrl.canRerun());

        ctrl.notifyChildFinished(0);
        QCOMPARE(ctrl.state(), Ptyshark::RunState::Exited);
        QCOMPARE(ctrl.exitCode(), 0);
        QVERIFY(ctrl.canRerun());

        ctrl.cleanup();
        QVERIFY(!ctrl.decryptActive());
    }
};

QTEST_MAIN(TstPtysharkUnits)
#include "tst_ptyshark_units.moc"
