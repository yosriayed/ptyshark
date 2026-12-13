// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>
#include <QVariantMap>

class FilterSuggestionService
{
public:
    FilterSuggestionService() = default;
    ~FilterSuggestionService() = default;

    QVariantMap getFilterSuggestions(const QString &filterText, int cursorPosition = -1) const;
};
