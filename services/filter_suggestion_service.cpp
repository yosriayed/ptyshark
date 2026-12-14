// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "filter_suggestion_service.h"
#include "wstui_types.h"

#include <QByteArray>
#include <QSet>
#include <QVariantList>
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

} // namespace

QVariantMap FilterSuggestionService::filterSuggestions(const QString &filterText, int cursorPosition) const
{
    QVariantMap result;
    const QString trimmed = filterText.trimmed();

    // 1. Live Syntax Validation
    bool syntaxValid = false;
    const bool syntaxEmpty = trimmed.isEmpty();
    QString syntaxError;

    if (syntaxEmpty) {
        syntaxValid = true;
    } else {
        dfilter_t *df = nullptr;
        df_error_t *err = nullptr;
        if (dfilter_compile(trimmed.toUtf8().constData(), &df, &err)) {
            syntaxValid = true;
            dfilter_free(df);
        } else {
            syntaxValid = false;
            if (err && err->msg) {
                syntaxError = QString::fromUtf8(err->msg);
            }
            df_error_free(&err);
        }
    }

    result[QStringLiteral("syntaxValid")] = syntaxValid;
    result[QStringLiteral("syntaxError")] = syntaxError;
    result[QStringLiteral("syntaxEmpty")] = syntaxEmpty;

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

    result[QStringLiteral("tokenStart")] = start;
    result[QStringLiteral("tokenLength")] = end - start;

    // 3. Grammatical Context Check
    bool acceptsField = true;
    bool acceptsLogical = false;
    bool acceptsComparison = false;

    if (!preamble.isEmpty()) {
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

        const QString lastWord = preamble.section(QLatin1Char(' '), -1);
        if (!lastWord.isEmpty()) {
            const QByteArray lastWordUtf8 = lastWord.toUtf8();
            if (proto_registrar_get_byname(lastWordUtf8.constData()) != nullptr ||
                proto_get_id_by_filter_name(lastWordUtf8.constData()) != -1) {
                acceptsComparison = true;
            }
        }
    }

    QVariantList suggestions;
    QSet<QString> seenTexts;

    auto addSuggestion = [&](const QString &sText, const QString &sName, const QString &sType,
                             Wstui::SuggestionCategory category) {
        if (sText.isEmpty() || seenTexts.contains(sText)) {
            return;
        }
        seenTexts.insert(sText);
        QVariantMap item;
        item[QStringLiteral("text")] = sText;
        item[QStringLiteral("name")] = sName;
        item[QStringLiteral("type")] = sType;
        item[QStringLiteral("category")] = static_cast<int>(category);
        suggestions.append(item);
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
                              Wstui::SuggestionCategory::Operator);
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
                              Wstui::SuggestionCategory::Logical);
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
                          Wstui::SuggestionCategory::Protocol);
        }
    }

    // 7. Field / Protocol Matches
    if (acceptsField || !token.isEmpty()) {
        const QByteArray tokenUtf8 = token.toUtf8();
        const char *tokenData = tokenUtf8.constData();
        const size_t tokenLen = static_cast<size_t>(tokenUtf8.size());

        if (!token.contains(QLatin1Char('.'))) {
            // A. Search Protocols
            void *protoCookie = nullptr;
            for (int protoId = proto_get_first_protocol(&protoCookie);
                 protoId != -1 && suggestions.size() < kMaxProtocolSuggestions;
                 protoId = proto_get_next_protocol(&protoCookie)) {
                protocol_t *prot = find_protocol_by_id(protoId);
                if (!prot || !proto_is_protocol_enabled(prot)) {
                    continue;
                }
                const char *pfname = proto_get_protocol_filter_name(protoId);
                if (!pfname) {
                    continue;
                }
                if (tokenLen == 0 || g_ascii_strncasecmp(tokenData, pfname, tokenLen) == 0) {
                    const char *shortName = proto_get_protocol_short_name(prot);
                    addSuggestion(QString::fromUtf8(pfname), QString::fromUtf8(shortName ? shortName : ""),
                                  QStringLiteral("Protocol"), Wstui::SuggestionCategory::Protocol);
                }
            }

            // B. Search Display Filter Functions
            GPtrArray *funcList = df_func_name_list();
            if (funcList) {
                for (unsigned i = 0; i < funcList->len && suggestions.size() < kMaxFunctionSuggestions; ++i) {
                    const char *fname = static_cast<const char *>(funcList->pdata[i]);
                    if (fname && (tokenLen == 0 || g_ascii_strncasecmp(tokenData, fname, tokenLen) == 0)) {
                        addSuggestion(QString::fromUtf8(fname) + QStringLiteral("()"),
                                      QStringLiteral("Display filter function"), QStringLiteral("Function"),
                                      Wstui::SuggestionCategory::Function);
                    }
                }
                g_ptr_array_unref(funcList);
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
                     hf != nullptr && suggestions.size() < kMaxFieldSuggestions;
                     hf = proto_get_next_protocol_field(protoId, &fieldCookie)) {
                    if (hf->same_name_prev_id != -1 || !hf->abbrev) {
                        continue;
                    }
                    if (tokenLen == 0 || g_ascii_strncasecmp(tokenData, hf->abbrev, tokenLen) == 0) {
                        addSuggestion(QString::fromUtf8(hf->abbrev), QString::fromUtf8(hf->name ? hf->name : ""),
                                      QString::fromUtf8(ftype_pretty_name(hf->type)), Wstui::SuggestionCategory::Field);
                    }
                }
            } else {
                // Fallback: iterate protocols
                void *protoCookie = nullptr;
                for (int pid = proto_get_first_protocol(&protoCookie);
                     pid != -1 && suggestions.size() < kMaxFieldSuggestions;
                     pid = proto_get_next_protocol(&protoCookie)) {
                    protocol_t *prot = find_protocol_by_id(pid);
                    if (!prot || !proto_is_protocol_enabled(prot)) {
                        continue;
                    }
                    const char *pfname = proto_get_protocol_filter_name(pid);
                    if (!pfname) {
                        continue;
                    }
                    const QString pfStr = QString::fromUtf8(pfname);
                    if (token.startsWith(pfStr + QLatin1Char('.')) || pfStr.startsWith(token)) {
                        void *fieldCookie = nullptr;
                        for (header_field_info *hf = proto_get_first_protocol_field(pid, &fieldCookie);
                             hf != nullptr && suggestions.size() < kMaxFieldSuggestions;
                             hf = proto_get_next_protocol_field(pid, &fieldCookie)) {
                            if (hf->same_name_prev_id != -1 || !hf->abbrev) {
                                continue;
                            }
                            if (g_ascii_strncasecmp(tokenData, hf->abbrev, tokenLen) == 0) {
                                addSuggestion(
                                    QString::fromUtf8(hf->abbrev), QString::fromUtf8(hf->name ? hf->name : ""),
                                    QString::fromUtf8(ftype_pretty_name(hf->type)), Wstui::SuggestionCategory::Field);
                            }
                        }
                    }
                }
            }
        }
    }

    result[QStringLiteral("suggestions")] = suggestions;
    return result;
}
