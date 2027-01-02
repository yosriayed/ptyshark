// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "runtime/wireshark_runtime.h"
#include "runtime/terminal_callbacks.h"

#include <QScopeGuard>

#include <app/application_flavor.h>
#include <epan/color_filters.h>
#include <epan/epan.h>
#include <epan/prefs-int.h>
#include <epan/prefs.h>
#include <epan/proto.h>
#include <epan/timestamp.h>
#include <ui/alert_box.h>
#include <ui/qt/core/packet_list_record.h>
#include <ui/recent.h>
#include <wiretap/wtap.h>
#include <wsutil/filesystem.h>
#include <wsutil/privileges.h>
#include <wsutil/wslog.h>

bool WiresharkRuntime::initialize(const char *executable, QString &errorOut,
                                  const std::function<void(const QString &)> &onWarning, bool enableColorFilters)
{
    if (initialized_) {
        return true;
    }

    errorOut.clear();

    bool progdirsInit = false;
    bool wtapInit = false;
    auto rollback = qScopeGuard([&] {
        if (wtapInit) {
            wtap_cleanup();
        }
        if (progdirsInit) {
            free_progdirs();
        }
    });

    ws_log_init(nullptr, "ptyshark");
    init_process_policies();
    relinquish_special_privs_perm();
    if (char *error = configuration_init(executable, "wireshark")) {
        errorOut = QString::fromUtf8(error);
        g_free(error);
        return false;
    }
    progdirsInit = true;

    init_terminal_callbacks();
    init_report_alert_box("ptyshark");

    const file_extension_info *extensions = nullptr;
    unsigned count = 0;
    application_file_extensions(&extensions, &count);
    wtap_init(true, application_configuration_environment_prefix(), extensions, count);
    wtapInit = true;

    epan_app_data_t app = {};
    app.env_var_prefix = application_configuration_environment_prefix();
    app.col_fmt = application_columns();
    app.num_cols = application_num_columns();
    app.register_func = register_all_protocols;
    app.handoff_func = register_all_protocol_handoffs;
    if (!epan_init(nullptr, nullptr, true, &app)) {
        errorOut = QStringLiteral("Cannot initialize dissection engine");
        return false;
    }

    epan_load_settings();
    prefs_apply_all();

    auto readKeylogPref = [](const char *moduleName) -> QString {
        module_t *mod = prefs_find_module(moduleName);
        if (!mod) {
            return QString();
        }
        pref_t *pref = prefs_find_preference(mod, "keylog_file");
        if (!pref) {
            return QString();
        }
        const int type = prefs_get_type(pref);
        if (type != PREF_OPEN_FILENAME && type != PREF_SAVE_FILENAME && type != PREF_STRING) {
            return QString();
        }
        const char *val = prefs_get_string_value(pref, pref_current);
        return val ? QString::fromUtf8(val) : QString();
    };
    initialTlsKeylogFile_ = readKeylogPref("tls");
    activeTlsKeylogFile_ = initialTlsKeylogFile_;

    recent_init();
    recent.packet_list_colorize = enableColorFilters;
    recent.aggregation_view = false;
    timestamp_set_type(TS_RELATIVE);
    timestamp_set_precision(TS_PREC_AUTO);
    timestamp_set_seconds_type(TS_SECONDS_DEFAULT);

    if (enableColorFilters) {
        char *colorError = nullptr;
        if (!color_filters_init(&colorError, nullptr, application_configuration_environment_prefix())) {
            if (onWarning && colorError) {
                onWarning(QString::fromUtf8(colorError));
            }
            g_free(colorError);
        }
    }

    PacketListRecord::setMaxCache(prefs.gui_packet_list_cached_rows_max);

    initialized_ = true;
    rollback.dismiss();
    return true;
}

WiresharkRuntime::~WiresharkRuntime()
{
    setTerminalCallbackSink(nullptr);
    if (!initialized_) {
        return;
    }
    recent_cleanup();
    epan_cleanup();
    wtap_cleanup();
    free_progdirs();
    initialized_ = false;
}

bool WiresharkRuntime::setPrefKeylog(const char *moduleName, const QString &path, QString &errorOut)
{
    if (!initialized_) {
        errorOut = QStringLiteral("Wireshark runtime is not initialized");
        return false;
    }
    if (!prefs_find_module(moduleName)) {
        return true;
    }
    QByteArray arg = QByteArray(moduleName) + ".keylog_file:" + path.toUtf8();
    char *err = nullptr;
    const prefs_set_pref_e res = prefs_set_pref(arg.data(), &err);
    if (res != PREFS_SET_OK) {
        errorOut = err ? QString::fromUtf8(err)
                       : QStringLiteral("Failed to configure %1.keylog_file").arg(QString::fromLatin1(moduleName));
        g_free(err);
        return false;
    }
    g_free(err);
    return true;
}

bool WiresharkRuntime::applyTlsKeylogFile(const QString &path, QString &errorOut)
{
    errorOut.clear();
    if (!setPrefKeylog("tls", path, errorOut)) {
        return false;
    }
    prefs_apply_all();
    activeTlsKeylogFile_ = path;
    return true;
}

void WiresharkRuntime::restoreDefaultTlsKeylog()
{
    if (!initialized_) {
        return;
    }
    QString ignored;
    (void)setPrefKeylog("tls", initialTlsKeylogFile_, ignored);
    prefs_apply_all();
    activeTlsKeylogFile_ = initialTlsKeylogFile_;
}
