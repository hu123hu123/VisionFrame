#pragma once
#include "ToolPanel.h"

namespace Ui {
class AffineTransformToolWidget;
}

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class AffineTransformTool;

// 仿射变换参数面板：平移 X/Y、旋转、缩放、插值方式；参数改动即重跑。
class AffineTransformToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit AffineTransformToolWidget(AffineTransformTool* tool = nullptr, QWidget* parent = nullptr);
    ~AffineTransformToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void syncFromTool();
    void applyToTool();

    Ui::AffineTransformToolWidget* ui{ nullptr };
    AffineTransformTool* m_tool{ nullptr };
    bool            m_updating{ false };
};
