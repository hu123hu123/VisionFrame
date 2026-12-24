#pragma once
#include "PointCloudToolBase.h"

// 体积计算（3D 分类）：按基准面栅格积分，累加基准面以上点云相对基准面的体积。
// 基准面优先用 Reference 输入（RANSAC 拟合），未连接时对 Input 自身拟合主平面。
// 输入：Input(PointCloud)、Reference(PointCloud, 可选)；输出：Volume(m³)、BaseArea(m²)、
//       MaxHeight(Double)、PointCount(Int)。
class PointCloudVolumeTool : public PointCloudToolBase
{
public:
    PointCloudVolumeTool();
    ~PointCloudVolumeTool() override;

    std::string ToolName() override { return "PointCloudVolumeTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    double gridResolution() const { return m_resolution; }     void setGridResolution(double v) { m_resolution = v; }
    double distanceThreshold() const { return m_threshold; }   void setDistanceThreshold(double v) { m_threshold = v; }

private:
    double m_resolution{ 0.002 }; // 栅格边长（m）
    double m_threshold{ 0.005 };  // 基准面 RANSAC 阈值（m）
};
