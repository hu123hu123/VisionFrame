#pragma once
#include "FrameToolBase.h"

#include <opencv2/core.hpp>
#include <vector>

// 特征匹配（对齐 VisionMaster「特征匹配」模块）：ORB 特征 + FLANN/BF 匹配 + 单应矩阵。
// 与模板匹配的区别：模板匹配靠形状、模板固定；特征匹配靠局部纹理，适合有透视/大角度变化的场景。
// 输出：OutputImage（透视框）、Score(0..1 内点占比)、MatchCount(内点数)、
//       CenterX/CenterY(Double)、Angle(Double)。
class FeatureMatchTool : public FrameToolBase
{
public:
    FeatureMatchTool();
    ~FeatureMatchTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    bool hasTemplate() const { return !m_template.empty(); }
    const cv::Mat& templateImage() const { return m_template; }
    void setTemplate(const cv::Mat& t)
    {
        m_template = t.empty() ? cv::Mat() : t.clone();
        m_templateKp.clear();
        m_templateDesc = cv::Mat();
    }

    int    numFeatures() const { return m_numFeatures; }
    void   setNumFeatures(int v) { m_numFeatures = v; }
    double ratio() const { return m_ratio; }
    void   setRatio(double v) { m_ratio = v; }
    int    minInliers() const { return m_minInliers; }
    void   setMinInliers(int v) { m_minInliers = v; }

    int templateKeypointCount() const { return static_cast<int>(m_templateKp.size()); }
    int lastMatchCount() const { return m_lastCount; }
    double lastScore() const { return m_lastScore; }

private:
    void ensureTemplateFeatures();

    cv::Mat m_template;
    std::vector<cv::KeyPoint> m_templateKp;
    cv::Mat m_templateDesc;

    int    m_numFeatures{ 500 };
    double m_ratio{ 0.75 };
    int    m_minInliers{ 8 };

    int    m_lastCount{ 0 };
    double m_lastScore{ 0.0 };
};
