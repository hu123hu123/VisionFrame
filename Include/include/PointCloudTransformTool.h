#pragma once
#include "PointCloudToolBase.h"

// 点云变换（3D 分类）：绕 X/Y/Z 旋转（度，按 Z*Y*X 顺序）后平移，单位与点云一致（默认米）。
// 输入：Input(PointCloud)；输出：Output(PointCloud)、PointCount(Int)。
class PointCloudTransformTool : public PointCloudToolBase
{
public:
    PointCloudTransformTool();
    ~PointCloudTransformTool() override;

    std::string ToolName() override { return "PointCloudTransformTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    double tx() const { return m_tx; }  void setTx(double v) { m_tx = v; }
    double ty() const { return m_ty; }  void setTy(double v) { m_ty = v; }
    double tz() const { return m_tz; }  void setTz(double v) { m_tz = v; }
    double rx() const { return m_rx; }  void setRx(double v) { m_rx = v; }
    double ry() const { return m_ry; }  void setRy(double v) { m_ry = v; }
    double rz() const { return m_rz; }  void setRz(double v) { m_rz = v; }

private:
    double m_tx{ 0.0 }, m_ty{ 0.0 }, m_tz{ 0.0 }; // 平移（米）
    double m_rx{ 0.0 }, m_ry{ 0.0 }, m_rz{ 0.0 }; // 旋转（度）
};
