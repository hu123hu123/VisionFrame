#pragma once
#include "ToolPanel.h"

namespace Ui {
class ColorConvertToolWidget;
}

class QComboBox;
class QLabel;
class ColorConvertTool;

// 色彩转换参数面板：目标色彩空间 + 可选单通道提取。
class ColorConvertToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit ColorConvertToolWidget(ColorConvertTool* tool = nullptr, QWidget* parent = nullptr);
    ~ColorConvertToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void syncFromTool();
    void applyToTool();
    void updateChannelItems();

    Ui::ColorConvertToolWidget* ui{ nullptr };
    ColorConvertTool* m_tool{ nullptr };
    bool              m_updating{ false };
};
