#pragma once
#include "PointCloudToolBase.h"

// 直通滤波（3D 分类）：按 X / Y / Z 单轴区间保留或剔除点。
// 输入：Input(PointCloud)；输出：Output(PointCloud)、PointCount(Int)、RemovedCount(Int)。
class PointCloudPassThroughTool : public PointCloudToolBase
{
public:
    PointCloudPassThroughTool();
    ~PointCloudPassThroughTool() override;

    std::string ToolName() override { return "PointCloudPassThroughTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    int    axis() const { return m_axis; }          void setAxis(int v) { m_axis = v; }   // 0=X 1=Y 2=Z
    double minValue() const { return m_min; }       void setMinValue(double v) { m_min = v; }
    double maxValue() const { return m_max; }       void setMaxValue(double v) { m_max = v; }
    bool   negative() const { return m_negative; }  void setNegative(bool v) { m_negative = v; }

private:
    int    m_axis{ 2 };     // 默认按 Z（高度）过滤
    double m_min{ -1.0 };
    double m_max{ 1.0 };
    bool   m_negative{ false }; // true = 保留区间外的点（剔除区间内）
};
