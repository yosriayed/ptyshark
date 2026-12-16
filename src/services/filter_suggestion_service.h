// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

#include "core/ptyshark_types.h"

struct FilterSuggestion {
    QString text;
    QString name;
    QString type;
    Ptyshark::SuggestionCategory category = Ptyshark::SuggestionCategory::Field;
};

struct FilterSuggestionResult {
    bool syntaxValid = true;
    bool syntaxEmpty = true;
    QString syntaxError;
    int tokenStart = 0;
    int tokenLength = 0;
    QVector<FilterSuggestion> suggestions;
};

class FilterSuggestionService
{
public:
    FilterSuggestionService() = default;
    ~FilterSuggestionService() = default;

    FilterSuggestionResult query(const QString &filterText, int cursorPosition = -1) const;
    void resetCache() const;

private:
    struct CachedProtocol {
        QByteArray filterNameLower;
        QString filterName;
        QString shortName;
        int protoId = -1;
    };

    struct CachedFunction {
        QByteArray nameLower;
        QString displayText;
    };

    void ensureCacheInitialized() const;

    mutable bool cacheInitialized_ = false;
    mutable QVector<CachedProtocol> cachedProtocols_;
    mutable QVector<CachedFunction> cachedFunctions_;
};
