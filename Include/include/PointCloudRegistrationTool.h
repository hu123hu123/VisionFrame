#pragma once
#include "PointCloudToolBase.h"

// 3D 模板匹配 / 配准（3D 分类）：模板文件加载后，对输入点云做
// FPFH + SampleConsensusPrerejective 粗配准，再用 ICP 精配准，输出 6DoF 位姿。
// 输入：Input(PointCloud，待定位实测点云)；输出：Output(已配准到模板坐标系的点云)、
//       PoseX/Y/Z(m)、Roll/Pitch/Yaw(°)、FitnessScore(Double)、Converged(Bool)。
class PointCloudRegistrationTool : public PointCloudToolBase
{
public:
    PointCloudRegistrationTool();
    ~PointCloudRegistrationTool() override;

    std::string ToolName() override { return "PointCloudRegistrationTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    const std::string& templatePath() const { return m_templatePath; } void setTemplatePath(const std::string& v) { m_templatePath = v; }
    double leafSize() const { return m_leafSize; }                    void setLeafSize(double v) { m_leafSize = v; }
    double normalRadius() const { return m_normalRadius; }            void setNormalRadius(double v) { m_normalRadius = v; }
    double fpfhRadius() const { return m_fpfhRadius; }                void setFpfhRadius(double v) { m_fpfhRadius = v; }
    double maxCorrespondenceDistance() const { return m_maxCorrDist; } void setMaxCorrespondenceDistance(double v) { m_maxCorrDist = v; }
    int    maxIterations() const { return m_maxIter; }                void setMaxIterations(int v) { m_maxIter = v; }
    int    icpMaxIterations() const { return m_icpMaxIter; }          void setIcpMaxIterations(int v) { m_icpMaxIter = v; }

private:
    std::string m_templatePath;
    double m_leafSize{ 0.005 };      // 降采样体素边长（m）
    double m_normalRadius{ 0.01 };   // 法线估计半径（m）
    double m_fpfhRadius{ 0.02 };     // FPFH 特征半径（m）
    double m_maxCorrDist{ 0.02 };    // 粗/精配准最大对应点距离（m）
    int    m_maxIter{ 3000 };        // 粗配准 RANSAC 迭代次数
    int    m_icpMaxIter{ 50 };       // ICP 最大迭代次数
};
