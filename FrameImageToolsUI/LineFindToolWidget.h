#pragma once
#include "ToolPanel.h"

namespace Ui {
class LineFindToolWidget;
}

class QDoubleSpinBox;
class QLabel;
class QSpinBox;
class LineFindTool;

// 直线查找参数面板：图像区框 ROI，参数调 Canny/霍夫。
class LineFindToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit LineFindToolWidget(LineFindTool* tool = nullptr, QWidget* parent = nullptr);
    ~LineFindToolWidget() override;

protected:
    void refreshResultPage() override;
    void onImageShown() override;
    void beforeRun() override;

private:
    void syncFromTool();
    void applyToTool();
    void applyRoiToTool(const QRectF& r);
    void showRoi();
    void ensureRoi();

    Ui::LineFindToolWidget* ui{ nullptr };
    LineFindTool*   m_tool{ nullptr };
    bool            m_updating{ false };
};
