// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QProcessEnvironment>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTimer>
#include <QVariantMap>
#include <memory>

class TlsKeylogSession : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TlsKeylogSession)

public:
    explicit TlsKeylogSession(QObject *parent = nullptr);
    ~TlsKeylogSession() override;

    bool start(QString &errorOut);
    void startWatching(int intervalMs = 250);
    void stopWatching();
    void cleanup();
    void refresh();

    bool isActive() const { return !filePath_.isEmpty(); }
    QString filePath() const { return filePath_; }
    QString directoryPath() const { return tempDir_ ? tempDir_->path() : QString(); }
    int keyCount() const { return keyCount_; }
    QStringList clientRandoms() const { return clientRandoms_; }

    QVariantMap
    childEnvironmentOverrides(const QProcessEnvironment &baseEnv = QProcessEnvironment::systemEnvironment()) const;
    QProcessEnvironment
    buildChildProcessEnvironment(const QProcessEnvironment &baseEnv = QProcessEnvironment::systemEnvironment()) const;

    static QString mergeNodeOptions(const QString &existing, const QString &keylogPath);
    static bool parseKeylogLine(QStringView line, QString *clientRandomOut = nullptr);

signals:
    void keysUpdated();

private:
    QString preferredRuntimeBaseDir() const;

    std::unique_ptr<QTemporaryDir> tempDir_;
    QString filePath_;
    qint64 readOffset_ = 0;
    QByteArray partialLine_;
    int keyCount_ = 0;
    QStringList clientRandoms_;
    QSet<QString> seenClientRandoms_;
    QTimer watchTimer_;
};
