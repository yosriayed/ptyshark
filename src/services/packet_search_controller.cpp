// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "services/packet_search_controller.h"

#include "models/packet_bytes_controller.h"

#include <QByteArray>
#include <QScopeGuard>

#include "file.h"
#include <epan/dfilter/dfilter.h>
#include <epan/epan_dissect.h>
#include <epan/strutil.h>
#include <ui/qt/models/packet_list_proxy_model.h>

PacketSearchController::PacketSearchController(QObject *parent) : QObject(parent) {}

void PacketSearchController::setMode(Ptyshark::FindMode mode)
{
    if (mode_ != mode) {
        mode_ = mode;
        emit optionsChanged();
    }
}

void PacketSearchController::setScope(Ptyshark::FindScope scope)
{
    if (scope_ != scope) {
        scope_ = scope;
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
    if (host_.isBusy && host_.isBusy()) {
        return false;
    }

    setMode(mode);
    setScope(scope);
    setCaseSensitive(caseSensitive);

    if (!host_.isInitialized || !host_.isInitialized() || !host_.capture || host_.capture->state == FILE_CLOSED) {
        setSearchResult(false, QStringLiteral("No capture is open"));
        if (host_.report) {
            host_.report(lastError_);
        }
        return false;
    }

    const QString effectiveQuery = (mode == Ptyshark::FindMode::String) ? query : query.trimmed();
    if (effectiveQuery.isEmpty()) {
        setSearchResult(false, QStringLiteral("Enter a search query"));
        if (host_.report) {
            host_.report(lastError_);
        }
        return false;
    }

    capture_file *cf = host_.capture;
    if (cf->count == 0 || (host_.packets && host_.packets->rowCount() == 0)) {
        lastQuery_ = effectiveQuery;
        setSearchResult(false, QStringLiteral("No displayed packets to search"));
        if (host_.report) {
            host_.report(lastError_);
        }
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
            lastQuery_ = effectiveQuery;
            setSearchResult(false, msg);
            if (host_.report) {
                host_.report(msg);
            }
            return false;
        }
        if (!dfp) {
            lastQuery_ = effectiveQuery;
            setSearchResult(false, QStringLiteral("Display filter does not test anything"));
            if (host_.report) {
                host_.report(lastError_);
            }
            return false;
        }
    } else if (mode == Ptyshark::FindMode::HexBytes) {
        hexBytes = convert_string_to_hex(queryUtf8.constData(), &hexLen);
        if (!hexBytes || hexLen == 0) {
            lastQuery_ = effectiveQuery;
            setSearchResult(false, QStringLiteral("Invalid hex bytes (e.g. 47 45 54 or 47:45:54)"));
            if (host_.report) {
                host_.report(lastError_);
            }
            return false;
        }
    }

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
    cf->search_in_progress = true;
    cf->stop_flag = false;
    g_free(cf->sfilter);
    cf->sfilter = g_strdup(queryUtf8.constData());

    if (host_.setBusy) {
        host_.setBusy(true);
    }
    const auto finishSearch = qScopeGuard([this, cf] {
        cf->search_in_progress = false;
        if (host_.setBusy) {
            host_.setBusy(false);
        }
    });

    bool found = false;
    if (mode == Ptyshark::FindMode::DisplayFilter) {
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
        if (host_.report) {
            host_.report(cancelledMsg);
        }
        return false;
    }

    if (found) {
        if (mode == Ptyshark::FindMode::String && scope == Ptyshark::FindScope::PacketDetails && cf->edt &&
            cf->edt->tree && host_.selectMatchedField) {
            if (field_info *fi = cf_find_string_protocol_tree(cf, cf->edt->tree)) {
                host_.selectMatchedField(fi);
            }
        } else if ((mode == Ptyshark::FindMode::HexBytes ||
                    (mode == Ptyshark::FindMode::String && scope == Ptyshark::FindScope::PacketBytes)) &&
                   host_.packetBytes) {
            // cf_find_packet_data() matches offsets in the primary wire buffer (source 0).
            host_.packetBytes->setActiveDataSourceIndex(0);
            const int fallbackLen =
                (mode == Ptyshark::FindMode::HexBytes) ? static_cast<int>(hexLen) : static_cast<int>(queryUtf8.size());
            const int matchLen = (cf->search_len > 0) ? static_cast<int>(cf->search_len) : fallbackLen;
            const int pos = static_cast<int>(cf->search_pos);
            if (pos >= 0 && matchLen > 0 && pos < host_.packetBytes->byteCount()) {
                host_.packetBytes->selectByteAndField(pos, pos, matchLen);
            }
        }
        const unsigned frameNum = cf->current_frame ? cf->current_frame->num : 0;
        setSearchResult(true, QString());
        if (host_.report) {
            host_.report(frameNum > 0 ? QStringLiteral("Match in Frame #%1").arg(frameNum)
                                      : QStringLiteral("Match found"));
        }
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
    if (host_.report) {
        host_.report(notFoundMsg);
    }
    return false;
}

bool PacketSearchController::goToFrame(int frameNumber)
{
    if (!host_.isInitialized || !host_.isInitialized() || !host_.capture || host_.capture->state == FILE_CLOSED) {
        if (host_.report) {
            host_.report(QStringLiteral("No capture is open"));
        }
        return false;
    }
    if (host_.isBusy && host_.isBusy()) {
        return false;
    }

    const int total = static_cast<int>(host_.capture->count);
    if (total <= 0) {
        if (host_.report) {
            host_.report(QStringLiteral("Capture has no packets"));
        }
        return false;
    }
    if (frameNumber < 1 || frameNumber > total) {
        if (host_.report) {
            host_.report(QStringLiteral("Frame #%1 out of range (1..%2)").arg(frameNumber).arg(total));
        }
        return false;
    }

    const int row = host_.packets ? host_.packets->packetNumberToRow(static_cast<unsigned>(frameNumber)) : -1;
    if (row < 0) {
        if (host_.report) {
            host_.report(QStringLiteral("Frame #%1 is hidden by current display filter").arg(frameNumber));
        }
        return false;
    }

    if (host_.selectRow) {
        host_.selectRow(row);
    }
    if (host_.report) {
        host_.report(QStringLiteral("Jumped to Frame #%1").arg(frameNumber));
    }
    return true;
}

QString PacketSearchController::composeFieldFilter(const QString &currentFilter, const QString &fieldExpr,
                                                   Ptyshark::FieldFilterAction action)
{
    const QString expr = fieldExpr.trimmed();
    if (expr.isEmpty()) {
        return currentFilter.trimmed();
    }
    const QString cur = currentFilter.trimmed();

    switch (action) {
    case Ptyshark::FieldFilterAction::Selected:
        return expr;
    case Ptyshark::FieldFilterAction::NotSelected:
        return QStringLiteral("!(%1)").arg(expr);
    case Ptyshark::FieldFilterAction::AndSelected:
        return cur.isEmpty() ? expr : QStringLiteral("(%1) && (%2)").arg(cur, expr);
    case Ptyshark::FieldFilterAction::OrSelected:
        return cur.isEmpty() ? expr : QStringLiteral("(%1) || (%2)").arg(cur, expr);
    case Ptyshark::FieldFilterAction::AndNotSelected:
        return cur.isEmpty() ? QStringLiteral("!(%1)").arg(expr) : QStringLiteral("(%1) && !(%2)").arg(cur, expr);
    case Ptyshark::FieldFilterAction::OrNotSelected:
        return cur.isEmpty() ? QStringLiteral("!(%1)").arg(expr) : QStringLiteral("(%1) || !(%2)").arg(cur, expr);
    }
    return expr;
}
