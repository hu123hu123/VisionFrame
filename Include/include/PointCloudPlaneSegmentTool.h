#pragma once
#include "PointCloudToolBase.h"

// 平面分割（3D 分类，RANSAC）：提取主平面点云与剩余点云。
// 输入：Input(PointCloud)；输出：Output(平面内点)、Remaining(剩余点)、PointCount(Int)、
//       RemainingCount(Int)、NormalX/Y/Z(Double)、OffsetD(Double)。
class PointCloudPlaneSegmentTool : public PointCloudToolBase
{
public:
    PointCloudPlaneSegmentTool();
    ~PointCloudPlaneSegmentTool() override;

    std::string ToolName() override { return "PointCloudPlaneSegmentTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    double distanceThreshold() const { return m_threshold; } void setDistanceThreshold(double v) { m_threshold = v; }
    int    maxIterations() const { return m_maxIter; }       void setMaxIterations(int v) { m_maxIter = v; }

private:
    double m_threshold{ 0.005 };
    int    m_maxIter{ 1000 };
};
