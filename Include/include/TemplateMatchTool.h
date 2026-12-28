#pragma once
#include "FrameToolBase.h"
#include "ShapeMatcher.h"
#include "Frame2DGraphic.h"

#include <memory>
#include <opencv2/core.hpp>

// 模板匹配工具（形状匹配 / shape-based matching）。
// 只比梯度方向而非灰度相关性，因此对光照、对比度、部分遮挡不敏感，并支持旋转与缩放。
//
// 终端：InputImage -> OutputImage（标注结果）、Score（0..1，越高越好）、X/Y（模板左上角）、
//       Found（是否命中）、Angle（命中角度，度）、Scale（命中尺度）、Count（命中个数）。
// 参数：模板图（ROI 裁剪）+ 训练参数（特征点数、梯度阈值、角度/尺度范围）+ 匹配阈值。
// 模板特征不落盘：加载工程后首次执行时按「模板图 + 训练参数」重建，之后复用缓存。
class TemplateMatchTool : public FrameToolBase
{
public:
    TemplateMatchTool();
    ~TemplateMatchTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    // ---- 参数访问器：必须内联，界面程序集只依赖本头、不链接工具程序集 ----

    bool hasTemplate() const { return !m_template.empty(); }
    const cv::Mat& templateImage() const { return m_template; }
    void setTemplate(const cv::Mat& t)
    {
        m_template = t.empty() ? cv::Mat() : t.clone();
        m_trained = false;
    }

    double threshold() const { return m_threshold; } // 0..1，与界面显示一致
    void   setThreshold(double v) { m_threshold = v; }

    int  maxMatches() const { return m_maxMatches; }
    void setMaxMatches(int v) { m_maxMatches = v < 1 ? 1 : v; }

    const vfsm::TrainParams& trainParams() const { return m_train; }
    void setTrainParams(const vfsm::TrainParams& p)
    {
        m_train = p;
        m_trained = false;
    }

    // 诊断信息（最近一次执行的命中情况），供界面显示
    int  lastMatchCount() const { return m_lastCount; }
    const std::vector<vfsm::Detection>& lastDetections() const { return m_lastDetections; }

    // 图形契约：唯一可编辑图形 = 训练区域（旋转矩形；图像区始终显示，可直接拖手柄/改属性）
    int get2DGraphicCount() const override { return 1; }
    Frame2DGraphicBase* get2DGraphicBase(int index) const override;
    void set2DGraphicBase(int index, Frame2DGraphicBase* g) override;

private:
    void ensureTrained();

    cv::Mat           m_template;
    vfsm::TrainParams m_train;
    double            m_threshold{ 0.8 };
    int               m_maxMatches{ 5 };
    int               m_lastCount{ 0 };
    std::vector<vfsm::Detection> m_lastDetections;
    std::unique_ptr<Frame2DGraphicBase> m_region; // 训练区域（旋转矩形）

    vfsm::ShapeMatcher m_matcher;
    bool               m_trained{ false };
};
