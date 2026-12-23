#pragma once
#include "ToolPanel.h"

namespace Ui {
class AngleMeasureToolWidget;
}

class QDoubleSpinBox;
class QLabel;
class AngleMeasureTool;

// 角度测量参数面板：三点坐标（顶点 + 两臂端点），结果显示夹角。
class AngleMeasureToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit AngleMeasureToolWidget(AngleMeasureTool* tool = nullptr, QWidget* parent = nullptr);
    ~AngleMeasureToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void syncFromTool();
    void applyToTool();

    Ui::AngleMeasureToolWidget* ui{ nullptr };
    AngleMeasureTool* m_tool{ nullptr };
    bool              m_updating{ false };
};
