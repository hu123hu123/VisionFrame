#pragma once
#include "PointCloudToolBase.h"

// 深度图转点云（3D 分类）：把 16UC1（深度单位*系数，默认 mm）或 32FC1 高度/深度图
// 按针孔相机内参反投影成点云，输出单位为米（x 向右、y 向下、z 向前）。
// 输入：DepthImage(Image)；输出：Output(PointCloud)、PointCount(Int)。
class DepthToCloudTool : public PointCloudToolBase
{
public:
    DepthToCloudTool();
    ~DepthToCloudTool() override;

    std::string ToolName() override { return "DepthToCloudTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    double fx() const { return m_fx; }              void setFx(double v) { m_fx = v; }
    double fy() const { return m_fy; }              void setFy(double v) { m_fy = v; }
    double cx() const { return m_cx; }              void setCx(double v) { m_cx = v; } // 0 = 图像中心
    double cy() const { return m_cy; }              void setCy(double v) { m_cy = v; } // 0 = 图像中心
    double depthScaleMm() const { return m_depthScale; } void setDepthScaleMm(double v) { m_depthScale = v; }
    double minDepthMm() const { return m_minDepth; }     void setMinDepthMm(double v) { m_minDepth = v; }
    double maxDepthMm() const { return m_maxDepth; }     void setMaxDepthMm(double v) { m_maxDepth = v; }
    int    step() const { return m_step; }          void setStep(int v) { m_step = v; }

private:
    double m_fx{ 500.0 };
    double m_fy{ 500.0 };
    double m_cx{ 0.0 };
    double m_cy{ 0.0 };
    double m_depthScale{ 1.0 }; // 每 1 个深度值对应多少毫米
    double m_minDepth{ 0.0 };   // 0 = 不限
    double m_maxDepth{ 0.0 };   // 0 = 不限
    int    m_step{ 1 };         // 像素抽样步长
};
