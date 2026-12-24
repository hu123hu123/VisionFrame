#pragma once
#include "PointCloudToolBase.h"

// 高度计算（3D 分类）：按基准面算点云高度。基准面优先用 Reference 输入（RANSAC 拟合），
// 未连接时对 Input 自身拟合主平面；输出高度统计与按高度着色的点云。
// 输入：Input(PointCloud)、Reference(PointCloud, 可选)；输出：Output(着色点云)、
//       MaxHeight/MinHeight/MeanHeight/Range(Double)、PointCount(Int)。
class PointCloudHeightTool : public PointCloudToolBase
{
public:
    PointCloudHeightTool();
    ~PointCloudHeightTool() override;

    std::string ToolName() override { return "PointCloudHeightTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    double distanceThreshold() const { return m_threshold; } void setDistanceThreshold(double v) { m_threshold = v; }

private:
    double m_threshold{ 0.005 }; // 基准面 RANSAC 内点距离阈值（m）
};
