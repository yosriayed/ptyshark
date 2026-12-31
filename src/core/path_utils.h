// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>

namespace PathUtils
{

QString expandHome(const QString &inputPath);
QString resolvePath(const QString &inputPath, const QString &baseDir = QString());
QString cleanAbsolutePath(const QString &inputPath);
bool isCaptureFileName(const QString &fileName);
QString defaultSaveFilename(const QString &currentName, bool isLive);

} // namespace PathUtils
