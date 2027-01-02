// SPDX-License-Identifier: GPL-2.0-or-later
#include "services/tls_keylog_session.h"

#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>

#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace
{

bool isKnownKeylogLabel(QStringView label)
{
    return label == QLatin1String("RSA") || label == QLatin1String("CLIENT_RANDOM") ||
           label == QLatin1String("CLIENT_EARLY_TRAFFIC_SECRET") ||
           label == QLatin1String("CLIENT_HANDSHAKE_TRAFFIC_SECRET") ||
           label == QLatin1String("SERVER_HANDSHAKE_TRAFFIC_SECRET") ||
           label == QLatin1String("CLIENT_TRAFFIC_SECRET_0") || label == QLatin1String("SERVER_TRAFFIC_SECRET_0") ||
           label == QLatin1String("EARLY_EXPORTER_SECRET") || label == QLatin1String("EXPORTER_SECRET");
}

bool isHexToken(QStringView token, qsizetype minLen, qsizetype maxLen)
{
    if (token.size() < minLen || token.size() > maxLen || (token.size() % 2) != 0) {
        return false;
    }
    for (const QChar ch : token) {
        const ushort u = ch.unicode();
        const bool isHex = (u >= '0' && u <= '9') || (u >= 'a' && u <= 'f') || (u >= 'A' && u <= 'F');
        if (!isHex) {
            return false;
        }
    }
    return true;
}

QString formatNodeTlsKeylogFlag(const QString &keylogPath)
{
    const bool needsQuotes = keylogPath.contains(QLatin1Char(' ')) || keylogPath.contains(QLatin1Char('\t'));
    if (!needsQuotes) {
        return QStringLiteral("--tls-keylog=") + keylogPath;
    }
    QString escaped = keylogPath;
    escaped.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
    escaped.replace(QLatin1Char('"'), QLatin1String("\\\""));
    return QStringLiteral("--tls-keylog=\"%1\"").arg(escaped);
}

QStringList splitShellTokens(const QString &input)
{
    QStringList tokens;
    QString current;
    bool inSingle = false;
    bool inDouble = false;
    bool escaped = false;
    bool hasToken = false;

    for (const QChar ch : input) {
        if (escaped) {
            current.append(ch);
            escaped = false;
            hasToken = true;
            continue;
        }
        if (inSingle) {
            current.append(ch);
            if (ch == QLatin1Char('\'')) {
                inSingle = false;
            }
            continue;
        }
        if (inDouble) {
            current.append(ch);
            if (ch == QLatin1Char('\\')) {
                escaped = true;
            } else if (ch == QLatin1Char('"')) {
                inDouble = false;
            }
            continue;
        }
        if (ch.isSpace()) {
            if (hasToken) {
                tokens.append(current);
                current.clear();
                hasToken = false;
            }
            continue;
        }
        if (ch == QLatin1Char('\'')) {
            inSingle = true;
            current.append(ch);
            hasToken = true;
            continue;
        }
        if (ch == QLatin1Char('"')) {
            inDouble = true;
            current.append(ch);
            hasToken = true;
            continue;
        }
        if (ch == QLatin1Char('\\')) {
            current.append(ch);
            escaped = true;
            hasToken = true;
            continue;
        }
        current.append(ch);
        hasToken = true;
    }
    if (hasToken) {
        tokens.append(current);
    }
    return tokens;
}

} // namespace

TlsKeylogSession::TlsKeylogSession(QObject *parent) : QObject(parent)
{
    watchTimer_.setSingleShot(false);
    connect(&watchTimer_, &QTimer::timeout, this, &TlsKeylogSession::refresh);
}

TlsKeylogSession::~TlsKeylogSession()
{
    cleanup();
}

QString TlsKeylogSession::preferredRuntimeBaseDir() const
{
    const QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (!runtimeDir.isEmpty()) {
        const QFileInfo fi(runtimeDir);
        if (fi.exists() && fi.isDir() && fi.isWritable()) {
            return runtimeDir;
        }
    }
    return QDir::tempPath();
}

