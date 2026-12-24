#pragma once
#include "PointCloudToolBase.h"

// 截面提取（3D 分类）：取垂直于某一轴的薄片内点云（截面轮廓），并给出截面宽高。
// 输入：Input(PointCloud)；输出：Output(截面点云)、PointCount(Int)、Width/Height(Double)。
class PointCloudSectionTool : public PointCloudToolBase
{
public:
    PointCloudSectionTool();
    ~PointCloudSectionTool() override;

    std::string ToolName() override { return "PointCloudSectionTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    int    axis() const { return m_axis; }           void setAxis(int v) { m_axis = v; } // 0=X 1=Y 2=Z
    double position() const { return m_pos; }        void setPosition(double v) { m_pos = v; }
    double thickness() const { return m_thick; }     void setThickness(double v) { m_thick = v; }

private:
    int    m_axis{ 0 };     // 默认垂直于 X 轴（YZ 截面）
    double m_pos{ 0.0 };
    double m_thick{ 0.005 };
};
