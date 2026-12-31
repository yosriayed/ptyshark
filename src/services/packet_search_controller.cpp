// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "services/packet_search_controller.h"

#include "models/packet_bytes_controller.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QModelIndex>
#include <QScopeGuard>
#include <algorithm>
#include <cstring>

#include "file.h"
#include <epan/dfilter/dfilter.h>
#include <epan/epan_dissect.h>
#include <epan/prefs.h>
#include <epan/proto.h>
#include <epan/strutil.h>
#include <ui/qt/core/packet_list_proxy_model.h>
#include <wsutil/buffer.h>
#include <wsutil/str_util.h>
#include <wsutil/wmem/wmem_strutl.h>

namespace
{

bool matchWireBytesAt(const uint8_t *buf, size_t bufLen, size_t start, const uint8_t *needle, size_t needleLen,
                      bool caseInsensitive, uint32_t &outPos, uint32_t &outLen)
{
    auto byteMatches = [caseInsensitive](uint8_t b, uint8_t n) -> bool {
        return caseInsensitive ? (g_ascii_toupper(b) == n) : (b == n);
    };

    if (!byteMatches(buf[start], needle[0])) {
        return false;
    }
    // Narrow (UTF-8 / ASCII) match
    if (start + needleLen <= bufLen) {
        size_t i = 1;
        while (i < needleLen && byteMatches(buf[start + i], needle[i])) {
            ++i;
        }
        if (i == needleLen) {
            outPos = static_cast<uint32_t>(start);
            outLen = static_cast<uint32_t>(needleLen);
            return true;
        }
    }
    // Wide (UTF-16LE interleaved '\0') match, matching Wireshark's SCS_NARROW_AND_WIDE
    size_t matched = 0;
    size_t offset = start;
    while (offset < bufLen && matched < needleLen) {
        if (!byteMatches(buf[offset], needle[matched])) {
            break;
        }
        ++matched;
        if (matched == needleLen) {
            outPos = static_cast<uint32_t>(start);
            outLen = static_cast<uint32_t>(offset - start + 1);
            return true;
        }
        if (offset + 1 >= bufLen || buf[offset + 1] != '\0') {
            break;
        }
        offset += 2;
    }
    return false;
}

bool matchWireBytesString(const uint8_t *buf, size_t bufLen, const uint8_t *needle, size_t needleLen,
                          bool caseInsensitive, bool forward, uint32_t &outPos, uint32_t &outLen)
{
    if (!buf || !needle || needleLen == 0 || needleLen > bufLen) {
        return false;
    }

    if (forward) {
        for (size_t start = 0; start < bufLen; ++start) {
            if (matchWireBytesAt(buf, bufLen, start, needle, needleLen, caseInsensitive, outPos, outLen)) {
                return true;
            }
        }
        return false;
    }

    for (size_t start = bufLen; start-- > 0;) {
        if (matchWireBytesAt(buf, bufLen, start, needle, needleLen, caseInsensitive, outPos, outLen)) {
            return true;
        }
    }
    return false;
}

const uint8_t *findHexBytesInBuffer(const uint8_t *buf, size_t bufLen, const uint8_t *needle, size_t needleLen,
                                    bool forward)
{
    if (!buf || !needle || needleLen == 0 || needleLen > bufLen) {
        return nullptr;
    }
    if (forward) {
        return ws_memmem(buf, bufLen, needle, needleLen);
    }
    for (size_t pos = bufLen - needleLen + 1; pos-- > 0;) {
        if (std::memcmp(buf + pos, needle, needleLen) == 0) {
            return buf + pos;
        }
    }
    return nullptr;
}

struct ProtoTreeMatchContext {
    const char *needle = nullptr;
    size_t needleLen = 0;
    bool caseInsensitive = false;
    field_info *matched = nullptr;
};

bool matchAsciiCaseInsensitive(const char *haystack, const char *upperNeedle, size_t needleLen)
{
    if (!haystack || !upperNeedle || needleLen == 0) {
        return false;
    }
    const size_t hayLen = std::strlen(haystack);
    if (needleLen > hayLen) {
        return false;
    }
    size_t matched = 0;
    size_t restart = 0;
    for (size_t i = 0; i < hayLen; ++i) {
        if (restart == 0 && matched == 0 && (hayLen - i < needleLen)) {
            break;
        }
        const auto ch = static_cast<uint8_t>(g_ascii_toupper(static_cast<gchar>(haystack[i])));
        if (matched > 0 && restart == 0 && ch == static_cast<uint8_t>(upperNeedle[0])) {
            restart = i;
        }
        if (ch == static_cast<uint8_t>(upperNeedle[matched])) {
            ++matched;
            if (matched == needleLen) {
                return true;
            }
        } else if (restart != 0) {
            i = restart;
            matched = 1;
            restart = 0;
        } else {
            matched = 0;
        }
    }
    return false;
}

void matchProtoTreeNode(proto_node *node, void *data)
{
    auto *ctx = static_cast<ProtoTreeMatchContext *>(data);
    if (!node || !ctx || ctx->matched) {
        return;
    }
    if (proto_item_is_hidden(node)) {
        return;
    }
    field_info *fi = PNODE_FINFO(node);
    if (fi) {
        char labelBuf[ITEM_LABEL_LENGTH];
        const char *labelPtr = nullptr;
        if (fi->rep) {
            labelPtr = fi->rep->representation;
        } else {
            labelPtr = labelBuf;
            proto_item_fill_label(fi, labelBuf, nullptr);
        }
        const bool hit = ctx->caseInsensitive ? matchAsciiCaseInsensitive(labelPtr, ctx->needle, ctx->needleLen)
                                              : (std::strstr(labelPtr, ctx->needle) != nullptr);
        if (hit) {
            ctx->matched = fi;
            return;
        }
    }
    if (node->first_child) {
        proto_tree_children_foreach(node, matchProtoTreeNode, ctx);
    }
}

bool protoTreeContainsString(proto_tree *tree, const char *needle, size_t needleLen, bool caseInsensitive)
{
    if (!tree || !needle || needleLen == 0) {
        return false;
    }
    ProtoTreeMatchContext ctx;
    ctx.needle = needle;
    ctx.needleLen = needleLen;
    ctx.caseInsensitive = caseInsensitive;
    proto_tree_children_foreach(tree, matchProtoTreeNode, &ctx);
    return ctx.matched != nullptr;
}

} // namespace

