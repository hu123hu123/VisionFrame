#pragma once
#include "ToolPanel.h"

namespace Ui {
class PixelStatToolWidget;
}

class QLabel;
class PixelStatTool;

// 像素统计参数面板：框 ROI，结果页显示均值/标准差/最值。
class PixelStatToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit PixelStatToolWidget(PixelStatTool* tool = nullptr, QWidget* parent = nullptr);
    ~PixelStatToolWidget() override;

protected:
    void refreshResultPage() override;
    void onImageShown() override;
    void beforeRun() override;

private:
    void applyRoiToTool(const QRectF& r);
    void showRoi();
    void ensureRoi();

    Ui::PixelStatToolWidget* ui{ nullptr };
    PixelStatTool* m_tool{ nullptr };
    bool           m_updating{ false };
};
