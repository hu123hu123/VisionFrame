#pragma once
#include "PointCloudToolBase.h"

// 点云距离量测（3D 分类）：InputA 各点到 InputB 的最近距离统计（最小/平均/最大）。
// 输入：InputA、InputB(PointCloud)；输出：MinDistance、MeanDistance、MaxDistance(Double)、
//       PointCount(Int，InputA 点数)。
class PointCloudDistanceTool : public PointCloudToolBase
{
public:
    PointCloudDistanceTool();
    ~PointCloudDistanceTool() override;

    std::string ToolName() override { return "PointCloudDistanceTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;
};
