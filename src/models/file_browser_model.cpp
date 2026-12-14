// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "models/file_browser_model.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <algorithm>

FileBrowserModel::FileBrowserModel(QObject *parent) : QAbstractListModel(parent) {}

int FileBrowserModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(entries_.size());
}

QVariant FileBrowserModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.parent().isValid()) {
        return QVariant();
    }
    const int row = index.row();
    if (row < 0 || row >= entries_.size()) {
        return QVariant();
    }
    const FileBrowserEntry &entry = entries_.at(row);
    switch (role) {
    case Qt::DisplayRole:
    case static_cast<int>(Role::Name):
        return entry.name;
    case static_cast<int>(Role::FullPath):
        return entry.fullPath;
    case static_cast<int>(Role::IsDir):
        return entry.isDir;
    case static_cast<int>(Role::IsCapture):
        return entry.isCapture;
    case static_cast<int>(Role::SizeBytes):
        return entry.sizeBytes;
    case static_cast<int>(Role::SizeFormatted):
        return entry.sizeFormatted;
    default:
        return QVariant();
    }
}

QHash<int, QByteArray> FileBrowserModel::roleNames() const
{
    static const QHash<int, QByteArray> roles = {
        {static_cast<int>(Role::Name), "name"},           {static_cast<int>(Role::FullPath), "fullPath"},
        {static_cast<int>(Role::IsDir), "isDir"},         {static_cast<int>(Role::IsCapture), "isCapture"},
        {static_cast<int>(Role::SizeBytes), "sizeBytes"}, {static_cast<int>(Role::SizeFormatted), "sizeFormatted"},
    };
    return roles;
}

bool FileBrowserModel::isCaptureFileName(const QString &fileName)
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

QString FileBrowserModel::formatFileSize(qint64 bytes)
{
    if (bytes < 0) {
        return QString();
    }
    if (bytes < 1024) {
        return QStringLiteral("%1 B").arg(bytes);
    }
    if (bytes < 1024 * 1024) {
        return QStringLiteral("%1 KiB").arg(bytes / 1024.0, 0, 'f', 1);
    }
    if (bytes < 1024LL * 1024 * 1024) {
        return QStringLiteral("%1 MiB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
    }
    return QStringLiteral("%1 GiB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

void FileBrowserModel::setErrorMessage(const QString &msg)
{
    if (errorMessage_ != msg) {
        errorMessage_ = msg;
        emit errorMessageChanged();
    }
}

QString FileBrowserModel::resolvePath(const QString &inputPath) const
{
    QString trimmed = inputPath.trimmed();
    if (trimmed.isEmpty()) {
        return currentDir_.isEmpty() ? QDir::currentPath() : currentDir_;
    }
    if (trimmed == QLatin1String("~")) {
        trimmed = QDir::homePath();
    } else if (trimmed.startsWith(QLatin1String("~/")) || trimmed.startsWith(QLatin1String("~\\"))) {
        trimmed = QDir::homePath() + trimmed.mid(1);
    }
    const QFileInfo fi(trimmed);
    if (fi.isRelative()) {
        const QDir base(currentDir_.isEmpty() ? QDir::currentPath() : currentDir_);
        return QDir::cleanPath(base.filePath(trimmed));
    }
    return QDir::cleanPath(fi.absoluteFilePath());
}

bool FileBrowserModel::isDirectory(const QString &path) const
{
    const QString resolved = resolvePath(path);
    return QFileInfo(resolved).isDir();
}

bool FileBrowserModel::fileExists(const QString &path) const
{
    const QString resolved = resolvePath(path);
    const QFileInfo fi(resolved);
    return fi.exists() && fi.isFile();
}

QString FileBrowserModel::defaultSaveFilename(const QString &currentName, bool isLive) const
{
    if (isLive || currentName.isEmpty() || currentName.startsWith(QLatin1String("live:"))) {
        const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
        return QStringLiteral("capture-%1.pcapng").arg(stamp);
    }
    const QFileInfo fi(currentName);
    const QString base = fi.completeBaseName();
    if (base.isEmpty()) {
        return QStringLiteral("capture.pcapng");
    }
    return base + QStringLiteral("-export.pcapng");
}

bool FileBrowserModel::navigateTo(const QString &path)
{
    const QString resolved = resolvePath(path);
    QFileInfo targetInfo(resolved);
    QDir dir(targetInfo.isFile() ? targetInfo.absolutePath() : resolved);
    if (!dir.exists() || !dir.isReadable()) {
        setErrorMessage(QStringLiteral("Directory not readable: %1").arg(resolved));
        return false;
    }

    const QString cleanCurrent = QDir::cleanPath(dir.absolutePath());
    QDir parent(cleanCurrent);
    QString cleanParent;
    if (parent.cdUp()) {
        cleanParent = QDir::cleanPath(parent.absolutePath());
    }

    const QFileInfoList infoList =
        dir.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot | QDir::Readable, QDir::NoSort);

    QVector<FileBrowserEntry> nextEntries;
    nextEntries.reserve(infoList.size() + 1);

    if (!cleanParent.isEmpty() && cleanParent != cleanCurrent) {
        nextEntries.push_back(FileBrowserEntry{
            QStringLiteral(".."),
            cleanParent,
            true,
            false,
            0,
            QStringLiteral("<DIR>"),
        });
    }

    QVector<FileBrowserEntry> items;
    items.reserve(infoList.size());
    for (const QFileInfo &fi : infoList) {
        const bool isDir = fi.isDir();
        const QString name = fi.fileName();
        items.push_back(FileBrowserEntry{
            isDir ? (name + QLatin1Char('/')) : name,
            QDir::cleanPath(fi.absoluteFilePath()),
            isDir,
            !isDir && isCaptureFileName(name),
            isDir ? 0 : fi.size(),
            isDir ? QStringLiteral("<DIR>") : formatFileSize(fi.size()),
        });
    }

    std::sort(items.begin(), items.end(), [](const FileBrowserEntry &a, const FileBrowserEntry &b) {
        if (a.isDir != b.isDir) {
            return a.isDir;
        }
        if (!a.isDir && a.isCapture != b.isCapture) {
            return a.isCapture;
        }
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });

    for (auto &item : items) {
        nextEntries.push_back(std::move(item));
    }

    const int prevCount = static_cast<int>(entries_.size());
    beginResetModel();
    entries_ = std::move(nextEntries);
    endResetModel();

    setErrorMessage(QString());
    const bool dirChanged = (currentDir_ != cleanCurrent || parentDir_ != cleanParent);
    currentDir_ = cleanCurrent;
    parentDir_ = cleanParent;
    if (dirChanged) {
        emit currentDirChanged();
    }
    if (prevCount != static_cast<int>(entries_.size())) {
        emit countChanged();
    }
    return true;
}

bool FileBrowserModel::goUp()
{
    if (!canGoUp()) {
        return false;
    }
    return navigateTo(parentDir_);
}

void FileBrowserModel::refresh()
{
    navigateTo(currentDir_.isEmpty() ? QDir::currentPath() : currentDir_);
}
