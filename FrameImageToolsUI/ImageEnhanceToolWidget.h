#pragma once
#include "ToolPanel.h"

namespace Ui {
class ImageEnhanceToolWidget;
}

class QDoubleSpinBox;
class QLabel;
class ImageEnhanceTool;

// 图像增强参数面板：亮度 / 对比度 / Gamma。
class ImageEnhanceToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit ImageEnhanceToolWidget(ImageEnhanceTool* tool = nullptr, QWidget* parent = nullptr);
    ~ImageEnhanceToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void syncFromTool();
    void applyToTool();

    Ui::ImageEnhanceToolWidget* ui{ nullptr };
    ImageEnhanceTool* m_tool{ nullptr };
    bool              m_updating{ false };
};
