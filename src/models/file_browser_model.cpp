// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "models/file_browser_model.h"
#include "core/path_utils.h"
#include "core/ptyshark_types.h"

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
    if (!index.isValid() || index.parent().isValid() || index.column() != 0) {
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
    return PathUtils::isCaptureFileName(fileName);
}

QString FileBrowserModel::formatFileSize(qint64 bytes)
{
    return Ptyshark::formatByteSize(bytes);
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
    return PathUtils::resolvePath(inputPath, currentDir_);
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

    const bool hasParentEntry = !cleanParent.isEmpty() && cleanParent != cleanCurrent;
    if (hasParentEntry) {
        nextEntries.push_back(FileBrowserEntry{
            QStringLiteral(".."),
            cleanParent,
            true,
            false,
            0,
            QStringLiteral("<DIR>"),
        });
    }

    for (const QFileInfo &fi : infoList) {
        const bool isDir = fi.isDir();
        const QString name = fi.fileName();
        const qint64 sz = isDir ? 0 : fi.size();
        nextEntries.push_back(FileBrowserEntry{
            isDir ? (name + QLatin1Char('/')) : name,
            QDir::cleanPath(fi.absoluteFilePath()),
            isDir,
            !isDir && isCaptureFileName(name),
            sz,
            isDir ? QStringLiteral("<DIR>") : formatFileSize(sz),
        });
    }

    std::sort(nextEntries.begin() + (hasParentEntry ? 1 : 0), nextEntries.end(),
              [](const FileBrowserEntry &a, const FileBrowserEntry &b) {
                  if (a.isDir != b.isDir) {
                      return a.isDir;
                  }
                  if (!a.isDir && a.isCapture != b.isCapture) {
                      return a.isCapture;
                  }
                  return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
              });

    const int prevCount = static_cast<int>(entries_.size());
    const bool dirChanged = (currentDir_ != cleanCurrent || parentDir_ != cleanParent);
    const bool hadError = !errorMessage_.isEmpty();

    beginResetModel();
    entries_ = std::move(nextEntries);
    currentDir_ = cleanCurrent;
    parentDir_ = cleanParent;
    errorMessage_.clear();
    endResetModel();

    if (hadError) {
        emit errorMessageChanged();
    }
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