PacketSearchController::PacketSearchController(QObject *parent) : QObject(parent) {}

void PacketSearchController::setMode(Ptyshark::FindMode mode)
{
    const auto validated = Ptyshark::findModeFromInt(static_cast<int>(mode));
    if (!validated) {
        return;
    }
    if (mode_ != *validated) {
        mode_ = *validated;
        emit optionsChanged();
    }
}

void PacketSearchController::setScope(Ptyshark::FindScope scope)
{
    const auto validated = Ptyshark::findScopeFromInt(static_cast<int>(scope));
    if (!validated) {
        return;
    }
    if (scope_ != *validated) {
        scope_ = *validated;
        emit optionsChanged();
    }
}

void PacketSearchController::setCaseSensitive(bool caseSensitive)
{
    if (caseSensitive_ != caseSensitive) {
        caseSensitive_ = caseSensitive;
        emit optionsChanged();
    }
}

void PacketSearchController::nextMode()
{
    const int next = (static_cast<int>(mode_) + 1) % Ptyshark::kFindModeCount;
    setMode(static_cast<Ptyshark::FindMode>(next));
}

void PacketSearchController::nextScope()
{
    const int next = (static_cast<int>(scope_) + 1) % Ptyshark::kFindScopeCount;
    setScope(static_cast<Ptyshark::FindScope>(next));
}

void PacketSearchController::toggleCaseSensitive()
{
    setCaseSensitive(!caseSensitive_);
}

void PacketSearchController::setSearchResult(bool found, const QString &error)
{
    lastMatchFound_ = found;
    lastError_ = error;
    emit lastSearchChanged();
}

