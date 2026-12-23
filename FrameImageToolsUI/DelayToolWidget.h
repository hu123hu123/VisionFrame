#pragma once
#include "ToolPanel.h"

namespace Ui {
class DelayToolWidget;
}

class QLabel;
class QSpinBox;
class DelayTool;

// 延时参数面板：阻塞指定毫秒，图像透传。
class DelayToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit DelayToolWidget(DelayTool* tool = nullptr, QWidget* parent = nullptr);
    ~DelayToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void applyToTool();

    Ui::DelayToolWidget* ui{ nullptr };
    DelayTool* m_tool{ nullptr };
};
