#pragma once
#include "ToolPanel.h"

namespace Ui {
class EdgeDetectToolWidget;
}

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QSpinBox;
class EdgeDetectTool;

// 边缘检测参数面板：Canny / Sobel / Laplacian。
class EdgeDetectToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit EdgeDetectToolWidget(EdgeDetectTool* tool = nullptr, QWidget* parent = nullptr);
    ~EdgeDetectToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void syncFromTool();
    void applyToTool();
    void updateEnableState();

    Ui::EdgeDetectToolWidget* ui{ nullptr };
    EdgeDetectTool* m_tool{ nullptr };
    bool            m_updating{ false };
};
