// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QString>
#include <QVector>
#include <QtQml/qqmlregistration.h>

#include "services/filter_suggestion_service.h"

class FilterSuggestionModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("FilterSuggestionModel is owned by CaptureController")
    Q_DISABLE_COPY_MOVE(FilterSuggestionModel)

    Q_PROPERTY(int count READ count NOTIFY countChanged FINAL)
    Q_PROPERTY(bool syntaxValid READ syntaxValid NOTIFY syntaxChanged FINAL)
    Q_PROPERTY(bool syntaxEmpty READ syntaxEmpty NOTIFY syntaxChanged FINAL)
    Q_PROPERTY(QString syntaxError READ syntaxError NOTIFY syntaxChanged FINAL)
    Q_PROPERTY(int tokenStart READ tokenStart NOTIFY tokenChanged FINAL)
    Q_PROPERTY(int tokenLength READ tokenLength NOTIFY tokenChanged FINAL)

public:
    enum class Role : int {
        Text = Qt::UserRole + 1,
        Name,
        Type,
        Category,
    };
    Q_ENUM(Role)

    explicit FilterSuggestionModel(QObject *parent = nullptr);
    ~FilterSuggestionModel() override = default;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(suggestions_.size()); }
    bool syntaxValid() const { return syntaxValid_; }
    bool syntaxEmpty() const { return syntaxEmpty_; }
    QString syntaxError() const { return syntaxError_; }
    int tokenStart() const { return tokenStart_; }
    int tokenLength() const { return tokenLength_; }

    Q_INVOKABLE void update(const QString &filterText, int cursorPosition = -1);
    Q_INVOKABLE void clear();
    Q_INVOKABLE QString textAt(int row) const;
    void resetCache();

signals:
    void countChanged();
    void syntaxChanged();
    void tokenChanged();

private:
    FilterSuggestionService service_;
    QVector<FilterSuggestion> suggestions_;
    QString lastFilterText_;
    int lastCursorPosition_ = -2;
    bool hasLastQuery_ = false;
    bool syntaxValid_ = true;
    bool syntaxEmpty_ = true;
    QString syntaxError_;
    int tokenStart_ = 0;
    int tokenLength_ = 0;
};
