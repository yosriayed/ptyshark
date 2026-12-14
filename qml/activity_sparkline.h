// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QmlTui/Core/Items/Item.h>
#include <QmlTui/Core/Primitives/Color.h>
#include <QList>
#include <QPointer>
#include <QString>
#include <QtQml/qqmlregistration.h>

class CaptureController;

class ActivitySparkline : public qmltui::Item
{
    Q_OBJECT
    QML_ELEMENT
    Q_DISABLE_COPY_MOVE(ActivitySparkline)
    Q_MOC_INCLUDE("capture_controller.h")

    Q_PROPERTY(QString interfaceName READ interfaceName WRITE setInterfaceName NOTIFY interfaceNameChanged FINAL)
    Q_PROPERTY(QList<int> points READ points WRITE setPoints NOTIFY pointsChanged FINAL)
    Q_PROPERTY(int revision READ revision WRITE setRevision NOTIFY revisionChanged FINAL)
    Q_PROPERTY(bool selected READ isSelected WRITE setSelected NOTIFY selectedChanged FINAL)
    Q_PROPERTY(qmltui::Color selectedColor READ selectedColor WRITE setSelectedColor NOTIFY selectedColorChanged FINAL)
    Q_PROPERTY(CaptureController *controller READ controller WRITE setController NOTIFY controllerChanged FINAL)

public:
    explicit ActivitySparkline(QObject *parent = nullptr);
    ~ActivitySparkline() override = default;

    QString interfaceName() const { return interfaceName_; }
    void setInterfaceName(const QString &name);

    QList<int> points() const { return points_; }
    void setPoints(const QList<int> &pts);

    int revision() const { return revision_; }
    void setRevision(int rev);

    bool isSelected() const { return selected_; }
    void setSelected(bool sel);

    qmltui::Color selectedColor() const { return selectedColor_; }
    void setSelectedColor(const qmltui::Color &col);

    CaptureController *controller() const { return controller_.data(); }
    void setController(CaptureController *ctrl);

signals:
    void interfaceNameChanged();
    void pointsChanged();
    void revisionChanged();
    void selectedChanged();
    void selectedColorChanged();
    void controllerChanged();

protected:
    void paint(qmltui::TextGridBuffer &buffer, int absX, int absY, const qmltui::ClipRect &clipRect) const override;

private:
    QString interfaceName_;
    QList<int> points_;
    bool pointsSet_ = false;
    int revision_ = 0;
    bool selected_ = false;
    qmltui::Color selectedColor_;
    QPointer<CaptureController> controller_;
};
