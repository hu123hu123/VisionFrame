#pragma once
#include "FrameToolBase.h"

#include <opencv2/core.hpp>
#include <vector>

// 圆查找（对齐 VisionMaster「圆查找」模块）：ROI 内灰度 + 霍夫圆检测，取半径最大的圆。
// 输出：OutputImage、CircleCount(Int)、Radius(Double)、CenterX/CenterY(Double)。
class CircleFindTool : public FrameToolBase
{
public:
    CircleFindTool();
    ~CircleFindTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    bool getRoiRect(FRect* out) const override;
    void setRoiRect(const FRect& r) override;

    double dp() const { return m_dp; }
    void   setDp(double v) { m_dp = v; }
    double minDist() const { return m_minDist; }
    void   setMinDist(double v) { m_minDist = v; }
    double param1() const { return m_param1; }
    void   setParam1(double v) { m_param1 = v; }
    double param2() const { return m_param2; }
    void   setParam2(double v) { m_param2 = v; }
    int    minRadius() const { return m_minRadius; }
    void   setMinRadius(int v) { m_minRadius = v; }
    int    maxRadius() const { return m_maxRadius; }
    void   setMaxRadius(int v) { m_maxRadius = v; }
    int    maxCircles() const { return m_maxCircles; }
    void   setMaxCircles(int v) { m_maxCircles = v; }

    int    lastCount() const { return static_cast<int>(m_circles.size()); }
    double lastRadius() const { return m_radius; }

private:
    double m_dp{ 1.2 };
    double m_minDist{ 30.0 };
    double m_param1{ 120.0 };
    double m_param2{ 40.0 };
    int    m_minRadius{ 5 };
    int    m_maxRadius{ 0 }; // 0 表示按图像尺寸自动放开
    int    m_maxCircles{ 20 };

    FRect m_roi;
    std::vector<cv::Vec3f> m_circles;
    double m_radius{ 0.0 };
};
