#pragma once
#include "ToolPanel.h"

namespace Ui {
class ImageArithmeticToolWidget;
}

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class ImageArithmeticTool;

// 图像运算参数面板：两图运算或与常数运算。
class ImageArithmeticToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit ImageArithmeticToolWidget(ImageArithmeticTool* tool = nullptr, QWidget* parent = nullptr);
    ~ImageArithmeticToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void syncFromTool();
    void applyToTool();

    Ui::ImageArithmeticToolWidget* ui{ nullptr };
    ImageArithmeticTool* m_tool{ nullptr };
    bool            m_updating{ false };
};
