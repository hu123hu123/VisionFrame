#pragma once
#include "ToolPanel.h"

namespace Ui {
class CircleFindToolWidget;
}

class QDoubleSpinBox;
class QLabel;
class QSpinBox;
class CircleFindTool;

// 圆查找参数面板：图像区框 ROI，参数调霍夫圆。
class CircleFindToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit CircleFindToolWidget(CircleFindTool* tool = nullptr, QWidget* parent = nullptr);
    ~CircleFindToolWidget() override;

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

    Ui::CircleFindToolWidget* ui{ nullptr };
    CircleFindTool* m_tool{ nullptr };
    bool            m_updating{ false };
};
