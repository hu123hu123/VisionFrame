#pragma once
#include "ToolPanel.h"

namespace Ui {
class EdgeFindToolWidget;
}

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QSpinBox;
class EdgeFindTool;

// 边缘查找参数面板：在图像区框选搜索区域，沿指定方向找边点并拟合直线。
class EdgeFindToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit EdgeFindToolWidget(EdgeFindTool* tool = nullptr, QWidget* parent = nullptr);
    ~EdgeFindToolWidget() override;

protected:
    void refreshResultPage() override;
    void onImageShown() override;
    void beforeRun() override;

private:
    void syncFromTool();
    void applyToTool();
    void applyRoiToTool(const QRectF& r);
    void showRoi();
    // ROI 为空时给一个居中的默认区域：边缘查找必须有搜索范围，全图扫没有意义
    void ensureRoi();

    Ui::EdgeFindToolWidget* ui{ nullptr };
    EdgeFindTool*   m_tool{ nullptr };
    bool            m_updating{ false };
};
