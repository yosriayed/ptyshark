// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QmlTui/Core/Items/Item.h>
#include <QmlTui/Core/Primitives/Color.h>
#include <QList>
#include <QtQml/qqmlregistration.h>

class ActivitySparkline : public qmltui::Item
{
    Q_OBJECT
    QML_ELEMENT
    Q_DISABLE_COPY_MOVE(ActivitySparkline)

    Q_PROPERTY(QList<int> points READ points WRITE setPoints NOTIFY pointsChanged FINAL)
    Q_PROPERTY(bool selected READ isSelected WRITE setSelected NOTIFY selectedChanged FINAL)
    Q_PROPERTY(qmltui::Color selectedColor READ selectedColor WRITE setSelectedColor NOTIFY selectedColorChanged FINAL)
    Q_PROPERTY(qmltui::Color lowColor READ lowColor WRITE setLowColor NOTIFY paletteChanged FINAL)
    Q_PROPERTY(qmltui::Color mediumColor READ mediumColor WRITE setMediumColor NOTIFY paletteChanged FINAL)
    Q_PROPERTY(qmltui::Color elevatedColor READ elevatedColor WRITE setElevatedColor NOTIFY paletteChanged FINAL)
    Q_PROPERTY(qmltui::Color highColor READ highColor WRITE setHighColor NOTIFY paletteChanged FINAL)
    Q_PROPERTY(qmltui::Color criticalColor READ criticalColor WRITE setCriticalColor NOTIFY paletteChanged FINAL)

public:
    explicit ActivitySparkline(QObject *parent = nullptr);
    ~ActivitySparkline() override = default;

    QList<int> points() const { return points_; }
    void setPoints(const QList<int> &pts);

    bool isSelected() const { return selected_; }
    void setSelected(bool sel);

    qmltui::Color selectedColor() const { return selectedColor_; }
    void setSelectedColor(const qmltui::Color &col);

    qmltui::Color lowColor() const { return lowColor_; }
    void setLowColor(const qmltui::Color &col);

    qmltui::Color mediumColor() const { return mediumColor_; }
    void setMediumColor(const qmltui::Color &col);

    qmltui::Color elevatedColor() const { return elevatedColor_; }
    void setElevatedColor(const qmltui::Color &col);

    qmltui::Color highColor() const { return highColor_; }
    void setHighColor(const qmltui::Color &col);

    qmltui::Color criticalColor() const { return criticalColor_; }
    void setCriticalColor(const qmltui::Color &col);

signals:
    void pointsChanged();
    void selectedChanged();
    void selectedColorChanged();
    void paletteChanged();

protected:
    void paint(qmltui::TextGridBuffer &buffer, int absX, int absY, const qmltui::ClipRect &clipRect) const override;

private:
    QList<int> points_;
    bool selected_ = false;
    qmltui::Color selectedColor_;
    qmltui::Color lowColor_;
    qmltui::Color mediumColor_;
    qmltui::Color elevatedColor_;
    qmltui::Color highColor_;
    qmltui::Color criticalColor_;
};
