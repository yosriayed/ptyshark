// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/path_utils.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>

namespace PathUtils
{

QString expandHome(const QString &inputPath)
{
    const QString trimmed = inputPath.trimmed();
    if (trimmed == QLatin1String("~")) {
        return QDir::homePath();
    }
    if (trimmed.startsWith(QLatin1String("~/")) || trimmed.startsWith(QLatin1String("~\\"))) {
        return QDir::homePath() + trimmed.mid(1);
    }
    return trimmed;
}

QString resolvePath(const QString &inputPath, const QString &baseDir)
{
    const QString expanded = expandHome(inputPath);
    if (expanded.isEmpty()) {
        return baseDir.isEmpty() ? QDir::currentPath() : baseDir;
    }
    const QFileInfo fi(expanded);
    if (fi.isRelative()) {
        const QDir base(baseDir.isEmpty() ? QDir::currentPath() : baseDir);
        return QDir::cleanPath(base.filePath(expanded));
    }
    return QDir::cleanPath(fi.absoluteFilePath());
}

QString cleanAbsolutePath(const QString &inputPath)
{
    const QString expanded = expandHome(inputPath);
    if (expanded.isEmpty()) {
        return QString();
    }
    return QDir::cleanPath(QFileInfo(expanded).absoluteFilePath());
}

bool isCaptureFileName(const QString &fileName)
{
    QString lower = fileName.toLower();
    if (lower.endsWith(QLatin1String(".gz"))) {
        lower.chop(3);
    } else if (lower.endsWith(QLatin1String(".zst"))) {
        lower.chop(4);
    } else if (lower.endsWith(QLatin1String(".lz4"))) {
        lower.chop(4);
    }
    return lower.endsWith(QLatin1String(".pcapng")) || lower.endsWith(QLatin1String(".pcap")) ||
           lower.endsWith(QLatin1String(".cap")) || lower.endsWith(QLatin1String(".snoop")) ||
           lower.endsWith(QLatin1String(".erf")) || lower.endsWith(QLatin1String(".ntar")) ||
           lower.endsWith(QLatin1String(".dmp"));
}

QString defaultSaveFilename(const QString &currentName, bool isLive)
{
    if (isLive || currentName.isEmpty() || currentName.startsWith(QLatin1String("live:"))) {
        const QString stamp = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmss"));
        return QStringLiteral("capture-%1.pcapng").arg(stamp);
    }
    const QFileInfo fi(currentName);
    const QString base = fi.completeBaseName();
    if (base.isEmpty()) {
        return QStringLiteral("capture.pcapng");
    }
    return base + QStringLiteral("-export.pcapng");
}

} // namespace PathUtils