bool TlsKeylogSession::start(QString &errorOut)
{
    cleanup();
    errorOut.clear();

    const QString baseDir = preferredRuntimeBaseDir();
    auto dir = std::make_unique<QTemporaryDir>(QDir(baseDir).filePath(QStringLiteral("ptyshark-tls-XXXXXX")));
    if (!dir->isValid()) {
        errorOut = QStringLiteral("Failed to create private TLS keylog directory: %1").arg(dir->errorString());
        return false;
    }

    const QString dirPath = dir->path();
    QFile::setPermissions(dirPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
#ifndef _WIN32
    ::chmod(QFile::encodeName(dirPath).constData(), 0700);
#endif

    const QString keylogPath = QDir(dirPath).filePath(QStringLiteral("sslkeylog.log"));
    QFile file(keylogPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        errorOut = QStringLiteral("Failed to create TLS keylog file: %1").arg(file.errorString());
        return false;
    }
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    file.close();
#ifndef _WIN32
    ::chmod(QFile::encodeName(keylogPath).constData(), 0600);
#endif

    tempDir_ = std::move(dir);
    filePath_ = keylogPath;
    readOffset_ = 0;
    partialLine_.clear();
    keyCount_ = 0;
    clientRandoms_.clear();
    seenClientRandoms_.clear();
    emit keysUpdated();
    return true;
}

void TlsKeylogSession::startWatching(int intervalMs)
{
    if (!isActive()) {
        return;
    }
    watchTimer_.start((std::max)(50, intervalMs));
}

void TlsKeylogSession::stopWatching()
{
    watchTimer_.stop();
}

void TlsKeylogSession::cleanup()
{
    watchTimer_.stop();
    const bool hadState = !filePath_.isEmpty() || keyCount_ > 0 || !clientRandoms_.isEmpty();
    if (!filePath_.isEmpty()) {
        QFile::remove(filePath_);
        filePath_.clear();
    }
    tempDir_.reset();
    readOffset_ = 0;
    partialLine_.clear();
    keyCount_ = 0;
    clientRandoms_.clear();
    seenClientRandoms_.clear();
    if (hadState) {
        emit keysUpdated();
    }
}

bool TlsKeylogSession::parseKeylogLine(QStringView line, QString *clientRandomOut)
{
    const QStringView trimmed = line.trimmed();
    if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#'))) {
        return false;
    }
    const QString text = trimmed.toString();
    const QStringList parts = text.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (parts.size() < 3) {
        return false;
    }
    if (!isKnownKeylogLabel(parts.at(0))) {
        return false;
    }
    if (!isHexToken(parts.at(1), 16, 128) || !isHexToken(parts.at(2), 16, 512)) {
        return false;
    }
    if (clientRandomOut) {
        if (parts.at(0) != QLatin1String("RSA") && parts.at(1).size() == 64) {
            *clientRandomOut = parts.at(1).toLower();
        } else {
            clientRandomOut->clear();
        }
    }
    return true;
}

void TlsKeylogSession::refresh()
{
    if (filePath_.isEmpty()) {
        return;
    }
    QFile file(filePath_);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const qint64 size = file.size();
    if (size < readOffset_) {
        readOffset_ = 0;
        partialLine_.clear();
    }
    if (size == readOffset_) {
        return;
    }
    if (!file.seek(readOffset_)) {
        return;
    }
    const QByteArray chunk = file.readAll();
    if (chunk.isEmpty()) {
        return;
    }
    readOffset_ += chunk.size();

    QByteArray combined = partialLine_ + chunk;
    partialLine_.clear();

    bool changed = false;
    qsizetype pos = 0;
    for (;;) {
        const qsizetype nl = combined.indexOf('\n', pos);
        if (nl < 0) {
            partialLine_ = combined.mid(pos);
            break;
        }
        const QByteArray lineBytes = combined.mid(pos, nl - pos);
        pos = nl + 1;

        QString clientRandom;
        if (parseKeylogLine(QString::fromUtf8(lineBytes), &clientRandom)) {
            ++keyCount_;
            changed = true;
            if (!clientRandom.isEmpty() && !seenClientRandoms_.contains(clientRandom)) {
                seenClientRandoms_.insert(clientRandom);
                clientRandoms_.append(clientRandom);
            }
        }
    }

    if (changed) {
        emit keysUpdated();
    }
}

QString TlsKeylogSession::mergeNodeOptions(const QString &existing, const QString &keylogPath)
{
    if (keylogPath.isEmpty()) {
        return existing;
    }
    const QString flag = formatNodeTlsKeylogFlag(keylogPath);
    const QString trimmed = existing.trimmed();
    if (trimmed.isEmpty()) {
        return flag;
    }
    const QStringList tokens = splitShellTokens(trimmed);
    QStringList kept;
    kept.reserve(tokens.size() + 1);
    bool skipNext = false;
    for (const QString &tok : tokens) {
        if (skipNext) {
            skipNext = false;
            continue;
        }
        if (tok == QLatin1String("--tls-keylog")) {
            skipNext = true;
            continue;
        }
        if (tok.startsWith(QLatin1String("--tls-keylog="))) {
            continue;
        }
        kept.append(tok);
    }
    kept.append(flag);
    return kept.join(QLatin1Char(' '));
}

QVariantMap TlsKeylogSession::childEnvironmentOverrides(const QProcessEnvironment &baseEnv) const
{
    QVariantMap overrides;
    if (filePath_.isEmpty()) {
        return overrides;
    }
    overrides.insert(QStringLiteral("SSLKEYLOGFILE"), filePath_);
    overrides.insert(QStringLiteral("NODE_OPTIONS"),
                     mergeNodeOptions(baseEnv.value(QStringLiteral("NODE_OPTIONS")), filePath_));
    return overrides;
}

QProcessEnvironment TlsKeylogSession::buildChildProcessEnvironment(const QProcessEnvironment &baseEnv) const
{
    QProcessEnvironment env = baseEnv;
    if (!filePath_.isEmpty()) {
        env.insert(QStringLiteral("SSLKEYLOGFILE"), filePath_);
        env.insert(QStringLiteral("NODE_OPTIONS"),
                   mergeNodeOptions(baseEnv.value(QStringLiteral("NODE_OPTIONS")), filePath_));
    }
    return env;
}
