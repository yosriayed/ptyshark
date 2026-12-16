// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "services/filter_suggestion_service.h"

#include <QByteArrayView>
#include <QSet>
#include <algorithm>
#include <array>

#include <epan/dfilter/dfilter.h>
#include <epan/dfilter/dfunctions.h>
#include <epan/ftypes/ftypes.h>
#include <epan/proto.h>
#include <glib.h>

namespace
{

bool isTokenChar(char16_t u)
{
    return (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') || u == '_' || u == '.' ||
           u == '-';
}

struct OpDef {
    const char *op;
    const char *desc;
};

constexpr std::array<OpDef, 10> kCompOps = {{
    {"==", "Equal (eq)"},
    {"!=", "Not equal (ne)"},
    {">", "Greater than (gt)"},
    {"<", "Less than (lt)"},
    {">=", "Greater or equal (ge)"},
    {"<=", "Less or equal (le)"},
    {"contains", "Contains string or bytes"},
    {"matches", "Perl regex match"},
    {"in", "Set membership {v1, v2}"},
    {"~", "Bitwise match"},
}};

constexpr std::array<OpDef, 4> kLogOps = {{
    {"and", "Logical AND (&&)"},
    {"or", "Logical OR (||)"},
    {"xor", "Logical XOR"},
    {"not", "Logical NOT (!)"},
}};

constexpr std::array<const char *, 12> kCommonProtos = {
    "tcp", "udp", "ip", "ipv6", "http", "dns", "arp", "icmp", "tls", "eth", "bootp", "ssh",
};

constexpr qsizetype kMaxProtocolSuggestions = 40;
constexpr qsizetype kMaxFunctionSuggestions = 50;
constexpr qsizetype kMaxFieldSuggestions = 60;

bool startsWithAscii(QByteArrayView haystackLower, QByteArrayView needleLower)
{
    return needleLower.isEmpty() || haystackLower.startsWith(needleLower);
}

} // namespace

void FilterSuggestionService::resetCache() const
{
    cacheInitialized_ = false;
    cachedProtocols_.clear();
    cachedFunctions_.clear();
}

void FilterSuggestionService::ensureCacheInitialized() const
{
    if (cacheInitialized_) {
        return;
    }

    cachedProtocols_.clear();
    void *protoCookie = nullptr;
    for (int protoId = proto_get_first_protocol(&protoCookie); protoId != -1;
         protoId = proto_get_next_protocol(&protoCookie)) {
        protocol_t *prot = find_protocol_by_id(protoId);
        if (!prot) {
            continue;
        }
        const char *pfname = proto_get_protocol_filter_name(protoId);
        if (!pfname || pfname[0] == '\0') {
            continue;
        }
        const char *shortName = proto_get_protocol_short_name(prot);
        QByteArray rawName(pfname);
        cachedProtocols_.push_back(CachedProtocol{
            rawName.toLower(),
            QString::fromUtf8(rawName),
            QString::fromUtf8(shortName ? shortName : ""),
            protoId,
        });
    }
    std::sort(cachedProtocols_.begin(), cachedProtocols_.end(),
              [](const CachedProtocol &a, const CachedProtocol &b) { return a.filterNameLower < b.filterNameLower; });

    cachedFunctions_.clear();
    if (GPtrArray *funcList = df_func_name_list()) {
        cachedFunctions_.reserve(static_cast<qsizetype>(funcList->len));
        for (unsigned i = 0; i < funcList->len; ++i) {
            const char *fname = static_cast<const char *>(funcList->pdata[i]);
            if (!fname || fname[0] == '\0') {
                continue;
            }
            QByteArray rawName(fname);
            cachedFunctions_.push_back(CachedFunction{
                rawName.toLower(),
                QString::fromUtf8(rawName) + QStringLiteral("()"),
            });
        }
        g_ptr_array_unref(funcList);
    }
    std::sort(cachedFunctions_.begin(), cachedFunctions_.end(),
              [](const CachedFunction &a, const CachedFunction &b) { return a.nameLower < b.nameLower; });

    cacheInitialized_ = true;
}

FilterSuggestionResult FilterSuggestionService::query(const QString &filterText, int cursorPosition) const
{
    FilterSuggestionResult result;
    const QString trimmed = filterText.trimmed();

    // 1. Live Syntax Validation (capture error code to reuse when preamble == trimmed)
    result.syntaxEmpty = trimmed.isEmpty();
    int trimmedErrCode = 0;
    if (result.syntaxEmpty) {
        result.syntaxValid = true;
    } else {
        dfilter_t *df = nullptr;
        df_error_t *err = nullptr;
        if (dfilter_compile_full(trimmed.toUtf8().constData(), &df, &err, DF_EXPAND_MACROS, "TUI")) {
            result.syntaxValid = true;
            dfilter_free(df);
        } else {
            result.syntaxValid = false;
            if (err) {
                trimmedErrCode = err->code;
                if (err->msg) {
                    result.syntaxError = QString::fromUtf8(err->msg);
                }
            }
            df_error_free(&err);
        }
    }

    // 2. Token & Preamble Extraction
    const int textLen = static_cast<int>(filterText.size());
    const int pos = (cursorPosition < 0 || cursorPosition > textLen) ? textLen : cursorPosition;

    int start = pos;
    while (start > 0 && isTokenChar(filterText.at(start - 1).unicode())) {
        --start;
    }
    int end = pos;
    while (end < textLen && isTokenChar(filterText.at(end).unicode())) {
        ++end;
    }

    const QString token = filterText.mid(start, pos - start);
    const QString preamble = filterText.left(start).trimmed();

    result.tokenStart = start;
    result.tokenLength = end - start;

    // 3. Grammatical Context Check
    bool acceptsField = true;
    bool acceptsLogical = false;
    bool acceptsComparison = false;

    if (!preamble.isEmpty()) {
        if (preamble == trimmed) {
            if (result.syntaxValid) {
                acceptsField = false;
                acceptsLogical = true;
            } else {
                acceptsField = (trimmedErrCode == DF_ERROR_UNEXPECTED_END);
            }
        } else {
            df_error_t *df_err = nullptr;
            dfilter_t *test_df = nullptr;
            if (dfilter_compile_full(preamble.toUtf8().constData(), &test_df, &df_err, DF_EXPAND_MACROS, "TUI")) {
                acceptsField = false;
                acceptsLogical = true;
                dfilter_free(test_df);
            } else {
                acceptsField = (df_err && df_err->code == DF_ERROR_UNEXPECTED_END);
                df_error_free(&df_err);
            }
        }

        const QString lastWord = preamble.section(QLatin1Char(' '), -1);
        if (!lastWord.isEmpty()) {
            const QByteArray lastWordUtf8 = lastWord.toUtf8();
            if (proto_registrar_get_byname(lastWordUtf8.constData()) != nullptr ||
                proto_get_id_by_filter_name(lastWordUtf8.constData()) != -1) {
                acceptsComparison = true;
            }
        }
    }

    QSet<QString> seenTexts;
    result.suggestions.reserve(kMaxFieldSuggestions);

    auto addSuggestion = [&](const QString &sText, const QString &sName, const QString &sType,
                             Ptyshark::SuggestionCategory category) {
        if (sText.isEmpty() || seenTexts.contains(sText)) {
            return;
        }
        seenTexts.insert(sText);
        result.suggestions.push_back(FilterSuggestion{sText, sName, sType, category});
    };

    // 4. Comparison Operators
    const bool isWordOpPrefix = !token.isEmpty() && (token.startsWith(QLatin1Char('c'), Qt::CaseInsensitive) ||
                                                     token.startsWith(QLatin1Char('m'), Qt::CaseInsensitive) ||
                                                     token.startsWith(QLatin1Char('i'), Qt::CaseInsensitive));

    if (acceptsComparison || isWordOpPrefix) {
        for (const auto &def : kCompOps) {
            const QString opStr = QString::fromLatin1(def.op);
            if (token.isEmpty() || opStr.startsWith(token, Qt::CaseInsensitive)) {
                addSuggestion(opStr, QString::fromLatin1(def.desc), QStringLiteral("Operator"),
                              Ptyshark::SuggestionCategory::Operator);
            }
        }
    }

    // 5. Logical Operators
    const bool isLogPrefix = !token.isEmpty() && (token.startsWith(QLatin1Char('a'), Qt::CaseInsensitive) ||
                                                  token.startsWith(QLatin1Char('o'), Qt::CaseInsensitive) ||
                                                  token.startsWith(QLatin1Char('x'), Qt::CaseInsensitive) ||
                                                  token.startsWith(QLatin1Char('n'), Qt::CaseInsensitive));

    if (acceptsLogical || isLogPrefix) {
        for (const auto &def : kLogOps) {
            const QString opStr = QString::fromLatin1(def.op);
            if (token.isEmpty() || opStr.startsWith(token, Qt::CaseInsensitive)) {
                addSuggestion(opStr, QString::fromLatin1(def.desc), QStringLiteral("Logical"),
                              Ptyshark::SuggestionCategory::Logical);
            }
        }
    }

    // 6. Common Protocols when both token and preamble are empty
    if (token.isEmpty() && preamble.isEmpty()) {
        for (const char *pName : kCommonProtos) {
            const int pid = proto_get_id_by_filter_name(pName);
            protocol_t *prot = (pid != -1) ? find_protocol_by_id(pid) : nullptr;
            const char *sName = prot ? proto_get_protocol_short_name(prot) : "";
            addSuggestion(QString::fromLatin1(pName), QString::fromUtf8(sName ? sName : ""), QStringLiteral("Protocol"),
                          Ptyshark::SuggestionCategory::Protocol);
        }
    }

    // 7. Field / Protocol Matches
    if (acceptsField || !token.isEmpty()) {
        ensureCacheInitialized();

        const QByteArray tokenUtf8 = token.toUtf8();
        const QByteArray tokenLower = tokenUtf8.toLower();
        const char *tokenData = tokenUtf8.constData();
        const size_t tokenLen = static_cast<size_t>(tokenUtf8.size());

        if (!token.contains(QLatin1Char('.'))) {
            // A. Search Protocols via sorted binary search
            auto protoIt = std::lower_bound(
                cachedProtocols_.cbegin(), cachedProtocols_.cend(), tokenLower,
                [](const CachedProtocol &entry, const QByteArray &key) { return entry.filterNameLower < key; });
            for (; protoIt != cachedProtocols_.cend() && result.suggestions.size() < kMaxProtocolSuggestions;
                 ++protoIt) {
                if (!startsWithAscii(protoIt->filterNameLower, tokenLower)) {
                    break;
                }
                protocol_t *prot = find_protocol_by_id(protoIt->protoId);
                if (!prot || !proto_is_protocol_enabled(prot)) {
                    continue;
                }
                addSuggestion(protoIt->filterName, protoIt->shortName, QStringLiteral("Protocol"),
                              Ptyshark::SuggestionCategory::Protocol);
            }

            // B. Search Display Filter Functions via sorted binary search
            auto funcIt = std::lower_bound(
                cachedFunctions_.cbegin(), cachedFunctions_.cend(), tokenLower,
                [](const CachedFunction &entry, const QByteArray &key) { return entry.nameLower < key; });
            for (; funcIt != cachedFunctions_.cend() && result.suggestions.size() < kMaxFunctionSuggestions; ++funcIt) {
                if (!startsWithAscii(funcIt->nameLower, tokenLower)) {
                    break;
                }
                addSuggestion(funcIt->displayText, QStringLiteral("Display filter function"),
                              QStringLiteral("Function"), Ptyshark::SuggestionCategory::Function);
            }
        } else {
            // C. Search Header Fields within the specified protocol
            QString protoName = token.section(QLatin1Char('.'), 0, 0);
            int protoId = proto_get_id_by_filter_name(protoName.toUtf8().constData());
            if (protoId == -1 && token.startsWith(QLatin1Char('_'))) {
                protoName = token.section(QLatin1Char('.'), 0, 1);
                protoId = proto_get_id_by_filter_name(protoName.toUtf8().constData());
            }

            if (protoId != -1) {
                void *fieldCookie = nullptr;
                for (header_field_info *hf = proto_get_first_protocol_field(protoId, &fieldCookie);
                     hf != nullptr && result.suggestions.size() < kMaxFieldSuggestions;
                     hf = proto_get_next_protocol_field(protoId, &fieldCookie)) {
                    if (hf->same_name_prev_id != -1 || !hf->abbrev) {
                        continue;
                    }
                    if (tokenLen == 0 || g_ascii_strncasecmp(tokenData, hf->abbrev, tokenLen) == 0) {
                        addSuggestion(QString::fromUtf8(hf->abbrev), QString::fromUtf8(hf->name ? hf->name : ""),
                                      QString::fromUtf8(ftype_pretty_name(hf->type)),
                                      Ptyshark::SuggestionCategory::Field);
                    }
                }
            } else {
                // Fallback: zero-allocation UTF-8 match against cached protocols
                const QByteArrayView tokenLowerView(tokenLower);
                for (const CachedProtocol &entry : cachedProtocols_) {
                    if (result.suggestions.size() >= kMaxFieldSuggestions) {
                        break;
                    }
                    const QByteArrayView pfView(entry.filterNameLower);
                    const bool tokenStartsWithProtoDot = tokenLowerView.size() > pfView.size() &&
                                                         tokenLowerView.startsWith(pfView) &&
                                                         tokenLowerView[pfView.size()] == '.';
                    const bool protoStartsWithToken = pfView.startsWith(tokenLowerView);
                    if (!tokenStartsWithProtoDot && !protoStartsWithToken) {
                        continue;
                    }
                    protocol_t *prot = find_protocol_by_id(entry.protoId);
                    if (!prot || !proto_is_protocol_enabled(prot)) {
                        continue;
                    }
                    void *fieldCookie = nullptr;
                    for (header_field_info *hf = proto_get_first_protocol_field(entry.protoId, &fieldCookie);
                         hf != nullptr && result.suggestions.size() < kMaxFieldSuggestions;
                         hf = proto_get_next_protocol_field(entry.protoId, &fieldCookie)) {
                        if (hf->same_name_prev_id != -1 || !hf->abbrev) {
                            continue;
                        }
                        if (g_ascii_strncasecmp(tokenData, hf->abbrev, tokenLen) == 0) {
                            addSuggestion(QString::fromUtf8(hf->abbrev), QString::fromUtf8(hf->name ? hf->name : ""),
                                          QString::fromUtf8(ftype_pretty_name(hf->type)),
                                          Ptyshark::SuggestionCategory::Field);
                        }
                    }
                }
            }
        }
    }

    return result;
}
