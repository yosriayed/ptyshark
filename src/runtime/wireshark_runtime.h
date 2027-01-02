// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>
#include <functional>

class WiresharkRuntime
{
public:
    WiresharkRuntime() = default;
    ~WiresharkRuntime();

    WiresharkRuntime(const WiresharkRuntime &) = delete;
    WiresharkRuntime &operator=(const WiresharkRuntime &) = delete;
    WiresharkRuntime(WiresharkRuntime &&) = delete;
    WiresharkRuntime &operator=(WiresharkRuntime &&) = delete;

    bool initialize(const char *executable, QString &errorOut,
                    const std::function<void(const QString &)> &onWarning = {}, bool enableColorFilters = true);
    bool isInitialized() const { return initialized_; }

    bool applyTlsKeylogFile(const QString &path, QString &errorOut);
    void restoreDefaultTlsKeylog();
    QString currentTlsKeylogFile() const { return activeTlsKeylogFile_; }

private:
    bool setPrefKeylog(const char *moduleName, const QString &path, QString &errorOut);

    bool initialized_ = false;
    QString initialTlsKeylogFile_;
    QString activeTlsKeylogFile_;
};
