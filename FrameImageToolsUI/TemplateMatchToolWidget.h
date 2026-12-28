#pragma once
#include "ToolPanel.h"

namespace Ui {
class TemplateMatchToolWidget;
}
#include "ShapeMatcher.h" // vfsm::TrainParams / Detection（界面与工具共用）

#include <memory>
#include <vector>

class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QTableWidget;
class GraphicPropertyPage;
class TemplateMatchTool;

// 模板匹配参数面板（VisionMaster「模板匹配」模块版式）：
//   参数页：训练图 + 训练参数 + 训练（特征点直接画在图像区）
//   结果页：相似度阈值 / 最多匹配数 / 匹配结果表
//   图像区：训练时显示训练图与 ROI；点「执行」后用上游实时图显示匹配结果
class TemplateMatchToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit TemplateMatchToolWidget(TemplateMatchTool* tool = nullptr, QWidget* parent = nullptr);
    ~TemplateMatchToolWidget() override;

protected:
    void drawOverlay(cv::Mat& canvas) override;
    void refreshResultPage() override;
    void beforeRun() override;
    void onImageShown() override;

private:
    void browseTrainImage();
    void loadTrainImage(const QString& path);
    void trainTemplate();
    void syncFromTool();
    void applyTrainParams();
    void applyMatchParams();
    void showTrainPreview();
    vfsm::TrainParams trainParams() const;
    void invalidateMatcher();

    Ui::TemplateMatchToolWidget* ui{ nullptr };
    TemplateMatchTool* m_tool{ nullptr };
    GraphicPropertyPage* m_regionPage{ nullptr };



    cv::Mat      m_trainImage;    // 训练原图
    cv::Mat      m_template;      // ROI 裁剪出的模板
    cv::Rect     m_templateRoi;   // 模板在训练图中的位置
    cv::Mat      m_trainPreview;  // 叠加特征点后的训练图

    std::unique_ptr<vfsm::ShapeMatcher> m_matcher;
    std::vector<vfsm::Detection>        m_dets;

    bool m_inTrainMode{ false }; // 图像区当前显示训练图
    bool m_updating{ false };
};
