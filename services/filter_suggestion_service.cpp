// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "filter_suggestion_service.h"

#include <QSet>
#include <QVariantList>

#include <epan/dfilter/dfilter.h>
#include <epan/dfilter/dfunctions.h>
#include <epan/proto.h>
#include <epan/ftypes/ftypes.h>
#include <glib.h>

QVariantMap FilterSuggestionService::getFilterSuggestions(const QString &filterText, int cursorPosition) const
{
    QVariantMap result;
    const QString trimmed = filterText.trimmed();

    // 1. Live Syntax Validation
    bool syntaxValid = false;
    bool syntaxEmpty = trimmed.isEmpty();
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
    static const QString tokenChars = QStringLiteral("-.0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ_abcdefghijklmnopqrstuvwxyz");

    int textLen = static_cast<int>(filterText.length());
    int pos = (cursorPosition < 0 || cursorPosition > textLen) ? textLen : cursorPosition;

    int start = pos;
    while (start > 0 && tokenChars.contains(filterText.at(start - 1))) {
        start--;
    }
    int end = pos;
    while (end < textLen && tokenChars.contains(filterText.at(end))) {
        end++;
    }

    QString token = filterText.mid(start, pos - start);
    QString preamble = filterText.left(start).trimmed();

    result[QStringLiteral("tokenStart")] = start;
    result[QStringLiteral("tokenLength")] = end - start;
    result[QStringLiteral("token")] = token;

    // 3. Grammatical Context Check
    bool acceptsField = true;
    bool acceptsLogical = false;
    bool acceptsComparison = false;

    if (!preamble.isEmpty()) {
        df_error_t *df_err = nullptr;
        dfilter_t *test_df = nullptr;
        if (dfilter_compile_full(preamble.toUtf8().constData(), &test_df, &df_err, DF_EXPAND_MACROS, "TUI")) {
            // Preamble is a complete, grammatically valid filter expression
            acceptsField = false;
            acceptsLogical = true;
            dfilter_free(test_df);
        } else {
            if (df_err && df_err->code == DF_ERROR_UNEXPECTED_END) {
                acceptsField = true;
            } else {
                acceptsField = false;
            }
            df_error_free(&df_err);
        }

        // Check if the last word of preamble is a known field or protocol name
        QString lastWord = preamble.section(' ', -1);
        if (!lastWord.isEmpty()) {
            if (proto_registrar_get_byname(lastWord.toUtf8().constData()) != nullptr ||
                proto_get_id_by_filter_name(lastWord.toUtf8().constData()) != -1) {
                acceptsComparison = true;
            }
        }
    }

    QVariantList suggestions;
    QSet<QString> seenTexts;

    auto addSuggestion = [&](const QString &sText, const QString &sName, const QString &sType, const QString &sCat) {
        if (sText.isEmpty() || seenTexts.contains(sText)) return;
        seenTexts.insert(sText);
        QVariantMap item;
        item[QStringLiteral("text")] = sText;
        item[QStringLiteral("name")] = sName;
        item[QStringLiteral("type")] = sType;
        item[QStringLiteral("category")] = sCat;
        suggestions.append(item);
    };

    // 4. Comparison Operators
    struct OpDef { const char *op; const char *desc; };
    static const OpDef compOps[] = {
        {"==", "Equal (eq)"},
        {"!=", "Not equal (ne)"},
        {">", "Greater than (gt)"},
        {"<", "Less than (lt)"},
        {">=", "Greater or equal (ge)"},
        {"<=", "Less or equal (le)"},
        {"contains", "Contains string or bytes"},
        {"matches", "Perl regex match"},
        {"in", "Set membership {v1, v2}"},
        {"~", "Bitwise match"}
    };

    bool isOpPrefix = (!token.isEmpty() && (token.startsWith('=') || token.startsWith('!') ||
                                            token.startsWith('>') || token.startsWith('<') ||
                                            token.startsWith('~') || token.startsWith("c", Qt::CaseInsensitive) ||
                                            token.startsWith("m", Qt::CaseInsensitive) ||
                                            token.startsWith("i", Qt::CaseInsensitive)));

    if (acceptsComparison || isOpPrefix) {
        for (const auto &def : compOps) {
            QString opStr = QString::fromLatin1(def.op);
            if (token.isEmpty() || opStr.startsWith(token, Qt::CaseInsensitive)) {
                addSuggestion(opStr, QString::fromLatin1(def.desc), QStringLiteral("Operator"), QStringLiteral("operator"));
            }
        }
    }

    // 5. Logical Operators
    static const OpDef logOps[] = {
        {"and", "Logical AND (&&)"},
        {"or", "Logical OR (||)"},
        {"xor", "Logical XOR"},
        {"not", "Logical NOT (!)"}
    };

    bool isLogPrefix = (!token.isEmpty() && (token.startsWith("a", Qt::CaseInsensitive) ||
                                             token.startsWith("o", Qt::CaseInsensitive) ||
                                             token.startsWith("x", Qt::CaseInsensitive) ||
                                             token.startsWith("n", Qt::CaseInsensitive)));

    if (acceptsLogical || isLogPrefix) {
        for (const auto &def : logOps) {
            QString opStr = QString::fromLatin1(def.op);
            if (token.isEmpty() || opStr.startsWith(token, Qt::CaseInsensitive)) {
                addSuggestion(opStr, QString::fromLatin1(def.desc), QStringLiteral("Logical"), QStringLiteral("logical"));
            }
        }
    }

    // 6. Common Protocols when both token and preamble are empty
    if (token.isEmpty() && preamble.isEmpty()) {
        static const QStringList commonProtos = {
            QStringLiteral("tcp"),
            QStringLiteral("udp"),
            QStringLiteral("ip"),
            QStringLiteral("ipv6"),
            QStringLiteral("http"),
            QStringLiteral("dns"),
            QStringLiteral("arp"),
            QStringLiteral("icmp"),
            QStringLiteral("tls"),
            QStringLiteral("eth"),
            QStringLiteral("bootp"),
            QStringLiteral("ssh")
        };
        for (const QString &pName : commonProtos) {
            int pid = proto_get_id_by_filter_name(pName.toUtf8().constData());
            protocol_t *prot = (pid != -1) ? find_protocol_by_id(pid) : nullptr;
            const char *sName = prot ? proto_get_protocol_short_name(prot) : "";
            addSuggestion(pName, QString::fromUtf8(sName ? sName : ""), QStringLiteral("Protocol"), QStringLiteral("protocol"));
        }
    }

    // 7. Field / Protocol Matches
    if (acceptsField || !token.isEmpty()) {
        const QByteArray tokenUtf8 = token.toUtf8();
        const char *tokenData = tokenUtf8.constData();
        const size_t tokenLen = static_cast<size_t>(tokenUtf8.length());

        if (token.count('.') == 0) {
            // A. Search Protocols
            void *protoCookie = nullptr;
            for (int protoId = proto_get_first_protocol(&protoCookie);
                 protoId != -1 && suggestions.size() < 40;
                 protoId = proto_get_next_protocol(&protoCookie)) {
                protocol_t *prot = find_protocol_by_id(protoId);
                if (!prot || !proto_is_protocol_enabled(prot)) continue;
                const char *pfname = proto_get_protocol_filter_name(protoId);
                if (!pfname) continue;

                if (tokenLen == 0 || g_ascii_strncasecmp(tokenData, pfname, tokenLen) == 0) {
                    const char *shortName = proto_get_protocol_short_name(prot);
                    addSuggestion(QString::fromUtf8(pfname),
                                  QString::fromUtf8(shortName ? shortName : ""),
                                  QStringLiteral("Protocol"),
                                  QStringLiteral("protocol"));
                }
            }

            // B. Search Display Filter Functions
            GPtrArray *funcList = df_func_name_list();
            if (funcList) {
                for (unsigned i = 0; i < funcList->len && suggestions.size() < 50; ++i) {
                    const char *fname = static_cast<const char *>(funcList->pdata[i]);
                    if (fname && (tokenLen == 0 || g_ascii_strncasecmp(tokenData, fname, tokenLen) == 0)) {
                        addSuggestion(QString::fromUtf8(fname) + QStringLiteral("()"),
                                      QStringLiteral("Display filter function"),
                                      QStringLiteral("Function"),
                                      QStringLiteral("function"));
                    }
                }
                g_ptr_array_unref(funcList);
            }
        } else {
            // C. Search Header Fields within the specified protocol
            QString protoName = token.section('.', 0, 0);
            int protoId = proto_get_id_by_filter_name(protoName.toUtf8().constData());
            if (protoId == -1 && token.startsWith('_')) {
                protoName = token.section('.', 0, 1);
                protoId = proto_get_id_by_filter_name(protoName.toUtf8().constData());
            }

            if (protoId != -1) {
                void *fieldCookie = nullptr;
                for (header_field_info *hf = proto_get_first_protocol_field(protoId, &fieldCookie);
                     hf != nullptr && suggestions.size() < 60;
                     hf = proto_get_next_protocol_field(protoId, &fieldCookie)) {
                    if (hf->same_name_prev_id != -1 || !hf->abbrev) continue;

                    if (tokenLen == 0 || g_ascii_strncasecmp(tokenData, hf->abbrev, tokenLen) == 0) {
                        addSuggestion(QString::fromUtf8(hf->abbrev),
                                      QString::fromUtf8(hf->name ? hf->name : ""),
                                      QString::fromUtf8(ftype_pretty_name(hf->type)),
                                      QStringLiteral("field"));
                    }
                }
            } else {
                // Fallback: iterate protocols
                void *protoCookie = nullptr;
                for (int pid = proto_get_first_protocol(&protoCookie);
                     pid != -1 && suggestions.size() < 60;
                     pid = proto_get_next_protocol(&protoCookie)) {
                    protocol_t *prot = find_protocol_by_id(pid);
                    if (!prot || !proto_is_protocol_enabled(prot)) continue;
                    const char *pfname = proto_get_protocol_filter_name(pid);
                    if (!pfname) continue;
                    QString pfStr = QString::fromUtf8(pfname);
                    if (token.startsWith(pfStr + '.') || pfStr.startsWith(token)) {
                        void *fieldCookie = nullptr;
                        for (header_field_info *hf = proto_get_first_protocol_field(pid, &fieldCookie);
                             hf != nullptr && suggestions.size() < 60;
                             hf = proto_get_next_protocol_field(pid, &fieldCookie)) {
                            if (hf->same_name_prev_id != -1 || !hf->abbrev) continue;
                            if (g_ascii_strncasecmp(tokenData, hf->abbrev, tokenLen) == 0) {
                                addSuggestion(QString::fromUtf8(hf->abbrev),
                                              QString::fromUtf8(hf->name ? hf->name : ""),
                                              QString::fromUtf8(ftype_pretty_name(hf->type)),
                                              QStringLiteral("field"));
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
