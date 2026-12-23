#pragma once
#include "ToolPanel.h"

namespace Ui {
class MirrorToolWidget;
}

class QComboBox;
class QLabel;
class MirrorTool;

// 镜像翻转参数面板：水平 / 垂直 / 双向。
class MirrorToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit MirrorToolWidget(MirrorTool* tool = nullptr, QWidget* parent = nullptr);
    ~MirrorToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void applyToTool();

    Ui::MirrorToolWidget* ui{ nullptr };
    MirrorTool* m_tool{ nullptr };
};
