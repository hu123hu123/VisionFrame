#include "PointCloudDistanceTool.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <pcl/kdtree/kdtree_flann.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

PointCloudDistanceTool::PointCloudDistanceTool() = default;
PointCloudDistanceTool::~PointCloudDistanceTool() = default;

void PointCloudDistanceTool::GetTerminals(std::vector<FTerminal>& ports) const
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
    for (const char* name : { "MinDistance", "MeanDistance", "MaxDistance" })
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

ToolResult PointCloudDistanceTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudDistanceTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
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

    try
    {
        const auto aPcl = cloudutil::toPcl(a);
        const auto bPcl = cloudutil::toPcl(b);
        pcl::KdTreeFLANN<pcl::PointXYZ> tree;
        tree.setInputCloud(bPcl);

        double mn = std::numeric_limits<double>::max();
        double mx = 0.0, sum = 0.0;
        std::vector<int> idx(1);
        std::vector<float> distSq(1);
        for (const pcl::PointXYZ& p : aPcl->points)
        {
            double d = 0.0;
            if (tree.nearestKSearch(p, 1, idx, distSq) > 0)
                d = std::sqrt(static_cast<double>(std::max(0.0f, distSq[0])));
            mn = std::min(mn, d);
            mx = std::max(mx, d);
            sum += d;
        }
        const size_t n = aPcl->size();
        out["ColorImage"] = cloudutil::renderColorImage(*a);
        out["MinDistance"] = n ? mn : 0.0;
        out["MaxDistance"] = n ? mx : 0.0;
        out["MeanDistance"] = n ? sum / static_cast<double>(n) : 0.0;
        out["PointCount"] = static_cast<int>(n);
        return ToolResult::ToolOk;
    }
    catch (const std::exception& e)
    {
        m_lastError = std::string("距离量测失败：") + cloudutil::trimError(e.what());
        return ToolResult::ToolError;
    }
}

void PointCloudDistanceTool::LoadParam(std::string) {}
void PointCloudDistanceTool::SaveParam(std::string) {}
std::string PointCloudDistanceTool::SaveParamsToJson() const { return std::string(); }
void PointCloudDistanceTool::LoadParamsFromJson(const std::string&) {}

VF_REGISTER_TOOL_ICON(PointCloudDistanceTool, "PointCloudDistanceTool", "点云距离量测", "3D", "cloud-distance");
