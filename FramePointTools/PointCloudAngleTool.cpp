#include "PointCloudAngleTool.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <algorithm>
#include <cmath>

PointCloudAngleTool::PointCloudAngleTool() = default;
PointCloudAngleTool::~PointCloudAngleTool() = default;

void PointCloudAngleTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    for (const char* name : { "InputA", "InputB" })
    {
        FTerminal in;
        in.name = name;
        in.type = PinType::PointCloud;
        in.isInput = true;
        ports.push_back(in);
    }
    FTerminal ang;
    ang.name = "AngleDeg";
    ang.type = PinType::Double;
    ang.isInput = false;
    ports.push_back(ang);

    FTerminal dist;
    dist.name = "CentroidDistance";
    dist.type = PinType::Double;
    dist.isInput = false;
    ports.push_back(dist);

    for (const char* name : { "Parallel", "Perpendicular" })
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Bool;
        t.isInput = false;
        ports.push_back(t);
    }
    cloudutil::addColorImagePort(ports);
}

ToolResult PointCloudAngleTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudAngleTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_lastError.clear();

    FPointCloudPtr a, b;
    const auto ia = in.find("InputA");
    const auto ib = in.find("InputB");
    if (ia == in.end() || !cloudutil::fetchCloud(ia->second, &a))
    {
        m_lastError = "输入终端 InputA 没有点云数据";
        return ToolResult::ToolError;
    }
    if (ib == in.end() || !cloudutil::fetchCloud(ib->second, &b))
    {
        m_lastError = "输入终端 InputB 没有点云数据";
        return ToolResult::ToolError;
    }

    const cloudutil::PlaneFit fa = cloudutil::fitPlaneLS(*cloudutil::toPcl(a));
    const cloudutil::PlaneFit fb = cloudutil::fitPlaneLS(*cloudutil::toPcl(b));
    if (!fa.valid || !fb.valid)
    {
        m_lastError = "两路点云都需要至少 3 个点才能拟合平面";
        return ToolResult::ToolError;
    }

    const double dot = std::clamp(std::abs(fa.normal[0] * fb.normal[0] +
                                           fa.normal[1] * fb.normal[1] +
                                           fa.normal[2] * fb.normal[2]), 0.0, 1.0);
    const double angle = std::acos(dot) * 180.0 / 3.14159265358979323846;
    const double dx = fa.centroid[0] - fb.centroid[0];
    const double dy = fa.centroid[1] - fb.centroid[1];
    const double dz = fa.centroid[2] - fb.centroid[2];

    out["ColorImage"] = cloudutil::renderColorImage(*a);
    out["AngleDeg"] = angle;
    out["CentroidDistance"] = std::sqrt(dx * dx + dy * dy + dz * dz);
    out["Parallel"] = angle < 1.0;
    out["Perpendicular"] = std::abs(angle - 90.0) < 1.0;
    return ToolResult::ToolOk;
}

void PointCloudAngleTool::LoadParam(std::string) {}
void PointCloudAngleTool::SaveParam(std::string) {}
std::string PointCloudAngleTool::SaveParamsToJson() const { return std::string(); }
void PointCloudAngleTool::LoadParamsFromJson(const std::string&) {}

VF_REGISTER_TOOL_ICON(PointCloudAngleTool, "PointCloudAngleTool", "平面角度量测", "3D", "cloud-angle");
