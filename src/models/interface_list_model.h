// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QString>
#include <QVector>
#include <QtQml/qqmlregistration.h>

class InterfaceStatistics;

struct CaptureInterfaceEntry {
    QString name;
    QString description;
    bool loopback = false;
    bool active = false;
    unsigned rate = 0;
    QList<int> points;
};

class InterfaceListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("InterfaceListModel is owned by AppContext")
    Q_DISABLE_COPY_MOVE(InterfaceListModel)

    Q_PROPERTY(int count READ count NOTIFY countChanged FINAL)
    Q_PROPERTY(bool pickerOpen READ isPickerOpen WRITE setPickerOpen NOTIFY pickerOpenChanged FINAL)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged FINAL)
    Q_PROPERTY(int highlightedRow READ highlightedRow WRITE setHighlightedRow NOTIFY highlightedRowChanged FINAL)
    Q_PROPERTY(QString highlightedSummary READ highlightedSummary NOTIFY highlightedSummaryChanged FINAL)

public:
    enum class Role : int {
        Name = Qt::UserRole + 1,
        Description,
        Loopback,
        Active,
        Rate,
        Points,
    };
    Q_ENUM(Role)

    explicit InterfaceListModel(QObject *parent = nullptr);
    ~InterfaceListModel() override;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(entries_.size()); }
    bool isPickerOpen() const { return pickerOpen_; }
    void setPickerOpen(bool open);
    QString lastError() const { return lastError_; }
    int highlightedRow() const { return highlightedRow_; }
    void setHighlightedRow(int row);
    QString highlightedSummary() const;

    const QVector<CaptureInterfaceEntry> &entries() const { return entries_; }
    Q_INVOKABLE QString interfaceNameAt(int row) const;
    QString defaultInterfaceName() const;

    Q_INVOKABLE void refresh();
    void ensureRefreshed();
    void setSamplingSuspended(bool suspended);
    void startStatsIfNeeded();
    void shutdown();

signals:
    void countChanged();
    void pickerOpenChanged();
    void lastErrorChanged();
    void highlightedRowChanged();
    void highlightedSummaryChanged();
    void reportMessage(const QString &message);

private:
    void ensureStats();
    void onStatisticsUpdated();
    void syncSamplingState();

    QVector<CaptureInterfaceEntry> entries_;
    InterfaceStatistics *stats_ = nullptr;
    bool discovered_ = false;
    bool pickerOpen_ = false;
    bool samplingSuspended_ = false;
    int highlightedRow_ = 0;
    QString lastError_;
};
