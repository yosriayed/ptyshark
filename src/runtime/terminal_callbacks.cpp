// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "runtime/terminal_callbacks.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>

#include "fileset.h"
#include <ui/capture_info.h>
#include <ui/main_statusbar.h>
#include <ui/packet_list_utils.h>
#include <ui/progress_dlg.h>
#include <ui/qt/core/packet_list_record.h>
#include <ui/recent_utils.h>
#include <ui/simple_dialog.h>
#include <ui/ws_ui_util.h>
#include <wsutil/cmdarg_err.h>

struct progdlg {
    QString task;
    bool cancellable = false;
    bool *stopFlag = nullptr;
};

namespace
{

TerminalCallbackSink *g_terminalSink = nullptr;
int g_packetListFreezeDepth = 0;

void reportToSink(const char *format, va_list args)
{
    char *message = g_strdup_vprintf(format, args);
    if (g_terminalSink) {
        g_terminalSink->onTerminalReport(QString::fromUtf8(message));
    }
    g_free(message);
}

void terminal_cmdarg_err(const char *format, va_list args)
{
    if (g_terminalSink) {
        reportToSink(format, args);
    } else {
        stderr_cmdarg_err(format, args);
    }
}

void terminal_cmdarg_err_cont(const char *format, va_list args)
{
    if (g_terminalSink) {
        char *message = g_strdup_vprintf(format, args);
        const QString text = QString::fromUtf8(message).trimmed();
        g_free(message);
        if (!text.isEmpty()) {
            const QString current = g_terminalSink->terminalStatus();
            g_terminalSink->onTerminalReport(current.isEmpty() ? text : (current + QStringLiteral(" ") + text));
        }
    } else {
        stderr_cmdarg_err_cont(format, args);
    }
}

} // namespace

void setTerminalCallbackSink(TerminalCallbackSink *sink)
{
    const bool changed = (g_terminalSink != sink);
    g_terminalSink = sink;
    if ((!sink || changed) && g_packetListFreezeDepth > 0) {
        g_packetListFreezeDepth = 0;
        PacketListRecord::setDissectionPaused(false);
    }
}

void init_terminal_callbacks()
{
    cmdarg_err_init(terminal_cmdarg_err, terminal_cmdarg_err_cont);
}

extern "C" {
// File-set dialogs and persistent history are outside this read-only experiment.
void fileset_dlg_begin_add_file(void *) {}
void fileset_dlg_add_file(fileset_entry *, void *) {}
void fileset_dlg_end_add_file(void *) {}
void menu_recent_file_write_all(FILE *) {}
bool dfilter_recent_add(const char *)
{
    return false;
}
void dfilter_recent_write_all(FILE *) {}
void packets_bar_update()
{
    if (g_terminalSink) {
        g_terminalSink->onTerminalReport(
            QStringLiteral("Loading: %1 packets").arg(g_terminalSink->terminalPacketCount()));
    }
}
void packet_list_clear()
{
    if (g_terminalSink) {
        g_terminalSink->onTerminalPacketListClear();
    }
}
void packet_list_freeze()
{
    if (g_packetListFreezeDepth++ == 0) {
        PacketListRecord::setDissectionPaused(true);
    }
}
void packet_list_thaw()
{
    if (g_packetListFreezeDepth > 0 && --g_packetListFreezeDepth == 0) {
        PacketListRecord::setDissectionPaused(false);
        if (g_terminalSink) {
            g_terminalSink->onTerminalPacketListThawed();
        }
    }
}
void packet_list_queue_draw() {}
bool packet_list_select_row_from_data(frame_data *fdata)
{
    return g_terminalSink ? g_terminalSink->onTerminalSelectFrame(fdata) : false;
}
bool packet_list_select_finfo(field_info *fi)
{
    return g_terminalSink ? g_terminalSink->onTerminalSelectFieldInfo(fi) : false;
}
bool packet_list_multi_select_active()
{
    return false;
}
void packet_list_recent_write_all(FILE *) {}
void main_window_update() {}
void color_filter_add_cb(color_filter_t *, void *) {}
progdlg_t *create_progress_dlg(void *, const char *task, const char *item, bool, bool *stopFlag)
{
    QString title = (task && task[0] != '\0') ? QString::fromUtf8(task) : QStringLiteral("Loading");
    if (item && item[0] != '\0') {
        title += QLatin1Char(' ') + QString::fromUtf8(item);
    }
    auto *dlg = new progdlg{std::move(title), stopFlag != nullptr, stopFlag};
    if (g_terminalSink) {
        g_terminalSink->onTerminalProgressBegin(dlg->task, dlg->cancellable, stopFlag);
    }
    return dlg;
}
progdlg_t *delayed_create_progress_dlg(void *w, const char *t, const char *i, bool s, bool *stop, float progress)
{
    progdlg_t *dlg = create_progress_dlg(w, t, i, s, stop);
    update_progress_dlg(dlg, progress, nullptr);
    return dlg;
}
void update_progress_dlg(progdlg_t *dlg, float percentage, const char *status)
{
    if (!dlg) {
        return;
    }
    if (g_terminalSink) {
        const float clamped = std::clamp(percentage, 0.0f, 1.0f);
        const int percent = static_cast<int>(std::lround(clamped * 100.0f));
        g_terminalSink->onTerminalProgressUpdate(percent, status ? QString::fromUtf8(status) : QString());
    }
}
void destroy_progress_dlg(progdlg_t *dlg)
{
    if (!dlg) {
        return;
    }
    if (g_terminalSink) {
        g_terminalSink->onTerminalProgressEnd();
    }
    delete dlg;
}
void *simple_dialog(ESD_TYPE_E, int, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    reportToSink(format, args);
    va_end(args);
    return nullptr;
}
void *simple_dialog_async(ESD_TYPE_E, int, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    reportToSink(format, args);
    va_end(args);
    return nullptr;
}
char *simple_dialog_format_message(const char *msg)
{
    return g_strdup(msg);
}
void simple_message_box(ESD_TYPE_E, bool *, const char *, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    reportToSink(format, args);
    va_end(args);
}
void simple_error_message_box(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    reportToSink(format, args);
    va_end(args);
}
void vsimple_error_message_box(const char *format, va_list args)
{
    reportToSink(format, args);
}
void vsimple_warning_message_box(const char *format, va_list args)
{
    reportToSink(format, args);
}
void statusbar_push_temporary_msg(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    reportToSink(format, args);
    va_end(args);
}
void capture_info_ui_create(capture_info *, capture_session *) {}
void capture_info_ui_destroy(capture_info *) {}
void capture_info_ui_update(capture_info *) {}
}
