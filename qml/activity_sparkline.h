// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QmlTui/Core/Items/Item.h>
#include <QmlTui/Core/Primitives/Color.h>
#include <QQmlEngine>
#include <QString>
#include "capture_controller.h"

class ActivitySparkline : public qmltui::Item
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString interfaceName READ interfaceName WRITE setInterfaceName NOTIFY interfaceNameChanged)
    Q_PROPERTY(QList<int> points READ points WRITE setPoints NOTIFY pointsChanged)
    Q_PROPERTY(int revision READ revision WRITE setRevision NOTIFY revisionChanged)
    Q_PROPERTY(bool isSelected READ isSelected WRITE setIsSelected NOTIFY isSelectedChanged)
    Q_PROPERTY(qmltui::Color selectedColor READ selectedColor WRITE setSelectedColor NOTIFY selectedColorChanged)
    Q_PROPERTY(CaptureController *controller READ controller WRITE setController NOTIFY controllerChanged)

public:
    explicit ActivitySparkline(QObject *parent = nullptr);
    ~ActivitySparkline() override = default;

    QString interfaceName() const { return interfaceName_; }
    void setInterfaceName(const QString &name);

    QList<int> points() const { return points_; }
    void setPoints(const QList<int> &pts);

    int revision() const { return revision_; }
    void setRevision(int rev);

    bool isSelected() const { return isSelected_; }
    void setIsSelected(bool sel);

    qmltui::Color selectedColor() const { return selectedColor_; }
    void setSelectedColor(const qmltui::Color &col);

    CaptureController *controller() const { return controller_; }
    void setController(CaptureController *ctrl);

    void paint(qmltui::TextGridBuffer &buffer, int absX, int absY,
               const qmltui::ClipRect &clipRect) const override;

signals:
    void interfaceNameChanged();
    void pointsChanged();
    void revisionChanged();
    void isSelectedChanged();
    void selectedColorChanged();
    void controllerChanged();

private:
    QString interfaceName_;
    QList<int> points_;
    bool pointsSet_ = false;
    int revision_ = 0;
    bool isSelected_ = false;
    qmltui::Color selectedColor_;
    CaptureController *controller_ = nullptr;
};
