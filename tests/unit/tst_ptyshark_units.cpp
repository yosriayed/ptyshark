// SPDX-License-Identifier: GPL-2.0-or-later
#include <config.h>

#include <QAbstractItemModelTester>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QtTest>

#include <QmlTui/Core/Primitives/Color.h>
#include <QmlTui/Core/Primitives/TerminalCapabilities.h>
#include <QmlTui/Core/Primitives/TextGridBuffer.h>

#include "models/file_browser_model.h"
#include "models/follow_stream_model.h"
#include "models/packet_bytes_controller.h"
#include "models/tui_packet_colorizer.h"
#include "services/packet_search_controller.h"
#include "services/settings_store.h"
#include "services/traffic_telemetry.h"
#include "views/activity_sparkline.h"
#include "views/dim_scrim.h"
#include "views/packet_bytes_view.h"
#include "app/app_context.h"
#include "app/version_info.h"
#include "core/ptyshark_types.h"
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

        // Oversized wire length (start + length > INT_MAX) must not overflow signed int.
        ctrl.selectByteAndField(5, 4, (std::numeric_limits<int>::max)());
        QCOMPARE(ctrl.selectedByte(), 5);
        ctrl.selectField(4, (std::numeric_limits<int>::max)());
        QCOMPARE(ctrl.selectedByte(), 5);

        ctrl.clear();
        QCOMPARE(ctrl.byteCount(), 0);
        QCOMPARE(ctrl.fieldStart(), -1);
        QCOMPARE(ctrl.fieldLength(), 0);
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
        // CLI color-mode override updates in-memory state without persisting
        store.applyCliColorMode(Ptyshark::ColorMode::Off);
        QCOMPARE(store.colorMode(), Ptyshark::ColorMode::Off);
        store.flush();
        QVERIFY(!QFile::exists(iniPath));

        store.setTheme(Ptyshark::ThemeId::WiresharkLight);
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

        // Unsupported schema_version is ignored completely
        if (!badFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            QFAIL("Failed to open temporary settings file for schema version test");
        }
        badFile.write("[General]\nschema_version=42\ntheme=ws-dark\ncolor_mode=off\n");
        badFile.close();

        SettingsStore store4;
        store4.setSettingsPathOverride(iniPath);
        store4.load();
        QCOMPARE(store4.theme(), Ptyshark::ThemeId::Terminal);
        QCOMPARE(store4.colorMode(), Ptyshark::ColorMode::Auto);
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

        // Selecting a sparkline with default/transparent selectedColor preserves tier colors.
        spark.setSelected(true);
        spark.setSelectedColor(qmltui::Color::transparent());
        buf.clear();
        spark.renderInto(buf, 1, 0, qmltui::ClipRect{1, 0, 5, 1});
        QCOMPARE(buf.cellAt(2, 0).fgColor, lowCol.paintedArgb32());
        QCOMPARE(buf.cellAt(5, 0).fgColor, critCol.paintedArgb32());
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
        sources.push_back(DataSourceBuffer{QStringLiteral("Frame"), QByteArray("AAAA"), nullptr});
        sources.push_back(DataSourceBuffer{QStringLiteral("Decompressed"), QByteArray("HELLO WORLD"), nullptr});
        ctrl.setDataSources(std::move(sources));

        QCOMPARE(ctrl.dataSourceCount(), 2);
        QCOMPARE(ctrl.activeDataSourceIndex(), 0);
        QCOMPARE(ctrl.activeDataSourceName(), QStringLiteral("Frame"));
        QCOMPARE(ctrl.byteCount(), 4);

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
        http2Payload.filter = QStringLiteral("http2.streamid eq 3");
        http2Payload.truncated = true;
        http2Payload.maxLines = 5000;
        http2Payload.lines = lines;
        model.applyPayload(http2Payload);
        QVERIFY(model.truncated());
        QVERIFY(model.canLoadMore());
        QCOMPARE(model.maxLines(), 5000);
        QCOMPARE(model.defaultExportFilename(), QStringLiteral("http-2-stream-3.txt"));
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
};

QTEST_MAIN(TstPtysharkUnits)
#include "tst_ptyshark_units.moc"
