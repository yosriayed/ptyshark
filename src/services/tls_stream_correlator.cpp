// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "services/tls_stream_correlator.h"

#include <QByteArray>
#include <QMetaObject>
#include <algorithm>

#include <epan/epan_dissect.h>
#include <epan/ftypes/ftypes.h>
#include <epan/proto.h>
#include <epan/tap.h>

namespace
{

constexpr const char *kClientHelloTapFilter = "(tls.handshake.type == 1 || dtls.handshake.type == 1) && "
                                              "(tls.handshake.random || dtls.handshake.random) && "
                                              "(tcp.stream >= 0 || udp.stream >= 0)";

tap_packet_status tlsCorrelatorTapCallback(void *tapdata, packet_info * /*pinfo*/, epan_dissect_t *edt,
                                           const void * /*data*/, tap_flags_t /*flags*/)
{
    auto *self = static_cast<TlsStreamCorrelator *>(tapdata);
    if (self && edt) {
        self->handleTapPacket(edt);
    }
    return TAP_PACKET_DONT_REDRAW;
}

bool extractUintField(const proto_tree *tree, int hfId, quint32 &valueOut)
{
    if (!tree || hfId < 0) {
        return false;
    }
    GPtrArray *arr = proto_get_finfo_ptr_array(tree, hfId);
    if (!arr || arr->len == 0) {
        return false;
    }
    for (unsigned i = 0; i < arr->len; ++i) {
        const auto *fi = static_cast<const field_info *>(g_ptr_array_index(arr, i));
        if (fi && fi->value) {
            valueOut = static_cast<quint32>(fvalue_get_uinteger(fi->value));
            return true;
        }
    }
    return false;
}

void extractRandomFields(const proto_tree *tree, int hfId, QStringList &out)
{
    if (!tree || hfId < 0) {
        return;
    }
    GPtrArray *arr = proto_get_finfo_ptr_array(tree, hfId);
    if (!arr || arr->len == 0) {
        return;
    }
    for (unsigned i = 0; i < arr->len; ++i) {
        const auto *fi = static_cast<const field_info *>(g_ptr_array_index(arr, i));
        if (!fi || !fi->value) {
            continue;
        }
        const size_t len = fvalue_get_bytes_size(fi->value);
        const void *bytes = fvalue_get_bytes_data(fi->value);
        if (len != 32 || !bytes) {
            continue;
        }
        const QByteArray raw = QByteArray::fromRawData(static_cast<const char *>(bytes), 32);
        const QString hex = QString::fromLatin1(raw.toHex());
        if (!out.contains(hex)) {
            out.append(hex);
        }
    }
}

} // namespace

TlsStreamCorrelator::TlsStreamCorrelator(QObject *parent) : QObject(parent) {}

TlsStreamCorrelator::~TlsStreamCorrelator()
{
    setEnabled(false);
}

bool TlsStreamCorrelator::setEnabled(bool enabled)
{
    if (enabled == registered_) {
        return true;
    }
    if (!enabled) {
        remove_tap_listener(this);
        registered_ = false;
        return true;
    }

    hfTlsRandom_ = proto_registrar_get_id_byname("tls.handshake.random");
    hfDtlsRandom_ = proto_registrar_get_id_byname("dtls.handshake.random");
    hfTcpStream_ = proto_registrar_get_id_byname("tcp.stream");
    hfUdpStream_ = proto_registrar_get_id_byname("udp.stream");

    GString *err = register_tap_listener("frame", this, kClientHelloTapFilter, TL_REQUIRES_NOTHING, nullptr,
                                         &tlsCorrelatorTapCallback, nullptr, nullptr);
    if (err) {
        g_string_free(err, TRUE);
        return false;
    }
    registered_ = true;
    return true;
}

void TlsStreamCorrelator::reset()
{
    const bool hadMatches = !matchedTcpStreams_.isEmpty() || !matchedUdpStreams_.isEmpty();
    observedRandoms_.clear();
    matchedTcpStreams_.clear();
    matchedUdpStreams_.clear();
    if (hadMatches) {
        scheduleNotify();
    }
}

void TlsStreamCorrelator::setTargetClientRandoms(const QStringList &clientRandoms)
{
    targetRandoms_.clear();
    bool newMatch = false;
    for (const QString &raw : clientRandoms) {
        const QString hex = raw.trimmed().toLower();
        if (hex.size() != 64) {
            continue;
        }
        targetRandoms_.insert(hex);
        const auto it = observedRandoms_.constFind(hex);
        if (it != observedRandoms_.constEnd()) {
            if (recordMatchedStream(it.value())) {
                newMatch = true;
            }
        }
    }
    if (newMatch) {
        scheduleNotify();
    }
}

QVector<quint32> TlsStreamCorrelator::matchedTcpStreams() const
{
    QVector<quint32> result(matchedTcpStreams_.cbegin(), matchedTcpStreams_.cend());
    std::sort(result.begin(), result.end());
    return result;
}

QVector<quint32> TlsStreamCorrelator::matchedUdpStreams() const
{
    QVector<quint32> result(matchedUdpStreams_.cbegin(), matchedUdpStreams_.cend());
    std::sort(result.begin(), result.end());
    return result;
}

void TlsStreamCorrelator::handleTapPacket(struct epan_dissect *edt)
{
    if (!edt || !edt->tree) {
        return;
    }

    StreamRef ref;
    quint32 streamId = 0;
    if (extractUintField(edt->tree, hfTcpStream_, streamId)) {
        ref.isUdp = false;
        ref.streamId = streamId;
    } else if (extractUintField(edt->tree, hfUdpStream_, streamId)) {
        ref.isUdp = true;
        ref.streamId = streamId;
    } else {
        return;
    }

    QStringList randoms;
    extractRandomFields(edt->tree, hfTlsRandom_, randoms);
    extractRandomFields(edt->tree, hfDtlsRandom_, randoms);
    for (const QString &hex : randoms) {
        recordObservedRandom(hex, ref);
    }
}

void TlsStreamCorrelator::recordObservedRandom(const QString &randomHex, const StreamRef &stream)
{
    if (observedRandoms_.size() < kMaxObservedRandoms || observedRandoms_.contains(randomHex)) {
        observedRandoms_.insert(randomHex, stream);
    }
    if (targetRandoms_.contains(randomHex) && recordMatchedStream(stream)) {
        scheduleNotify();
    }
}

bool TlsStreamCorrelator::recordMatchedStream(const StreamRef &stream)
{
    QSet<quint32> &target = stream.isUdp ? matchedUdpStreams_ : matchedTcpStreams_;
    if (target.contains(stream.streamId)) {
        return false;
    }
    target.insert(stream.streamId);
    return true;
}

void TlsStreamCorrelator::scheduleNotify()
{
    if (notifyScheduled_) {
        return;
    }
    notifyScheduled_ = true;
    QMetaObject::invokeMethod(
        this,
        [this]() {
            notifyScheduled_ = false;
            emit matchedStreamsChanged();
        },
        Qt::QueuedConnection);
}
