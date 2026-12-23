#pragma once
#include "ToolPanel.h"

namespace Ui {
class ImageSourceToolWidget;
}

class QLabel;
class QLineEdit;
class ImageSourceTool;

// 图像源参数面板：选图 -> 执行 -> 直接看到图像（VisionMaster「图像源」模块版式）。
class ImageSourceToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit ImageSourceToolWidget(ImageSourceTool* tool = nullptr, QWidget* parent = nullptr);
    ~ImageSourceToolWidget() override;

protected:
    void refreshResultPage() override;
    bool autoRunOnAttach() const override { return true; } // 打开就显示图，避免空面板

private:
    void browse();
    void applyToTool();

    Ui::ImageSourceToolWidget* ui{ nullptr };
    ImageSourceTool* m_tool{ nullptr };
};
