#pragma once
#include "ToolPanel.h"

namespace Ui {
class FormatToolWidget;
}

class QLabel;
class QLineEdit;
class QSpinBox;
class FormatTool;

// 格式化参数面板：把三个数值按模板拼成字符串。
class FormatToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit FormatToolWidget(FormatTool* tool = nullptr, QWidget* parent = nullptr);
    ~FormatToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void applyToTool();

    Ui::FormatToolWidget* ui{ nullptr };
    FormatTool* m_tool{ nullptr };
    bool        m_updating{ false };
};
