#pragma once
#include "PointCloudToolBase.h"

// 欧氏聚类分割（3D 分类）：按邻域距离把点云拆成若干簇，输出最大簇与其余点。
// 输入：Input(PointCloud)；输出：Output(最大簇)、Remaining(其余簇)、ClusterCount(Int)、PointCount(Int)。
class PointCloudClusterTool : public PointCloudToolBase
{
public:
    PointCloudClusterTool();
    ~PointCloudClusterTool() override;

    std::string ToolName() override { return "PointCloudClusterTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    double clusterTolerance() const { return m_tolerance; } void setClusterTolerance(double v) { m_tolerance = v; }
    int    minClusterSize() const { return m_minSize; }     void setMinClusterSize(int v) { m_minSize = v; }
    int    maxClusterSize() const { return m_maxSize; }     void setMaxClusterSize(int v) { m_maxSize = v; }

private:
    double m_tolerance{ 0.02 };
    int    m_minSize{ 10 };
    int    m_maxSize{ 500000 };
};
