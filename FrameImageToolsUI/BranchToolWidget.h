#pragma once
#include "ToolPanel.h"

namespace Ui {
class BranchToolWidget;
}

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class BranchTool;

// 条件分支参数面板：按判定结果从两路图像里选一路往下传。
class BranchToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit BranchToolWidget(BranchTool* tool = nullptr, QWidget* parent = nullptr);
    ~BranchToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void syncFromTool();
    void applyToTool();

    Ui::BranchToolWidget* ui{ nullptr };
    BranchTool*     m_tool{ nullptr };
    bool            m_updating{ false };
};
