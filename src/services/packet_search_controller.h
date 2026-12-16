// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <config.h>

#include <QModelIndex>
#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>
#include <functional>

#include <epan/cfile.h>

#include "core/ptyshark_types.h"

struct field_info;

class PacketBytesController;
class PacketListProxyModel;

struct PacketSearchHost {
    capture_file *capture = nullptr;
    PacketListProxyModel *packets = nullptr;
    PacketBytesController *packetBytes = nullptr;

    std::function<bool()> isInitialized;
    std::function<bool()> isBusy;
    std::function<void(bool)> setBusy;
    std::function<void(int)> selectRow;
    std::function<void(field_info *)> selectMatchedField;
    std::function<void(const QString &)> report;
};

class PacketSearchController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("PacketSearchController is owned by CaptureController")
    Q_DISABLE_COPY_MOVE(PacketSearchController)

    Q_PROPERTY(Ptyshark::FindMode mode READ mode WRITE setMode NOTIFY optionsChanged FINAL)
    Q_PROPERTY(Ptyshark::FindScope scope READ scope WRITE setScope NOTIFY optionsChanged FINAL)
    Q_PROPERTY(bool caseSensitive READ caseSensitive WRITE setCaseSensitive NOTIFY optionsChanged FINAL)
    Q_PROPERTY(QString lastQuery READ lastQuery NOTIFY lastSearchChanged FINAL)
    Q_PROPERTY(bool hasLastSearch READ hasLastSearch NOTIFY lastSearchChanged FINAL)
    Q_PROPERTY(bool lastMatchFound READ lastMatchFound NOTIFY lastSearchChanged FINAL)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastSearchChanged FINAL)

public:
    explicit PacketSearchController(QObject *parent = nullptr);
    ~PacketSearchController() override = default;

    void bindHost(PacketSearchHost host) { host_ = std::move(host); }

    Ptyshark::FindMode mode() const { return mode_; }
    void setMode(Ptyshark::FindMode mode);

    Ptyshark::FindScope scope() const { return scope_; }
    void setScope(Ptyshark::FindScope scope);

    bool caseSensitive() const { return caseSensitive_; }
    void setCaseSensitive(bool caseSensitive);

    QString lastQuery() const { return lastQuery_; }
    bool hasLastSearch() const { return !lastQuery_.isEmpty(); }
    bool lastMatchFound() const { return lastMatchFound_; }
    QString lastError() const { return lastError_; }

    Q_INVOKABLE void nextMode();
    Q_INVOKABLE void nextScope();
    Q_INVOKABLE void toggleCaseSensitive();

    Q_INVOKABLE bool find(const QString &query, bool forward = true);
    Q_INVOKABLE bool findWithOptions(const QString &query, Ptyshark::FindMode mode, Ptyshark::FindScope scope,
                                     bool caseSensitive, bool forward = true);
    Q_INVOKABLE bool findNext();
    Q_INVOKABLE bool findPrevious();
    Q_INVOKABLE bool goToFrame(int frameNumber);

    Q_INVOKABLE static QString composeFieldFilter(const QString &currentFilter, const QString &fieldExpr,
                                                  Ptyshark::FieldFilterAction action);

signals:
    void optionsChanged();
    void lastSearchChanged();

private:
    void setSearchResult(bool found, const QString &error);

    PacketSearchHost host_;
    Ptyshark::FindMode mode_ = Ptyshark::FindMode::DisplayFilter;
    Ptyshark::FindScope scope_ = Ptyshark::FindScope::PacketDetails;
    bool caseSensitive_ = false;
    QString lastQuery_;
    bool lastMatchFound_ = true;
    QString lastError_;
};
