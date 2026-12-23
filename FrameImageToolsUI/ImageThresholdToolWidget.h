#pragma once
#include "ToolPanel.h"

namespace Ui {
class ImageThresholdToolWidget;
}

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QSpinBox;
class ImageThresholdTool;

// 二值化参数面板：阈值方式 / 阈值 / 最大值 / 反向 / 自适应块大小与常数。
class ImageThresholdToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit ImageThresholdToolWidget(ImageThresholdTool* tool = nullptr, QWidget* parent = nullptr);
    ~ImageThresholdToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void syncFromTool();
    void applyToTool();
    void updateEnableState();

    Ui::ImageThresholdToolWidget* ui{ nullptr };
    ImageThresholdTool* m_tool{ nullptr };
    bool            m_updating{ false };
};
