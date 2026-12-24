#include "PointCloudPlaneFitTool.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

PointCloudPlaneFitTool::PointCloudPlaneFitTool() = default;
PointCloudPlaneFitTool::~PointCloudPlaneFitTool() = default;

void PointCloudPlaneFitTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal in;
    in.name = "Input";
    in.type = PinType::PointCloud;
    in.isInput = true;
    ports.push_back(in);

    for (const char* name : { "CenterX", "CenterY", "CenterZ" })
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Double;
        t.isInput = false;
        t.visibleByDefault = false;
        ports.push_back(t);
    }
    for (const char* name : { "NormalX", "NormalY", "NormalZ", "Flatness", "Rms" })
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

ToolResult PointCloudPlaneFitTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudPlaneFitTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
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

    try
    {
        const cloudutil::PlaneFit fit = cloudutil::fitPlaneLS(*cloudutil::toPcl(src));
        if (!fit.valid)
        {
            m_lastError = "点云点数不足（至少 3 点才能拟合平面）";
            return ToolResult::ToolError;
        }
        out["ColorImage"] = cloudutil::renderColorImage(*src);
        out["CenterX"] = fit.centroid[0];
        out["CenterY"] = fit.centroid[1];
        out["CenterZ"] = fit.centroid[2];
        out["NormalX"] = fit.normal[0];
        out["NormalY"] = fit.normal[1];
        out["NormalZ"] = fit.normal[2];
        out["Flatness"] = fit.maxDist;
        out["Rms"] = fit.rms;
        out["PointCount"] = static_cast<int>(src->size());
        return ToolResult::ToolOk;
    }
    catch (const std::exception& e)
    {
        m_lastError = std::string("平面拟合失败：") + cloudutil::trimError(e.what());
        return ToolResult::ToolError;
    }
}

void PointCloudPlaneFitTool::LoadParam(std::string) {}
void PointCloudPlaneFitTool::SaveParam(std::string) {}
std::string PointCloudPlaneFitTool::SaveParamsToJson() const { return std::string(); }
void PointCloudPlaneFitTool::LoadParamsFromJson(const std::string&) {}

VF_REGISTER_TOOL_ICON(PointCloudPlaneFitTool, "PointCloudPlaneFitTool", "平面拟合", "3D", "cloud-plane-fit");
