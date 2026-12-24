#pragma once
#include "PointCloudToolBase.h"

// 点云保存（3D 分类）：把输入点云写到 .pcd / .ply / .xyz / .txt。
// 输入：Input(PointCloud)；输出：Success(Bool)、PointCount(Int)。
class PointCloudSaveTool : public PointCloudToolBase
{
public:
    PointCloudSaveTool();
    ~PointCloudSaveTool() override;

    std::string ToolName() override { return "PointCloudSaveTool"; }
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
