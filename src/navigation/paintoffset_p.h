// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QQuickItem>

namespace NativeExtras {

// Draws its children `dx` to the right of where they are. Touches, hovering and every position
// Qt Quick calculates stay with the items (Flutter's FractionalTranslation with
// transformHitTests: false). For RouteFrame.qml, not for apps.
class PaintOffset : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(qreal dx READ dx WRITE setDx NOTIFY dxChanged FINAL)

public:
    explicit PaintOffset(QQuickItem *parent = nullptr);

    qreal dx() const { return m_dx; }
    void setDx(qreal dx);

signals:
    void dxChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *node, UpdatePaintNodeData *data) override;

private:
    qreal m_dx = 0;
};

} // namespace NativeExtras
