// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QString>
#include <QVector>
#include <QtQml/qqmlregistration.h>
#include <cstdint>

struct FileBrowserEntry {
    QString name;
    QString fullPath;
    bool isDir = false;
    bool isCapture = false;
    qint64 sizeBytes = 0;
    QString sizeFormatted;
};

class FileBrowserModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("FileBrowserModel is owned by CaptureController")
    Q_DISABLE_COPY_MOVE(FileBrowserModel)

    Q_PROPERTY(QString currentDir READ currentDir NOTIFY currentDirChanged FINAL)
    Q_PROPERTY(QString parentDir READ parentDir NOTIFY currentDirChanged FINAL)
    Q_PROPERTY(bool canGoUp READ canGoUp NOTIFY currentDirChanged FINAL)
    Q_PROPERTY(int count READ count NOTIFY countChanged FINAL)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged FINAL)

public:
    enum class Role : int {
        Name = Qt::UserRole + 1,
        FullPath,
        IsDir,
        IsCapture,
        SizeBytes,
        SizeFormatted,
    };
    Q_ENUM(Role)

    explicit FileBrowserModel(QObject *parent = nullptr);
    ~FileBrowserModel() override = default;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString currentDir() const { return currentDir_; }
    QString parentDir() const { return parentDir_; }
    bool canGoUp() const { return !parentDir_.isEmpty() && parentDir_ != currentDir_; }
    int count() const { return static_cast<int>(entries_.size()); }
    QString errorMessage() const { return errorMessage_; }

    Q_INVOKABLE bool navigateTo(const QString &path);
    Q_INVOKABLE bool goUp();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE QString resolvePath(const QString &inputPath) const;
    Q_INVOKABLE bool isDirectory(const QString &path) const;
    Q_INVOKABLE bool fileExists(const QString &path) const;
    Q_INVOKABLE QString defaultSaveFilename(const QString &currentName, bool isLive) const;

    static bool isCaptureFileName(const QString &fileName);
    static QString formatFileSize(qint64 bytes);

signals:
    void currentDirChanged();
    void countChanged();
    void errorMessageChanged();

private:
    void setErrorMessage(const QString &msg);

    QString currentDir_;
    QString parentDir_;
    QString errorMessage_;
    QVector<FileBrowserEntry> entries_;
};
