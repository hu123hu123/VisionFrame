#pragma once
#include "PointCloudToolBase.h"
#include "PointCloud.h"
#include "Frame3DGraphic.h"

#include <algorithm>
#include <cmath>
#include <memory>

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

    // 图形契约：唯一可编辑图形 = 模板框（Box，OBB；角点手柄可拖）
    int get3DGraphicCount() const override { return 1; }
    Frame3DGraphicBase* get3DGraphicBase(int index) const override;
    void set3DGraphicBase(int index, Frame3DGraphicBase* g) override;
    int get3DResultGraphicCount() const override;
    Frame3DGraphicBase* get3DResultGraphicBase(int index) const override;

    // 首次显示模板点云时把默认框贴合点云包围盒（用户随后拖角点微调）。
    // 内联实现：界面程序集不链接工具 DLL，只能调用工具头里的内联方法。
    void alignBoxToCloud(const FPointCloud& cloud)
    {
        if (!m_box || cloud.empty())
            return;
        const bool isDefault = std::fabs(m_box->getNumber("centerX")) < 1e-9
            && std::fabs(m_box->getNumber("centerY")) < 1e-9
            && std::fabs(m_box->getNumber("centerZ")) < 1e-9
            && std::fabs(m_box->getNumber("sizeX") - 0.1) < 1e-9
            && std::fabs(m_box->getNumber("sizeY") - 0.1) < 1e-9
            && std::fabs(m_box->getNumber("sizeZ") - 0.1) < 1e-9;
        if (!isDefault)
            return;
        double mn[3] = { 1e300, 1e300, 1e300 }, mx[3] = { -1e300, -1e300, -1e300 };
        for (size_t i = 0; i < cloud.size(); ++i)
        {
            const double x = cloud.x(i), y = cloud.y(i), z = cloud.z(i);
            mn[0] = std::min(mn[0], x); mx[0] = std::max(mx[0], x);
            mn[1] = std::min(mn[1], y); mx[1] = std::max(mx[1], y);
            mn[2] = std::min(mn[2], z); mx[2] = std::max(mx[2], z);
        }
        m_box->setNumber("centerX", (mn[0] + mx[0]) * 0.5);
        m_box->setNumber("centerY", (mn[1] + mx[1]) * 0.5);
        m_box->setNumber("centerZ", (mn[2] + mx[2]) * 0.5);
        m_box->setNumber("sizeX", std::max(0.001, (mx[0] - mn[0]) * 0.8));
        m_box->setNumber("sizeY", std::max(0.001, (mx[1] - mn[1]) * 0.8));
        m_box->setNumber("sizeZ", std::max(0.001, (mx[2] - mn[2]) * 0.8));
    }

    // 最近一次执行模板来源是否为 Template 终端（终端优先于 templatePath）
    bool templateFromTerminal() const { return m_templateFromTerminal; }

private:
    std::string m_templatePath;
    std::unique_ptr<Frame3DGraphicBase> m_box;        // 模板框（可编辑）
    std::unique_ptr<Frame3DGraphicBase> m_poseLabel;  // 位姿标签（只读结果图形）
    bool        m_templateFromTerminal{ false };
    double m_leafSize{ 0.005 };      // 降采样体素边长（m）
    double m_normalRadius{ 0.01 };   // 法线估计半径（m）
    double m_fpfhRadius{ 0.02 };     // FPFH 特征半径（m）
    double m_maxCorrDist{ 0.02 };    // 粗/精配准最大对应点距离（m）
    int    m_maxIter{ 3000 };        // 粗配准 RANSAC 迭代次数
    int    m_icpMaxIter{ 50 };       // ICP 最大迭代次数
};
