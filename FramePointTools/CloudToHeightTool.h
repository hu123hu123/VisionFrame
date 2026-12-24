#pragma once
#include "PointCloudToolBase.h"

// 点云转高度图（3D 分类）：把点云按 XY 俯视栅格化成高度图（CV_32F，单位米）与伪彩图，
// 供 2D 图像工具/图像显示复用。每格取该格内最高点，空格高度为 0。
// 输入：Input(PointCloud)；输出：HeightImage(Image)、ColorImage(Image)、
//       GridWidth(Int)、GridHeight(Int)、MinZ(Double)、MaxZ(Double)。
class CloudToHeightTool : public PointCloudToolBase
{
public:
    CloudToHeightTool();
    ~CloudToHeightTool() override;

    std::string ToolName() override { return "CloudToHeightTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    double resolution() const { return m_resolution; } void setResolution(double v) { m_resolution = v; }
    double minZ() const { return m_minZ; }             void setMinZ(double v) { m_minZ = v; } // 0 = 自动
    double maxZ() const { return m_maxZ; }             void setMaxZ(double v) { m_maxZ = v; } // 0 = 自动

private:
    double m_resolution{ 0.002 }; // 栅格分辨率（米/像素）
    double m_minZ{ 0.0 };         // 伪彩下限（米，0 / 不大于上限 = 自动取数据范围）
    double m_maxZ{ 0.0 };         // 伪彩上限
};
