// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "capture_controller.h"
#include <ui/packet_list_utils.h>
#include <ui/progress_dlg.h>
#include <ui/simple_dialog.h>
#include <ui/main_statusbar.h>
#include <ui/ws_ui_util.h>
#include <cstdarg>
#include "fileset.h"
#include <ui/recent_utils.h>
#include <ui/capture_info.h>
#include <ui/iface_toolbar.h>
#include <wsutil/cmdarg_err.h>
#include <QCoreApplication>
#include <QEventLoop>

struct progdlg {
    QString task;
};

static void report(const char *format, va_list args)
{
    char *message = g_strdup_vprintf(format, args);
    if (terminalController) terminalController->report(QString::fromUtf8(message));
    g_free(message);
}

void init_terminal_callbacks()
{
    cmdarg_err_init(stderr_cmdarg_err, stderr_cmdarg_err_cont);
}

extern "C" {
// File-set dialogs and persistent history are outside this read-only experiment.
void fileset_dlg_begin_add_file(void *) { }
void fileset_dlg_add_file(fileset_entry *, void *) { }
void fileset_dlg_end_add_file(void *) { }
void menu_recent_file_write_all(FILE *) { }
bool dfilter_recent_add(const char *) { return false; }
void dfilter_recent_write_all(FILE *) { }
void packets_bar_update() {
    if (terminalController) terminalController->report(QString("Loading: %1 packets").arg(terminalController->capture()->count));
}
void packet_list_clear() {
    if (terminalController) {
        terminalController->clearSelection();
        terminalController->packetSource().clear();
    }
}
void packet_list_freeze() { }
void packet_list_thaw() {
    if (terminalController) {
        terminalController->packetProxy().flushVisibleRows();
    }
}
void packet_list_queue_draw() { }
bool packet_list_select_row_from_data(frame_data *) { return false; }
bool packet_list_select_finfo(field_info *) { return false; }
bool packet_list_multi_select_active() { return false; }
void packet_list_recent_write_all(FILE *) { }
void main_window_update() { }
void color_filter_add_cb(color_filter_t *, void *) { }
progdlg_t *create_progress_dlg(void *, const char *task, const char *, bool, bool *) {
    auto *dlg = new progdlg{QString::fromUtf8(task ? task : "Loading")};
    if (terminalController) terminalController->report(dlg->task);
    return dlg;
}
progdlg_t *delayed_create_progress_dlg(void *w, const char *t, const char *i, bool s, bool *stop, float) {
    return create_progress_dlg(w, t, i, s, stop);
}
void update_progress_dlg(progdlg_t *dlg, float, const char *status) {
    if (!dlg) return;
    if (terminalController) terminalController->report(dlg->task + QStringLiteral(": ") + QString::fromUtf8(status ? status : ""));
    // Paint progress without dispatching terminal input or capture pipe activity
    // while the capture file is being read or retapped.
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents | QEventLoop::ExcludeSocketNotifiers);
}
void destroy_progress_dlg(progdlg_t *dlg) { delete dlg; }
void *simple_dialog(ESD_TYPE_E, int, const char *format, ...) {
    va_list args; va_start(args, format); report(format, args); va_end(args); return nullptr;
}
void *simple_dialog_async(ESD_TYPE_E, int, const char *format, ...) {
    va_list args; va_start(args, format); report(format, args); va_end(args); return nullptr;
}
char *simple_dialog_format_message(const char *msg) { return g_strdup(msg); }
void simple_message_box(ESD_TYPE_E, bool *, const char *, const char *format, ...) {
    va_list args; va_start(args, format); report(format, args); va_end(args);
}
void simple_error_message_box(const char *format, ...) {
    va_list args; va_start(args, format); report(format, args); va_end(args);
}
void vsimple_error_message_box(const char *format, va_list args) { report(format, args); }
void vsimple_warning_message_box(const char *format, va_list args) { report(format, args); }
void statusbar_push_temporary_msg(const char *format, ...) {
    va_list args; va_start(args, format); report(format, args); va_end(args);
}
void capture_info_ui_create(capture_info *, capture_session *) { }
void capture_info_ui_destroy(capture_info *) { }
void capture_info_ui_update(capture_info *) { }
}
