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
    if (!index.isValid() || index.parent().isValid()) {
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
    beginResetModel();
    suggestions_ = std::move(res.suggestions);
    endResetModel();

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
    if (!suggestions_.isEmpty()) {
        beginResetModel();
        suggestions_.clear();
        endResetModel();
        emit countChanged();
    }
    if (tokenStart_ != 0 || tokenLength_ != 0) {
        tokenStart_ = 0;
        tokenLength_ = 0;
        emit tokenChanged();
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
