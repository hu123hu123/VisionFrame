#pragma once
#include "PointCloudToolBase.h"

// 平面拟合（3D 分类，最小二乘 PCA）：输出质心、单位法向、平面度（最大偏离）与 RMS。
// 输入：Input(PointCloud)；输出：CenterX/Y/Z、NormalX/Y/Z、Flatness、Rms(Double)、PointCount(Int)。
class PointCloudPlaneFitTool : public PointCloudToolBase
{
public:
    PointCloudPlaneFitTool();
    ~PointCloudPlaneFitTool() override;

    std::string ToolName() override { return "PointCloudPlaneFitTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;
};
