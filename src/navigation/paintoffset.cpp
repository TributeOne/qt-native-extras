// SPDX-License-Identifier: BSD-3-Clause
#include "paintoffset_p.h"

#include <QMatrix4x4>
#include <QSGTransformNode>

namespace NativeExtras {

PaintOffset::PaintOffset(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents); // it draws nothing, but only then updatePaintNode() is called
}

void PaintOffset::setDx(qreal dx)
{
    if (dx == m_dx)
        return;
    m_dx = dx;
    update();
    emit dxChanged();
}

// Qt sets the item's transform node when the item itself moves, and before this function. So the
// offset stays as long as nothing but this moves the item: RouteFrame.qml keeps it at 0, 0.
QSGNode *PaintOffset::updatePaintNode(QSGNode *, UpdatePaintNodeData *data)
{
    QMatrix4x4 matrix;
    matrix.translate(float(m_dx), 0);
    if (data->transformNode->matrix() != matrix)
        data->transformNode->setMatrix(matrix);
    return nullptr;
}

} // namespace NativeExtras
