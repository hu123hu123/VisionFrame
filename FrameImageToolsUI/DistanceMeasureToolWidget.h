#pragma once
#include "ToolPanel.h"

namespace Ui {
class DistanceMeasureToolWidget;
}

class QDoubleSpinBox;
class QLabel;
class DistanceMeasureTool;

// 距离测量参数面板：两个测点的坐标（也可由上游终端驱动），结果显示距离与角度。
class DistanceMeasureToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit DistanceMeasureToolWidget(DistanceMeasureTool* tool = nullptr, QWidget* parent = nullptr);
    ~DistanceMeasureToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void syncFromTool();
    void applyToTool();

    Ui::DistanceMeasureToolWidget* ui{ nullptr };
    DistanceMeasureTool* m_tool{ nullptr };
    bool            m_updating{ false };
};
