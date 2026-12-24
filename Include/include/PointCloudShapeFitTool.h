#pragma once
#include "PointCloudToolBase.h"

// 几何体拟合（3D 分类，RANSAC）：球 / 圆柱 / 圆三类模型，输出中心、半径、轴向与内点点云。
// 输入：Input(PointCloud)；输出：Output(内点)、CenterX/Y/Z、Radius、AxisX/Y/Z(Double)、InlierCount(Int)。
class PointCloudShapeFitTool : public PointCloudToolBase
{
public:
    enum Mode
    {
        Sphere = 0,
        Cylinder = 1,
        Circle = 2
    };

    PointCloudShapeFitTool();
    ~PointCloudShapeFitTool() override;

    std::string ToolName() override { return "PointCloudShapeFitTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    int    mode() const { return m_mode; }              void setMode(int v) { m_mode = v; }
    double distanceThreshold() const { return m_threshold; } void setDistanceThreshold(double v) { m_threshold = v; }
    int    maxIterations() const { return m_maxIter; }  void setMaxIterations(int v) { m_maxIter = v; }
    double minRadius() const { return m_minRadius; }    void setMinRadius(double v) { m_minRadius = v; }
    double maxRadius() const { return m_maxRadius; }    void setMaxRadius(double v) { m_maxRadius = v; }

private:
    int    m_mode{ Sphere };
    double m_threshold{ 0.005 };
    int    m_maxIter{ 3000 };
    double m_minRadius{ 0.0 }; // 0/0 = 不限半径
    double m_maxRadius{ 0.0 };
};
