// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "app/version_info.h"
#include "ptyshark_version.h"

#include <QByteArray>
#include <cstdio>

#include <app/application_flavor.h>
#include <epan/epan.h>
#include <wsutil/feature_list.h>
#include <wsutil/version_info.h>

namespace
{

void gatherTuiCompileInfo(feature_list l)
{
    epan_gather_compile_info(l);
    with_feature(l, "Wireshark %s", application_version());
    with_feature(l, "Qt %s", QT_VERSION_STR);
    const QByteArray qmltuiVer(PTYSHARK_QMLTUI_VERSION);
    if (!qmltuiVer.isEmpty()) {
        with_feature(l, "QmlTui %s", qmltuiVer.constData());
    }
}

void gatherTuiRuntimeInfo(feature_list l)
{
    epan_gather_runtime_info(l);
    with_feature(l, "libwireshark %s", epan_get_version());
    with_feature(l, "Qt %s", qVersion());
}

QString wiresharkVcsDetail()
{
    const QString compileVer = QString::fromUtf8(application_version()).trimmed();
    const QString shortVcs = QString::fromUtf8(application_get_vcs_version_info_short()).trimmed();
    if (shortVcs.isEmpty() || shortVcs == compileVer || shortVcs == (QLatin1Char('v') + compileVer) ||
        shortVcs.startsWith(QLatin1Char('v') + compileVer + QStringLiteral("-0-g")) ||
        shortVcs.contains(QStringLiteral("Unknown"), Qt::CaseInsensitive)) {
        return QString();
    }
    return shortVcs;
}

const char *ptysharkVersionSuffix()
{
    static const QByteArray suffix = [] {
        QString headline = PtysharkApp::versionHeadline();
        const QString prefix = QStringLiteral("ptyshark ");
        if (headline.startsWith(prefix)) {
            headline.remove(0, prefix.size());
        }
        return headline.toUtf8();
    }();
    return suffix.constData();
}

} // namespace

namespace PtysharkApp
{

QString appVersion()
{
    return QStringLiteral(PTYSHARK_VERSION);
}

QString appDisplayVersion()
{
    const QString base = appVersion();
    const QString gitDesc = QStringLiteral(PTYSHARK_GIT_DESCRIBE).trimmed();
    if (gitDesc.isEmpty()) {
        return base;
    }
    if (gitDesc.startsWith(QLatin1Char('v') + base + QLatin1Char('-'))) {
        return gitDesc.mid(1);
    }
    if (gitDesc.startsWith(base + QLatin1Char('-'))) {
        return gitDesc;
    }
    return QStringLiteral("%1+%2").arg(base, gitDesc);
}

QString wiresharkVersion()
{
    return QString::fromUtf8(epan_get_version());
}

QString wiresharkCompileVersion()
{
    return QString::fromUtf8(application_version());
}

QString wiresharkVcsVersion()
{
    return QString::fromUtf8(application_get_vcs_version_info());
}

QString wiresharkShortLabel()
{
    const QString compileVer = wiresharkCompileVersion();
    const QString runtimeVer = wiresharkVersion();
    const QString detail = wiresharkVcsDetail();
    QString label = QStringLiteral("Wireshark %1").arg(compileVer);
    if (!detail.isEmpty()) {
        label += QStringLiteral(" (%1)").arg(detail);
    }
    if (!runtimeVer.isEmpty() && runtimeVer != compileVer) {
        label += QStringLiteral(" [runtime %1]").arg(runtimeVer);
    }
    return label;
}

QString versionHeadline()
{
    const QString compileVer = wiresharkCompileVersion();
    const QString runtimeVer = wiresharkVersion();
    const QString detail = wiresharkVcsDetail();
    QString wsInfo = QStringLiteral("Wireshark %1").arg(compileVer);
    if (!detail.isEmpty()) {
        wsInfo += QStringLiteral(", %1").arg(detail);
    }
    if (!runtimeVer.isEmpty() && runtimeVer != compileVer) {
        wsInfo += QStringLiteral("; runtime libwireshark %1").arg(runtimeVer);
    }
    return QStringLiteral("ptyshark %1 (%2)").arg(appDisplayVersion(), wsInfo);
}

QString versionSummary()
{
    return QStringLiteral("ptyshark %1 · %2").arg(appDisplayVersion(), wiresharkShortLabel());
}

QString versionShortSummary()
{
    return QStringLiteral("ptyshark %1, Wireshark %2").arg(appDisplayVersion(), wiresharkVersion());
}

void initVersionInfo()
{
    static bool initialized = false;
    if (initialized) {
        return;
    }
    initialized = true;
    ws_init_version_info("ptyshark", "ptyshark", ptysharkVersionSuffix, gatherTuiCompileInfo, gatherTuiRuntimeInfo);
}

void printVersion()
{
    GString *comp = get_compiled_version_info(gatherTuiCompileInfo);
    GString *runtime = get_runtime_version_info(gatherTuiRuntimeInfo);
    std::printf("%s\n\n"
                "Licensed under the terms of the GNU General Public License (version 2 or later).\n"
                "Independent community project, not affiliated with the Wireshark Foundation.\n"
                "Uses Wireshark libraries: %s\n"
                "There is NO WARRANTY; not even for MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.\n\n"
                "%s\n"
                "%s",
                qPrintable(versionHeadline()), get_copyright_info(), comp->str, runtime->str);
    g_string_free(comp, TRUE);
    g_string_free(runtime, TRUE);
}

} // namespace PtysharkApp
