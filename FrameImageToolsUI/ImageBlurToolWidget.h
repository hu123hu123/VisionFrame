#pragma once
#include "ToolPanel.h"

namespace Ui {
class ImageBlurToolWidget;
}

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QSpinBox;
class ImageBlurTool;

// 图像滤波参数面板（VisionMaster「图像滤波」模块版式）：
// 滤波类型 / 核大小 / Sigma / 双边直径，参数改动即按上游实时图重跑。
class ImageBlurToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit ImageBlurToolWidget(ImageBlurTool* tool = nullptr, QWidget* parent = nullptr);
    ~ImageBlurToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void syncFromTool();
    void applyToTool();
    void updateEnableState();

    Ui::ImageBlurToolWidget* ui{ nullptr };
    ImageBlurTool*  m_tool{ nullptr };
    bool            m_updating{ false };
};
