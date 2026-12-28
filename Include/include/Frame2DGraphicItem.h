#pragma once

#include "FrameImageViewExport.h"
#include "Frame2DGraphic.h"

#include <QObject>
#include <QGraphicsItem>
#include <QRectF>

// 2D 图形图元（QGraphicsItem）：渲染 + 手柄交互，几何读写全部委托给 Frame2DGraphicBase。
// 场景原点即图像原点，坐标即图像像素。手柄尺寸按屏幕像素恒定（视图缩放时由 setViewScale 同步）。
class FRAMEIMAGEVIEW_API Frame2DGraphicItem : public QObject, public QGraphicsItem
{
    Q_OBJECT
public:
    Frame2DGraphicItem(Frame2DGraphicBase* graphic, bool editable, QGraphicsItem* parent = nullptr);

    Frame2DGraphicBase* graphic() const { return m_g; }
    bool editable() const { return m_edit; }
    void setEditable(bool on) { m_edit = on; }

    void setViewScale(qreal s);              // 视图缩放系数（场景→屏幕）
    qreal viewScale() const { return m_scale; }
    void setImageRect(const QRectF& r) { m_imageRect = r; }
    void setSelectedGraphic(bool on);
    bool selectedGraphic() const { return m_selected; }
    void refresh();                          // 图形数据变化后更新包围盒并重绘

    QRectF boundingRect() const override;
    void paint(QPainter* p, const QStyleOptionGraphicsItem* opt, QWidget* w) override;

signals:
    void pressed();   // 点击到图元（请求选中）
    void edited();    // 手柄/整体拖动导致几何变化

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent* e) override;
    void mouseMoveEvent(QGraphicsSceneMouseEvent* e) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent* e) override;

private:
    int  handleAt(const QPointF& pos) const;
    bool bodyContains(const QPointF& pos) const;
    QRectF shapeRect() const;
    QPointF clampToImage(const QPointF& p) const;
    QColor  mainColor() const;

    Frame2DGraphicBase* m_g{ nullptr };
    bool   m_edit{ false };
    bool   m_selected{ false };
    qreal  m_scale{ 1.0 };
    QRectF m_imageRect;
    int    m_dragHandle{ -1 };
    bool   m_dragBody{ false };
    QPointF m_lastPos;
};
