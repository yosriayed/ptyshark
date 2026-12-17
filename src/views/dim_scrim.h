// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QmlTui/Core/Items/Item.h>
#include <QtQml/qqmlregistration.h>

class DimScrim : public qmltui::Item
{
    Q_OBJECT
    QML_ELEMENT
    Q_DISABLE_COPY_MOVE(DimScrim)

public:
    explicit DimScrim(QObject *parent = nullptr);
    ~DimScrim() override = default;

protected:
    void paint(qmltui::TextGridBuffer &buffer, int absX, int absY, const qmltui::ClipRect &clipRect) const override;
};