bool PacketSearchController::find(const QString &query, bool forward)
{
    return findWithOptions(query, mode_, scope_, caseSensitive_, forward);
}

bool PacketSearchController::findNext()
{
    if (lastQuery_.isEmpty()) {
        return false;
    }
    return findWithOptions(lastQuery_, mode_, scope_, caseSensitive_, true);
}

bool PacketSearchController::findPrevious()
{
    if (lastQuery_.isEmpty()) {
        return false;
    }
    return findWithOptions(lastQuery_, mode_, scope_, caseSensitive_, false);
}

bool PacketSearchController::findWithOptions(const QString &query, Ptyshark::FindMode mode, Ptyshark::FindScope scope,
                                             bool caseSensitive, bool forward)
{
    if (!host_ || host_->isBusy()) {
        return false;
    }

    const auto validatedMode = Ptyshark::findModeFromInt(static_cast<int>(mode));
    const auto validatedScope = Ptyshark::findScopeFromInt(static_cast<int>(scope));
    if (!validatedMode || !validatedScope) {
        setSearchResult(false, QStringLiteral("Invalid search options"));
        host_->report(lastError_);
        return false;
    }
    mode = *validatedMode;
    scope = *validatedScope;

    capture_file *cf = host_->captureFile();
    if (!host_->isInitialized() || !cf || cf->state == FILE_CLOSED) {
        setSearchResult(false, QStringLiteral("No capture is open"));
        host_->report(lastError_);
        return false;
    }

    const QString effectiveQuery = (mode == Ptyshark::FindMode::String) ? query : query.trimmed();
    if (effectiveQuery.isEmpty()) {
        setSearchResult(false, QStringLiteral("Enter a search query"));
        host_->report(lastError_);
        return false;
    }

    PacketListProxyModel *packets = host_->packetProxy();
    if (cf->count == 0 || (packets && packets->rowCount() == 0)) {
        setSearchResult(false, QStringLiteral("No displayed packets to search"));
        host_->report(lastError_);
        return false;
    }

    const QByteArray queryUtf8 = effectiveQuery.toUtf8();

    dfilter_t *dfp = nullptr;
    uint8_t *hexBytes = nullptr;
    size_t hexLen = 0;
    char *searchStr = nullptr;

    auto cleanup = qScopeGuard([&] {
        if (dfp) {
            dfilter_free(dfp);
        }
        g_free(hexBytes);
        g_free(searchStr);
    });

    if (mode == Ptyshark::FindMode::DisplayFilter) {
        df_error_t *dfErr = nullptr;
        if (!dfilter_compile(queryUtf8.constData(), &dfp, &dfErr)) {
            const QString msg =
                (dfErr && dfErr->msg) ? QString::fromUtf8(dfErr->msg) : QStringLiteral("Invalid filter");
            df_error_free(&dfErr);
            setSearchResult(false, msg);
            host_->report(msg);
            return false;
        }
        if (!dfp) {
            setSearchResult(false, QStringLiteral("Display filter does not test anything"));
            host_->report(lastError_);
            return false;
        }
    } else if (mode == Ptyshark::FindMode::HexBytes) {
        hexBytes = convert_string_to_hex(queryUtf8.constData(), &hexLen);
        if (!hexBytes || hexLen == 0) {
            setSearchResult(false, QStringLiteral("Invalid hex bytes (e.g. 47 45 54 or 47:45:54)"));
            host_->report(lastError_);
            return false;
        }
    }

    setMode(mode);
    setScope(scope);
    setCaseSensitive(caseSensitive);
    lastQuery_ = effectiveQuery;

    cf->hex = false;
    cf->string = false;
    cf->case_type = false;
    cf->regex = nullptr;
    cf->packet_data = false;
    cf->decode_data = false;
    cf->summary_data = false;
    cf->scs_type = SCS_NARROW_AND_WIDE;
    cf->dir = forward ? SD_FORWARD : SD_BACKWARD;
    cf->search_pos = 0;
    cf->search_len = 0;
    cf->search_in_progress = true;
    cf->stop_flag = false;
    g_free(cf->sfilter);
    cf->sfilter = g_strdup(queryUtf8.constData());

    host_->setBusy(true);
    const auto finishSearch = qScopeGuard([this, cf] {
        cf->search_in_progress = false;
        host_->setBusy(false);
    });

    bool found = false;
    bool readError = false;
    uint32_t readErrorFrame = 0;
    const bool useSortedWalk = packets && host_->sortColumn() >= 0;
    if (useSortedWalk) {
        if (mode == Ptyshark::FindMode::HexBytes) {
            cf->hex = true;
            cf->packet_data = true;
        } else if (mode == Ptyshark::FindMode::String) {
            cf->string = true;
            cf->case_type = !caseSensitive;
            searchStr = convert_string_case(queryUtf8.constData(), cf->case_type);
            if (scope == Ptyshark::FindScope::PacketList) {
                cf->summary_data = true;
            } else if (scope == Ptyshark::FindScope::PacketBytes) {
                cf->packet_data = true;
            } else {
                cf->decode_data = true;
            }
        }

        const int rowCount = packets->rowCount();
        int startRow = host_->selectedRow();
        if ((startRow < 0 || startRow >= rowCount) && cf->current_frame) {
            startRow = packets->packetNumberToRow(cf->current_frame->num);
        }
        const int delta = forward ? 1 : -1;
        const bool wrap = prefs.gui_find_wrap;
        const int colCount = packets->columnCount();
        const Qt::CaseSensitivity cs = caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
        const size_t searchStrLen = searchStr ? std::strlen(searchStr) : 0;

        wtap_rec rec = {};
        wtap_rec_init(&rec, DEFAULT_INIT_BUFFER_SIZE_2048);
        QElapsedTimer progressTimer;
        progressTimer.start();
        bool progressShown = false;
        const auto cleanupSorted = qScopeGuard([&] {
            wtap_rec_cleanup(&rec);
            if (progressShown) {
                host_->endProgress();
            }
        });

        int row = (startRow < 0) ? (forward ? 0 : rowCount - 1) : (startRow + delta);
        if (startRow >= 0 && wrap) {
            row = (row + rowCount) % rowCount;
        }

        for (int checked = 0; checked < rowCount; ++checked) {
            if (row < 0 || row >= rowCount) {
                break;
            }
            if ((checked & 0x0f) == 0 && checked > 0 && progressTimer.elapsed() >= 100) {
                progressTimer.restart();
                const int pct = (rowCount > 0) ? static_cast<int>((static_cast<qint64>(checked) * 100) / rowCount) : 0;
                if (!progressShown) {
                    host_->beginProgress(QStringLiteral("Searching"), true, &cf->stop_flag);
                    progressShown = true;
                }
                if (progressShown) {
                    host_->updateProgress(pct, QStringLiteral("%1%").arg(pct));
                }
                if (cf->stop_flag) {
                    break;
                }
            }

            frame_data *fdata = packets->getRowFdata(row);
            if (fdata) {
                bool matched = false;
                if (mode == Ptyshark::FindMode::DisplayFilter) {
                    if (!cf_read_record(cf, fdata, &rec)) {
                        readError = true;
                        readErrorFrame = fdata->num;
                        break;
                    }
                    epan_dissect_t edt;
                    epan_dissect_init(&edt, cf->epan, true, false);
                    epan_dissect_prime_with_dfilter(&edt, dfp);
                    epan_dissect_run(&edt, cf->cd_t, &rec, fdata, nullptr);
                    matched = dfilter_apply_edt(dfp, &edt);
                    epan_dissect_cleanup(&edt);
                } else if (mode == Ptyshark::FindMode::HexBytes) {
                    if (!cf_read_record(cf, fdata, &rec)) {
                        readError = true;
                        readErrorFrame = fdata->num;
                        break;
                    }
                    const uint8_t *buf = ws_buffer_start_ptr(&rec.data);
                    const size_t len = fdata->cap_len;
                    if (hexLen <= len) {
                        const uint8_t *hit = findHexBytesInBuffer(buf, len, hexBytes, hexLen, forward);
                        if (hit) {
                            cf->search_pos = static_cast<uint32_t>(hit - buf);
                            cf->search_len = static_cast<uint32_t>(hexLen);
                            matched = true;
                        }
                    }
                } else if (scope == Ptyshark::FindScope::PacketList) {
                    for (int col = 0; col < colCount; ++col) {
                        const QString cellText = packets->data(packets->index(row, col), Qt::DisplayRole).toString();
                        if (cellText.contains(effectiveQuery, cs)) {
                            matched = true;
                            break;
                        }
                    }
                } else if (scope == Ptyshark::FindScope::PacketBytes) {
                    if (!cf_read_record(cf, fdata, &rec)) {
                        readError = true;
                        readErrorFrame = fdata->num;
                        break;
                    }
                    const uint8_t *buf = ws_buffer_start_ptr(&rec.data);
                    const size_t len = fdata->cap_len;
                    uint32_t matchPos = 0;
                    uint32_t matchLen = 0;
                    if (matchWireBytesString(buf, len, reinterpret_cast<const uint8_t *>(searchStr), searchStrLen,
                                             cf->case_type, forward, matchPos, matchLen)) {
                        cf->search_pos = matchPos;
                        cf->search_len = matchLen;
                        matched = true;
                    }
                } else {
                    if (!cf_read_record(cf, fdata, &rec)) {
                        readError = true;
                        readErrorFrame = fdata->num;
                        break;
                    }
                    epan_dissect_t edt;
                    epan_dissect_init(&edt, cf->epan, true, true);
                    epan_dissect_run(&edt, cf->cd_t, &rec, fdata, nullptr);
                    matched = protoTreeContainsString(edt.tree, searchStr, searchStrLen, cf->case_type);
                    epan_dissect_cleanup(&edt);
                }

                if (matched) {
                    host_->selectRowDuringSearch(row);
                    found = true;
                    break;
                }
            }

            row += delta;
            if (wrap) {
                if (row < 0) {
                    row = rowCount - 1;
                } else if (row >= rowCount) {
                    row = 0;
                }
            } else if (row < 0 || row >= rowCount) {
                break;
            }
        }
    } else if (mode == Ptyshark::FindMode::DisplayFilter) {
        found = cf_find_packet_dfilter(cf, dfp, cf->dir, true);
    } else if (mode == Ptyshark::FindMode::HexBytes) {
        cf->hex = true;
        cf->packet_data = true;
        found = cf_find_packet_data(cf, hexBytes, hexLen, cf->dir, false);
    } else {
        cf->string = true;
        cf->case_type = !caseSensitive;
        searchStr = convert_string_case(queryUtf8.constData(), cf->case_type);
        if (scope == Ptyshark::FindScope::PacketList) {
            cf->summary_data = true;
            found = cf_find_packet_summary_line(cf, searchStr, cf->dir);
        } else if (scope == Ptyshark::FindScope::PacketBytes) {
            cf->packet_data = true;
            found = cf_find_packet_data(cf, reinterpret_cast<const uint8_t *>(searchStr), std::strlen(searchStr),
                                        cf->dir, false);
        } else {
            cf->decode_data = true;
            found = cf_find_packet_protocol_tree(cf, searchStr, cf->dir, false);
        }
    }

    // Check stop_flag before found: Wireshark's find_packet() re-selects the
    // starting frame and returns true when cancelled while a frame is selected.
    if (cf->stop_flag) {
        const QString cancelledMsg = QStringLiteral("Search cancelled");
        setSearchResult(false, cancelledMsg);
        host_->report(cancelledMsg);
        return false;
    }

    if (readError) {
        const QString errMsg = (readErrorFrame > 0)
                                   ? QStringLiteral("Failed to read packet #%1 during search").arg(readErrorFrame)
                                   : QStringLiteral("Failed to read capture during search");
        setSearchResult(false, errMsg);
        host_->report(errMsg);
        return false;
    }

    if (found) {
        PacketBytesController *packetBytes = host_->packetBytes();
        if (mode == Ptyshark::FindMode::String && scope == Ptyshark::FindScope::PacketDetails && cf->edt &&
            cf->edt->tree) {
            if (field_info *fi = cf_find_string_protocol_tree(cf, cf->edt->tree)) {
                host_->selectMatchedField(fi);
            }
        } else if ((mode == Ptyshark::FindMode::HexBytes ||
                    (mode == Ptyshark::FindMode::String && scope == Ptyshark::FindScope::PacketBytes)) &&
                   packetBytes) {
            // cf_find_packet_data() matches offsets in the primary wire buffer (source 0).
            packetBytes->setActiveDataSourceIndex(0);
            const int fallbackLen =
                (mode == Ptyshark::FindMode::HexBytes) ? static_cast<int>(hexLen) : static_cast<int>(queryUtf8.size());
            const int matchLen = (cf->search_len > 0) ? static_cast<int>(cf->search_len) : fallbackLen;
            const int pos = static_cast<int>(cf->search_pos);
            if (pos >= 0 && matchLen > 0 && pos < packetBytes->byteCount()) {
                packetBytes->selectByteAndField(pos, pos, matchLen);
            }
        }
        const unsigned frameNum = cf->current_frame ? cf->current_frame->num : 0;
        setSearchResult(true, QString());
        host_->report(frameNum > 0 ? QStringLiteral("Match in Frame #%1").arg(frameNum)
                                   : QStringLiteral("Match found"));
        return true;
    }

    QString notFoundMsg;
    if (mode == Ptyshark::FindMode::DisplayFilter) {
        notFoundMsg = QStringLiteral("No packet matched filter: %1").arg(effectiveQuery);
    } else if (mode == Ptyshark::FindMode::HexBytes) {
        notFoundMsg = QStringLiteral("No packet contained hex bytes: %1").arg(effectiveQuery);
    } else {
        notFoundMsg = QStringLiteral("No match for \"%1\" in %2").arg(effectiveQuery, Ptyshark::findScopeName(scope));
    }
    setSearchResult(false, notFoundMsg);
    host_->report(notFoundMsg);
    return false;
}

