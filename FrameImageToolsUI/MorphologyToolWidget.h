#pragma once
#include "ToolPanel.h"

namespace Ui {
class MorphologyToolWidget;
}

class QComboBox;
class QLabel;
class QSpinBox;
class MorphologyTool;

// 形态学参数面板：操作类型 / 核形状 / 核大小 / 迭代次数。
class MorphologyToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit MorphologyToolWidget(MorphologyTool* tool = nullptr, QWidget* parent = nullptr);
    ~MorphologyToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void syncFromTool();
    void applyToTool();

    Ui::MorphologyToolWidget* ui{ nullptr };
    MorphologyTool* m_tool{ nullptr };
    bool            m_updating{ false };
};
