// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>

namespace PtysharkApp
{

QString appVersion();
QString appDisplayVersion();
QString wiresharkVersion();
QString wiresharkCompileVersion();
QString wiresharkVcsVersion();
QString wiresharkShortLabel();
QString versionHeadline();
QString versionSummary();
QString versionShortSummary();

void initVersionInfo();
void printVersion();

} // namespace PtysharkApp