bool PacketSearchController::goToFrame(int frameNumber)
{
    capture_file *cf = host_ ? host_->captureFile() : nullptr;
    if (!host_ || !host_->isInitialized() || !cf || cf->state == FILE_CLOSED) {
        if (host_) {
            host_->report(QStringLiteral("No capture is open"));
        }
        return false;
    }
    if (host_->isBusy()) {
        return false;
    }

    const int total = static_cast<int>(cf->count);
    if (total <= 0) {
        host_->report(QStringLiteral("Capture has no packets"));
        return false;
    }
    if (frameNumber < 1 || frameNumber > total) {
        host_->report(QStringLiteral("Frame #%1 out of range (1..%2)").arg(frameNumber).arg(total));
        return false;
    }

    PacketListProxyModel *packets = host_->packetProxy();
    const int row = packets ? packets->packetNumberToRow(static_cast<unsigned>(frameNumber)) : -1;
    if (row < 0) {
        host_->report(QStringLiteral("Frame #%1 is hidden by current display filter").arg(frameNumber));
        return false;
    }

    host_->selectRow(row);
    host_->report(QStringLiteral("Jumped to Frame #%1").arg(frameNumber));
    return true;
}

bool PacketSearchController::goToFrameText(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        if (host_) {
            host_->report(QStringLiteral("Enter a frame number"));
        }
        return false;
    }
    bool ok = false;
    const int frameNumber = trimmed.toInt(&ok);
    if (!ok || frameNumber < 1) {
        if (host_) {
            host_->report(QStringLiteral("Invalid frame number: %1").arg(trimmed));
        }
        return false;
    }
    return goToFrame(frameNumber);
}

QString PacketSearchController::composeFieldFilter(const QString &currentFilter, const QString &fieldExpr,
                                                   Ptyshark::FieldFilterAction action)
{
    return Ptyshark::composeFieldFilter(currentFilter, fieldExpr, action);
}
