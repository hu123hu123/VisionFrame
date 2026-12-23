#pragma once
#include "ToolPanel.h"

namespace Ui {
class ConditionToolWidget;
}

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class ConditionTool;

// 条件检测参数面板：阈值比较 -> OK/NG。图像区直接显示判定结果。
class ConditionToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit ConditionToolWidget(ConditionTool* tool = nullptr, QWidget* parent = nullptr);
    ~ConditionToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void syncFromTool();
    void applyToTool();
    void updateEnableState();

    Ui::ConditionToolWidget* ui{ nullptr };
    ConditionTool*  m_tool{ nullptr };
    bool            m_updating{ false };
};
