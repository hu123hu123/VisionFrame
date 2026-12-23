#pragma once
#include "ToolPanel.h"

namespace Ui {
class HistogramToolWidget;
}

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QSpinBox;
class HistogramTool;

// 直方图均衡参数面板：全局均衡 / CLAHE。
class HistogramToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit HistogramToolWidget(HistogramTool* tool = nullptr, QWidget* parent = nullptr);
    ~HistogramToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void syncFromTool();
    void applyToTool();
    void updateEnableState();

    Ui::HistogramToolWidget* ui{ nullptr };
    HistogramTool*  m_tool{ nullptr };
    bool            m_updating{ false };
};
