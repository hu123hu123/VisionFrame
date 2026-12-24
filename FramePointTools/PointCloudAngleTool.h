#pragma once
#include "PointCloudToolBase.h"

// 平面角度量测（3D 分类）：分别对 InputA、InputB 做最小二乘平面拟合，输出两平面夹角
// （法向锐角，0~90°）、两质心距离，以及平行/垂直判定（1° 容差）。
// 输入：InputA、InputB(PointCloud)；输出：AngleDeg、CentroidDistance(Double)、
//       Parallel(Bool)、Perpendicular(Bool)。
class PointCloudAngleTool : public PointCloudToolBase
{
public:
    PointCloudAngleTool();
    ~PointCloudAngleTool() override;

    std::string ToolName() override { return "PointCloudAngleTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;
};
