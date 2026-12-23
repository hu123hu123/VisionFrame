#pragma once
#include "ToolPanel.h"

namespace Ui {
class ImageShotToolWidget;
}

class QLabel;
class ImageShotTool;

// 图像裁剪参数面板：在图像区直接拖拽 ROI（VisionMaster 里也是模块内框选），
// 执行后输出 ROI 内的子图。ROI 与工具双向同步，随工程保存。
class ImageShotToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit ImageShotToolWidget(ImageShotTool* tool = nullptr, QWidget* parent = nullptr);
    ~ImageShotToolWidget() override;

protected:
    void refreshResultPage() override;
    bool preferInputImage() const override { return true; } // 看原图上的 ROI，而不是裁出来的小图
    void onImageShown() override;
    void beforeRun() override;

private:
    void applyRoiToTool(const QRectF& r);
    void ensureRoi(); // 没有 ROI 时给居中的默认裁剪框

    Ui::ImageShotToolWidget* ui{ nullptr };
    ImageShotTool* m_tool{ nullptr };
    bool           m_updating{ false }; // 防止 setRoi 触发 roiChanged 造成递归
};
