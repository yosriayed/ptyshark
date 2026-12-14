// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>

struct _frame_data;
struct field_info;

class TerminalCallbackSink
{
public:
    virtual ~TerminalCallbackSink() = default;

    virtual void onTerminalReport(const QString &message) = 0;
    virtual QString terminalStatus() const = 0;
    virtual unsigned terminalPacketCount() const = 0;
    virtual void onTerminalPacketListClear() = 0;
    virtual void onTerminalPacketListThawed() = 0;
    virtual bool onTerminalSelectFrame(struct _frame_data *fdata) = 0;
    virtual bool onTerminalSelectFieldInfo(struct field_info *fi) = 0;
};

void setTerminalCallbackSink(TerminalCallbackSink *sink);
void init_terminal_callbacks();
