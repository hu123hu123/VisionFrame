#pragma once
#include "ToolPanel.h"

namespace Ui {
class ResizeToolWidget;
}

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QSpinBox;
class ResizeTool;

// 图像缩放参数面板：按比例或按目标尺寸。
class ResizeToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit ResizeToolWidget(ResizeTool* tool = nullptr, QWidget* parent = nullptr);
    ~ResizeToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void syncFromTool();
    void applyToTool();
    void updateEnableState();

    Ui::ResizeToolWidget* ui{ nullptr };
    ResizeTool*     m_tool{ nullptr };
    bool            m_updating{ false };
};
