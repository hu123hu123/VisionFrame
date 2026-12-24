#include "PointCloudMergeTool.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <QJsonDocument>
#include <QJsonObject>

PointCloudMergeTool::PointCloudMergeTool() = default;
PointCloudMergeTool::~PointCloudMergeTool() = default;

void PointCloudMergeTool::GetTerminals(std::vector<FTerminal>& ports) const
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
    FTerminal out;
    out.name = "Output";
    out.type = PinType::PointCloud;
    out.isInput = false;
    ports.push_back(out);

    FTerminal cnt;
    cnt.name = "PointCount";
    cnt.type = PinType::Int;
    cnt.isInput = false;
    ports.push_back(cnt);
    cloudutil::addColorImagePort(ports);
}

ToolResult PointCloudMergeTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudMergeTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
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

    auto dst = std::make_shared<FPointCloud>();
    const size_t na = a->size(), nb = b->size();
    dst->xyz.reserve((na + nb) * 3);
    dst->xyz.insert(dst->xyz.end(), a->xyz.begin(), a->xyz.end());
    dst->xyz.insert(dst->xyz.end(), b->xyz.begin(), b->xyz.end());
    if (a->hasRgb() && b->hasRgb())
    {
        dst->rgb.reserve((na + nb) * 3);
        dst->rgb.insert(dst->rgb.end(), a->rgb.begin(), a->rgb.end());
        dst->rgb.insert(dst->rgb.end(), b->rgb.begin(), b->rgb.end());
    }

    out["Output"] = FPointCloudPtr(dst);
    out["PointCount"] = static_cast<int>(na + nb);
    out["ColorImage"] = cloudutil::renderColorImage(*dst);
    return ToolResult::ToolOk;
}

void PointCloudMergeTool::LoadParam(std::string) {}
void PointCloudMergeTool::SaveParam(std::string) {}
std::string PointCloudMergeTool::SaveParamsToJson() const { return std::string(); }
void PointCloudMergeTool::LoadParamsFromJson(const std::string&) {}

VF_REGISTER_TOOL_ICON(PointCloudMergeTool, "PointCloudMergeTool", "点云合并", "3D", "cloud-merge");
