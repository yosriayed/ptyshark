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

public:
    explicit ActivitySparkline(QObject *parent = nullptr);
    ~ActivitySparkline() override = default;

    QList<int> points() const { return points_; }
    void setPoints(const QList<int> &pts);

    bool isSelected() const { return selected_; }
    void setSelected(bool sel);

    qmltui::Color selectedColor() const { return selectedColor_; }
    void setSelectedColor(const qmltui::Color &col);

signals:
    void pointsChanged();
    void selectedChanged();
    void selectedColorChanged();

protected:
    void paint(qmltui::TextGridBuffer &buffer, int absX, int absY, const qmltui::ClipRect &clipRect) const override;

private:
    QList<int> points_;
    bool selected_ = false;
    qmltui::Color selectedColor_;
};
