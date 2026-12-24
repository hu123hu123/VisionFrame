#pragma once
#include "PointCloudToolBase.h"

// 直线拟合（3D 分类，PCA）：输出质心、单位方向（主轴）与点到直线 RMS 距离。
// 输入：Input(PointCloud)；输出：CentroidX/Y/Z、DirX/Y/Z、Rms(Double)、PointCount(Int)。
class PointCloudLineFitTool : public PointCloudToolBase
{
public:
    PointCloudLineFitTool();
    ~PointCloudLineFitTool() override;

    std::string ToolName() override { return "PointCloudLineFitTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;
};
