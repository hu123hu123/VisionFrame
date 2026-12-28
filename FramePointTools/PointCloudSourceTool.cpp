#include "PointCloudSourceTool.h"
#include "FJson.h"
#include "CloudIO.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"


PointCloudSourceTool::PointCloudSourceTool() = default;
PointCloudSourceTool::~PointCloudSourceTool() = default;

void PointCloudSourceTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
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

ToolResult PointCloudSourceTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudSourceTool::execute(const std::map<std::string, NodeData>&, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_lastError.clear();
    if (m_path.empty())
    {
        m_lastError = "未设置点云文件路径";
        return ToolResult::ToolError;
    }

    auto cloud = std::make_shared<FPointCloud>();
    std::string err;
    if (!cloudio::load(FrameToolBase::resolvePath(m_path), *cloud, err))
    {
        m_lastError = err;
        return ToolResult::ToolError;
    }

    out["Output"] = FPointCloudPtr(cloud);
    out["PointCount"] = static_cast<int>(cloud->size());
    out["ColorImage"] = cloudutil::renderColorImage(*cloud);
    return ToolResult::ToolOk;
}

void PointCloudSourceTool::LoadParam(std::string) {}
void PointCloudSourceTool::SaveParam(std::string) {}

std::string PointCloudSourceTool::SaveParamsToJson() const
{
    FJsonObject o;
    o["path"] = FString::fromStdString(m_path);
    return FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
}

void PointCloudSourceTool::LoadParamsFromJson(const std::string& json)
{
    const FJsonObject o = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();
    m_path = o["path"].toString().toStdString();
}

VF_REGISTER_TOOL_ICON(PointCloudSourceTool, "PointCloudSourceTool", "点云读取", "3D", "cloud-source");
