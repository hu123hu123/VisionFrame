#pragma once
#include "ToolPanel.h"

namespace Ui {
class ImageGrayscaleToolWidget;
}

class QLabel;
class ImageGrayscaleTool;

// 灰度化参数面板：无参数，只有执行与结果信息（VisionMaster 里「灰度化」同样无参数页）。
class ImageGrayscaleToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit ImageGrayscaleToolWidget(ImageGrayscaleTool* tool = nullptr, QWidget* parent = nullptr);
    ~ImageGrayscaleToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    Ui::ImageGrayscaleToolWidget* ui{ nullptr };
};
