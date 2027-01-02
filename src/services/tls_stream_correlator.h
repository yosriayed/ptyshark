// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QtGlobal>

struct epan_dissect;

class TlsStreamCorrelator : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TlsStreamCorrelator)

public:
    explicit TlsStreamCorrelator(QObject *parent = nullptr);
    ~TlsStreamCorrelator() override;

    bool setEnabled(bool enabled);
    bool isEnabled() const { return registered_; }

    void reset();
    void setTargetClientRandoms(const QStringList &clientRandoms);

    QVector<quint32> matchedTcpStreams() const;
    QVector<quint32> matchedUdpStreams() const;
    int observedRandomCount() const { return observedRandoms_.size(); }

    void handleTapPacket(struct epan_dissect *edt);

signals:
    void matchedStreamsChanged();

private:
    struct StreamRef {
        bool isUdp = false;
        quint32 streamId = 0;

        bool operator==(const StreamRef &other) const { return isUdp == other.isUdp && streamId == other.streamId; }
    };

    void recordObservedRandom(const QString &randomHex, const StreamRef &stream);
    bool recordMatchedStream(const StreamRef &stream);
    void scheduleNotify();

    static constexpr int kMaxObservedRandoms = 4096;

    bool registered_ = false;
    bool notifyScheduled_ = false;
    int hfTlsRandom_ = -1;
    int hfDtlsRandom_ = -1;
    int hfTcpStream_ = -1;
    int hfUdpStream_ = -1;

    QSet<QString> targetRandoms_;
    QHash<QString, StreamRef> observedRandoms_;
    QSet<quint32> matchedTcpStreams_;
    QSet<quint32> matchedUdpStreams_;
};
