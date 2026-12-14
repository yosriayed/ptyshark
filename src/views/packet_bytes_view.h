// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QmlTui/Core/Items/Item.h>
#include <QmlTui/Core/Primitives/Color.h>
#include <QPointer>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include "models/packet_bytes_controller.h"

class PacketBytesView : public qmltui::Item
{
    Q_OBJECT
    QML_ELEMENT
    Q_DISABLE_COPY_MOVE(PacketBytesView)

    Q_PROPERTY(PacketBytesController *source READ source WRITE setSource NOTIFY sourceChanged FINAL)
    Q_PROPERTY(qmltui::Color offsetColor READ offsetColor WRITE setOffsetColor NOTIFY colorsChanged FINAL)
    Q_PROPERTY(qmltui::Color textColor READ textColor WRITE setTextColor NOTIFY colorsChanged FINAL)
    Q_PROPERTY(qmltui::Color fieldFg READ fieldFg WRITE setFieldFg NOTIFY colorsChanged FINAL)
    Q_PROPERTY(qmltui::Color fieldBg READ fieldBg WRITE setFieldBg NOTIFY colorsChanged FINAL)
    Q_PROPERTY(qmltui::Color byteFg READ byteFg WRITE setByteFg NOTIFY colorsChanged FINAL)
    Q_PROPERTY(qmltui::Color byteBg READ byteBg WRITE setByteBg NOTIFY colorsChanged FINAL)

public:
    explicit PacketBytesView(QObject *parent = nullptr);
    ~PacketBytesView() override = default;

    PacketBytesController *source() const { return source_.data(); }
    void setSource(PacketBytesController *source);

    qmltui::Color offsetColor() const { return offsetColor_; }
    void setOffsetColor(const qmltui::Color &color);

    qmltui::Color textColor() const { return textColor_; }
    void setTextColor(const qmltui::Color &color);

    qmltui::Color fieldFg() const { return fieldFg_; }
    void setFieldFg(const qmltui::Color &color);

    qmltui::Color fieldBg() const { return fieldBg_; }
    void setFieldBg(const qmltui::Color &color);

    qmltui::Color byteFg() const { return byteFg_; }
    void setByteFg(const qmltui::Color &color);

    qmltui::Color byteBg() const { return byteBg_; }
    void setByteBg(const qmltui::Color &color);

    Q_INVOKABLE int byteOffsetAt(int col, int row) const;
    Q_INVOKABLE QString headerTextForWidth(int availableWidth) const;

signals:
    void sourceChanged();
    void colorsChanged();

protected:
    void paint(qmltui::TextGridBuffer &buffer, int absX, int absY, const qmltui::ClipRect &clipRect) const override;

private:
    void syncImplicitSize();

    QPointer<PacketBytesController> source_;
    qmltui::Color offsetColor_;
    qmltui::Color textColor_;
    qmltui::Color fieldFg_;
    qmltui::Color fieldBg_;
    qmltui::Color byteFg_;
    qmltui::Color byteBg_;
};
