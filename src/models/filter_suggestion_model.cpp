// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "models/filter_suggestion_model.h"

FilterSuggestionModel::FilterSuggestionModel(QObject *parent) : QAbstractListModel(parent) {}

int FilterSuggestionModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(suggestions_.size());
}

QVariant FilterSuggestionModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.parent().isValid() || index.column() != 0) {
        return QVariant();
    }
    const int row = index.row();
    if (row < 0 || row >= suggestions_.size()) {
        return QVariant();
    }
    const FilterSuggestion &item = suggestions_.at(row);
    switch (role) {
    case Qt::DisplayRole:
    case static_cast<int>(Role::Text):
        return item.text;
    case static_cast<int>(Role::Name):
        return item.name;
    case static_cast<int>(Role::Type):
        return item.type;
    case static_cast<int>(Role::Category):
        return static_cast<int>(item.category);
    default:
        return QVariant();
    }
}

QHash<int, QByteArray> FilterSuggestionModel::roleNames() const
{
    static const QHash<int, QByteArray> roles = {
        {static_cast<int>(Role::Text), "text"},
        {static_cast<int>(Role::Name), "name"},
        {static_cast<int>(Role::Type), "type"},
        {static_cast<int>(Role::Category), "category"},
    };
    return roles;
}

void FilterSuggestionModel::update(const QString &filterText, int cursorPosition)
{
    if (hasLastQuery_ && lastFilterText_ == filterText && lastCursorPosition_ == cursorPosition) {
        return;
    }
    lastFilterText_ = filterText;
    lastCursorPosition_ = cursorPosition;
    hasLastQuery_ = true;

    FilterSuggestionResult res = service_.query(filterText, cursorPosition);

    const bool syntaxUpdated =
        (syntaxValid_ != res.syntaxValid) || (syntaxEmpty_ != res.syntaxEmpty) || (syntaxError_ != res.syntaxError);
    syntaxValid_ = res.syntaxValid;
    syntaxEmpty_ = res.syntaxEmpty;
    syntaxError_ = std::move(res.syntaxError);

    const bool tokenUpdated = (tokenStart_ != res.tokenStart) || (tokenLength_ != res.tokenLength);
    tokenStart_ = res.tokenStart;
    tokenLength_ = res.tokenLength;

    const int prevCount = static_cast<int>(suggestions_.size());
    bool listChanged = (suggestions_.size() != res.suggestions.size());
    if (!listChanged) {
        for (qsizetype i = 0; i < suggestions_.size(); ++i) {
            if (suggestions_.at(i).text != res.suggestions.at(i).text ||
                suggestions_.at(i).name != res.suggestions.at(i).name ||
                suggestions_.at(i).type != res.suggestions.at(i).type ||
                suggestions_.at(i).category != res.suggestions.at(i).category) {
                listChanged = true;
                break;
            }
        }
    }
    if (listChanged) {
        beginResetModel();
        suggestions_ = std::move(res.suggestions);
        endResetModel();
    }

    if (static_cast<int>(suggestions_.size()) != prevCount) {
        emit countChanged();
    }
    if (syntaxUpdated) {
        emit syntaxChanged();
    }
    if (tokenUpdated) {
        emit tokenChanged();
    }
}

void FilterSuggestionModel::clear()
{
    hasLastQuery_ = false;
    lastFilterText_.clear();
    lastCursorPosition_ = -2;
    const bool hadSuggestions = !suggestions_.isEmpty();
    const bool hadToken = (tokenStart_ != 0 || tokenLength_ != 0);
    const bool hadSyntax = (!syntaxValid_ || !syntaxEmpty_ || !syntaxError_.isEmpty());

    if (hadSuggestions) {
        beginResetModel();
        suggestions_.clear();
        tokenStart_ = 0;
        tokenLength_ = 0;
        syntaxValid_ = true;
        syntaxEmpty_ = true;
        syntaxError_.clear();
        endResetModel();
        emit countChanged();
    } else {
        tokenStart_ = 0;
        tokenLength_ = 0;
        syntaxValid_ = true;
        syntaxEmpty_ = true;
        syntaxError_.clear();
    }
    if (hadToken) {
        emit tokenChanged();
    }
    if (hadSyntax) {
        emit syntaxChanged();
    }
}

QString FilterSuggestionModel::textAt(int row) const
{
    if (row < 0 || row >= suggestions_.size()) {
        return QString();
    }
    return suggestions_.at(row).text;
}

void FilterSuggestionModel::resetCache()
{
    hasLastQuery_ = false;
    lastFilterText_.clear();
    lastCursorPosition_ = -2;
    service_.resetCache();
}
