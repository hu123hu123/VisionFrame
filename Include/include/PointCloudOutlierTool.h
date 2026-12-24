#pragma once
#include "PointCloudToolBase.h"

// 离群点去除（3D 分类）：统计滤波（按邻域平均距离）或半径滤波（邻域点数不足则剔除）。
// 输入：Input(PointCloud)；输出：Output(PointCloud)、PointCount(Int)、RemovedCount(Int)。
class PointCloudOutlierTool : public PointCloudToolBase
{
public:
    enum Mode
    {
        Statistical = 0,
        Radius = 1
    };

    PointCloudOutlierTool();
    ~PointCloudOutlierTool() override;

    std::string ToolName() override { return "PointCloudOutlierTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    int    mode() const { return m_mode; }              void setMode(int v) { m_mode = v; }
    int    meanK() const { return m_meanK; }            void setMeanK(int v) { m_meanK = v; }
    double stddev() const { return m_stddev; }          void setStddev(double v) { m_stddev = v; }
    double radius() const { return m_radius; }          void setRadius(double v) { m_radius = v; }
    int    minNeighbors() const { return m_minNeighbors; } void setMinNeighbors(int v) { m_minNeighbors = v; }

private:
    int    m_mode{ Statistical };
    int    m_meanK{ 20 };          // 统计滤波：邻域点数
    double m_stddev{ 1.0 };        // 统计滤波：标准差倍数阈值
    double m_radius{ 0.02 };       // 半径滤波：搜索半径（米）
    int    m_minNeighbors{ 5 };    // 半径滤波：邻域内最少点数
};
