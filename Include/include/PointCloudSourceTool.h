#pragma once
#include "PointCloudToolBase.h"

// 点云读取（3D 分类）：从 .pcd / .ply / .xyz / .txt 读入点云。
// 输出：Output(PointCloud)、PointCount(Int)。
class PointCloudSourceTool : public PointCloudToolBase
{
public:
    PointCloudSourceTool();
    ~PointCloudSourceTool() override;

    std::string ToolName() override { return "PointCloudSourceTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    const std::string& path() const { return m_path; }
    void setPath(const std::string& v) { m_path = v; }

private:
    std::string m_path;
};
