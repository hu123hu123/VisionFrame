#pragma once

#include "RoiImageViewWidget.h"
#include "Frame2DGraphic.h"

#include <vector>

class Frame2DGraphicItem;

// 图形编辑视图：在可缩放图像视图上叠加 2D 图形（可编辑图形 + 只读结果图形）。
// 行为与 RoiImageViewWidget 兼容（旧 ROI 编辑模式仍可用，默认关闭）；
// 图形拖动 / 手柄调整直接写回 Frame2DGraphicBase，结束后发 graphicEdited。
class FRAMEIMAGEVIEW_API ShapeViewWidget : public RoiImageViewWidget
{
    Q_OBJECT
public:
    explicit ShapeViewWidget(QWidget* parent = nullptr);
    ~ShapeViewWidget() override;

    // editable 由工具持有（非拥有，视图只读写其几何）；results 只读叠加
    void setGraphics(const std::vector<Frame2DGraphicBase*>& editable,
                     const std::vector<Frame2DGraphicBase*>& results);
    void clearGraphics();
    void refreshGraphics();                 // 数据变了，重绘并更新手柄缩放

    void setGraphicEditEnabled(bool on);
    bool graphicEditEnabled() const { return m_graphicEdit; }

    int  selectedIndex() const;             // 可编辑图形下标，-1 无
    void select(int index);
    Frame2DGraphicBase* selectedGraphic() const;

    // 新建：设置后在图像空白处按该类型新建（空串=禁止新建）
    void setCreateType(const std::string& typeName);
    std::string createType() const { return m_createType; }
    // 新建方式（选择模式）：0=从原点拖拽 1=从中心拖拽 2=依次点 3 个点（3 点法，支持旋转）
    void setCreateMode(int mode);
    int createMode() const { return m_createMode; }

signals:
    void graphicSelected(int index);
    void graphicEdited(int index);          // 拖动结束/过程中几何变化（index 为可编辑图形下标）
    void graphicCreated(Frame2DGraphicBase* g); // 调用方接管所有权并加入工具

protected:
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void drawForeground(QPainter* p, const QRectF& rect) override;

private:
    Frame2DGraphicItem* addItem(Frame2DGraphicBase* g, bool editable);
    int indexOfEditable(Frame2DGraphicBase* g) const;
    void updateItemScales();
    void clearCreateDrag();
    Frame2DGraphicBase* makeGraphicFromDrag(const std::string& typeName, const QPointF& a, const QPointF& b);
    // 3 点法：p0=原点，p1 定长边方向/长度，p2 定宽度
    Frame2DGraphicBase* makeGraphicFrom3Points(const std::string& typeName, const QPointF& p0,
                                               const QPointF& p1, const QPointF& p2);
    QPointF clampToImage(const QPointF& p) const;

    std::vector<Frame2DGraphicBase*> m_editable;
    std::vector<Frame2DGraphicBase*> m_results;
    std::vector<Frame2DGraphicItem*> m_items;
    int  m_selected{ -1 };
    bool m_graphicEdit{ true };
    std::string m_createType;
    bool m_creating{ false };
    int  m_createMode{ 0 };
    QPointF m_createStart;
    QRectF m_createPreview;
    std::vector<QPointF> m_createPts; // 3 点法已点击的点（图像坐标）
    bool m_centerMode{ false };       // 本次拖拽新建是否从中心开始
};
