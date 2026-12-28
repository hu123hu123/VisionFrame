#pragma once
#include "ToolPanel.h"

class QLabel;
class GraphicPropertyPage;
class EdgeFindTool;

// EdgeFind 工具面板（对齐 VisionPro 编辑控件页签）：
//   设置     —— 边缘极性 / 对比度阈值 / 边缘选择（内嵌图形属性，改完即生效）
//   卡尺设置 —— 卡尺几何与卡尺数量（内嵌图形属性，改完即生效）
//   结果     —— 最近一次执行摘要
//   终端     —— 输入/输出终端
// 图像区始终显示卡尺图形（搜索框/卡齿/边点/拟合结果），可直接拖手柄编辑。
class EdgeFindToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit EdgeFindToolWidget(EdgeFindTool* tool = nullptr, QWidget* parent = nullptr);
    ~EdgeFindToolWidget() override;

protected:
    void refreshResultPage() override;
    void onImageShown() override;

private:
    void bindGraphics();

    EdgeFindTool* m_tool{ nullptr };
    GraphicPropertyPage* m_setPage{ nullptr };
    GraphicPropertyPage* m_caliperPage{ nullptr };
    QLabel*              m_summary{ nullptr };
};
