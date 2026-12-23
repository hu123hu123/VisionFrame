#pragma once
#include "ToolPanel.h"

namespace Ui {
class ScriptToolWidget;
}

class QLineEdit;
class QSpinBox;
class QLabel;
class QPlainTextEdit;
class ScriptTool;

// C# 脚本工具面板：选脚本文件、配输入/输出终端名、超时，并预览脚本内容。
class ScriptToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit ScriptToolWidget(ScriptTool* tool = nullptr, QWidget* parent = nullptr);
    ~ScriptToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void syncFromTool();
    void applyToTool();
    void reloadScriptPreview();

    Ui::ScriptToolWidget* ui{ nullptr };
    ScriptTool*     m_tool{ nullptr };
    bool            m_updating{ false };
};
