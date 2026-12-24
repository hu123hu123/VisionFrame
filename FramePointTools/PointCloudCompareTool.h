#pragma once
#include "PointCloudToolBase.h"

// 点云比对（3D 分类）：实测点云 Test 相对参考点云 Reference 的最近邻偏差；
// 超阈值点标红，合格点标绿，输出着色点云与统计量。
// 输入：Reference、Test(PointCloud)；输出：Output(着色点云)、MaxDeviation、MeanDeviation、
//       NgCount(Int)、Result(Bool，无 NG 点即 true)。
class PointCloudCompareTool : public PointCloudToolBase
{
public:
    PointCloudCompareTool();
    ~PointCloudCompareTool() override;

    std::string ToolName() override { return "PointCloudCompareTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    double threshold() const { return m_threshold; } void setThreshold(double v) { m_threshold = v; }

private:
    double m_threshold{ 0.005 }; // 偏差阈值（m）
};
