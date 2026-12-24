#pragma once
#include "PointCloudToolBase.h"

// 点云合并（3D 分类）：把 A、B 两片点云直接拼成一片（不做配准/去重，配准拼接属后续批次）。
// 输入：InputA、InputB(PointCloud)；输出：Output(PointCloud)、PointCount(Int)。
class PointCloudMergeTool : public PointCloudToolBase
{
public:
    PointCloudMergeTool();
    ~PointCloudMergeTool() override;

    std::string ToolName() override { return "PointCloudMergeTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;
};
