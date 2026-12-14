// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <config.h>

#include <QString>
#include <epan/cfile.h>

class TerminalCallbackSink;

class WiresharkRuntime
{
public:
    WiresharkRuntime() = default;
    ~WiresharkRuntime();

    WiresharkRuntime(const WiresharkRuntime &) = delete;
    WiresharkRuntime &operator=(const WiresharkRuntime &) = delete;
    WiresharkRuntime(WiresharkRuntime &&) = delete;
    WiresharkRuntime &operator=(WiresharkRuntime &&) = delete;

    bool initialize(const char *executable, capture_file *capture, TerminalCallbackSink *sink, QString &errorOut);
    void cleanupCaptureFile(capture_file *capture);
    bool isInitialized() const { return initialized_; }

private:
    bool initialized_ = false;
    bool captureFileCleaned_ = false;
    capture_file *boundCapture_ = nullptr;
};
