#pragma once
#include "FrameToolBase.h"

#include <opencv2/core.hpp>
#include <vector>

// 边缘查找（对齐 VisionMaster「边缘查找」模块的卡尺投影思想）：
// 在 ROI 内沿指定方向逐行/逐列扫描灰度梯度，取第一个超过阈值的点作为边点，
// 再用这些边点拟合直线。ROI 经 FrameToolBase 的 ROI 契约与面板同步。
// 输出：OutputImage（边点 + 拟合线）、PointCount(Int)、Angle(Double，拟合线角度)。
class EdgeFindTool : public FrameToolBase
{
public:
    enum ScanDirection
    {
        Horizontal = 0, // 逐行从左到右扫（找竖直方向的边）
        Vertical = 1    // 逐列从上到下扫（找水平方向的边）
    };

    enum Polarity
    {
        Any = 0,
        DarkToBright = 1,
        BrightToDark = 2
    };

    EdgeFindTool();
    ~EdgeFindTool() override;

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

    int  scanDirection() const { return m_direction; }
    void setScanDirection(int v) { m_direction = v; }

    int  polarity() const { return m_polarity; }
    void setPolarity(int v) { m_polarity = v; }

    double threshold() const { return m_threshold; }
    void   setThreshold(double v) { m_threshold = v; }

    int  blurSize() const { return m_blurSize; }
    void setBlurSize(int v) { m_blurSize = v; }

    const std::vector<cv::Point2f>& lastEdgePoints() const { return m_edgePoints; }
    double lastAngle() const { return m_angle; }

private:
    int    m_direction{ Horizontal };
    int    m_polarity{ Any };
    double m_threshold{ 20.0 };  // 相邻像素灰度差（0..255）
    int    m_blurSize{ 1 };      // 扫描前平滑核，抑制噪声

    FRect m_roi;                 // 搜索区域；invalid 表示全图
    std::vector<cv::Point2f> m_edgePoints;
    double m_angle{ 0.0 };
};
