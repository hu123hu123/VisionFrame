#pragma once
#include "PointCloudToolBase.h"

// 体素降采样（3D 分类）：按给定体素边长取质心，统一降点密度。
// 输入：Input(PointCloud)；输出：Output(PointCloud)、PointCount(Int)、InputCount(Int)。
class PointCloudVoxelTool : public PointCloudToolBase
{
public:
    PointCloudVoxelTool();
    ~PointCloudVoxelTool() override;

    std::string ToolName() override { return "PointCloudVoxelTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    double leafSize() const { return m_leafSize; }
    void   setLeafSize(double v) { m_leafSize = v; }

private:
    double m_leafSize{ 0.01 }; // 体素边长（米）
};
