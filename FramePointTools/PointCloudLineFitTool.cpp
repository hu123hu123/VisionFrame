#include "PointCloudLineFitTool.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <pcl/point_cloud.h>
#include <pcl/point_types.h>

#include <Eigen/Core>
#include <Eigen/Eigenvalues>
#include <cmath>

PointCloudLineFitTool::PointCloudLineFitTool() = default;
PointCloudLineFitTool::~PointCloudLineFitTool() = default;

void PointCloudLineFitTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal in;
    in.name = "Input";
    in.type = PinType::PointCloud;
    in.isInput = true;
    ports.push_back(in);

    for (const char* name : { "CentroidX", "CentroidY", "CentroidZ",
                              "DirX", "DirY", "DirZ", "Rms" })
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Double;
        t.isInput = false;
        ports.push_back(t);
    }
    FTerminal cnt;
    cnt.name = "PointCount";
    cnt.type = PinType::Int;
    cnt.isInput = false;
    ports.push_back(cnt);
    cloudutil::addColorImagePort(ports);
}

ToolResult PointCloudLineFitTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudLineFitTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_lastError.clear();

    FPointCloudPtr src;
    const auto it = in.find("Input");
    if (it == in.end() || !cloudutil::fetchCloud(it->second, &src))
    {
        m_lastError = "输入终端没有点云数据";
        return ToolResult::ToolError;
    }
    const size_t n = src->size();
    if (n < 3)
    {
        m_lastError = "点云点数不足（至少 3 点才能拟合直线）";
        return ToolResult::ToolError;
    }

    Eigen::Vector3d mean(0, 0, 0);
    for (size_t i = 0; i < n; ++i)
    {
        mean.x() += src->x(i); mean.y() += src->y(i); mean.z() += src->z(i);
    }
    mean /= static_cast<double>(n);

    Eigen::Matrix3d cov = Eigen::Matrix3d::Zero();
    for (size_t i = 0; i < n; ++i)
    {
        const Eigen::Vector3d p(src->x(i), src->y(i), src->z(i));
        const Eigen::Vector3d d = p - mean;
        cov += d * d.transpose();
    }
    cov /= static_cast<double>(n);

    Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d> solver(cov);
    if (solver.info() != Eigen::Success)
    {
        m_lastError = "直线拟合特征分解失败";
        return ToolResult::ToolError;
    }
    // 特征值升序：最大特征值（列 2）对应方向
    Eigen::Vector3d dir = solver.eigenvectors().col(2).normalized();

    double sum2 = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const Eigen::Vector3d p(src->x(i), src->y(i), src->z(i));
        const Eigen::Vector3d d = p - mean;
        const double perp = (d - dir * d.dot(dir)).norm();
        sum2 += perp * perp;
    }

    out["ColorImage"] = cloudutil::renderColorImage(*src);
    out["CentroidX"] = mean.x(); out["CentroidY"] = mean.y(); out["CentroidZ"] = mean.z();
    out["DirX"] = dir.x(); out["DirY"] = dir.y(); out["DirZ"] = dir.z();
    out["Rms"] = std::sqrt(sum2 / static_cast<double>(n));
    out["PointCount"] = static_cast<int>(n);
    return ToolResult::ToolOk;
}

void PointCloudLineFitTool::LoadParam(std::string) {}
void PointCloudLineFitTool::SaveParam(std::string) {}
std::string PointCloudLineFitTool::SaveParamsToJson() const { return std::string(); }
void PointCloudLineFitTool::LoadParamsFromJson(const std::string&) {}

VF_REGISTER_TOOL_ICON(PointCloudLineFitTool, "PointCloudLineFitTool", "直线拟合", "3D", "cloud-line-fit");
