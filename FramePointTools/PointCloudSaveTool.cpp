#include "PointCloudSaveTool.h"
#include "FJson.h"
#include "CloudIO.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"


PointCloudSaveTool::PointCloudSaveTool() = default;
PointCloudSaveTool::~PointCloudSaveTool() = default;

void PointCloudSaveTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal in;
    in.name = "Input";
    in.type = PinType::PointCloud;
    in.isInput = true;
    ports.push_back(in);

    FTerminal ok;
    ok.name = "Success";
    ok.type = PinType::Bool;
    ok.isInput = false;
    ports.push_back(ok);

    FTerminal cnt;
    cnt.name = "PointCount";
    cnt.type = PinType::Int;
    cnt.isInput = false;
    ports.push_back(cnt);
    cloudutil::addColorImagePort(ports);
}

ToolResult PointCloudSaveTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudSaveTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_lastError.clear();
    if (m_path.empty())
    {
        m_lastError = "未设置保存路径";
        return ToolResult::ToolError;
    }

    FPointCloudPtr cloud;
    const auto it = in.find("Input");
    if (it == in.end() || !cloudutil::fetchCloud(it->second, &cloud))
    {
        m_lastError = "输入终端没有点云数据";
        return ToolResult::ToolError;
    }

    std::string err;
    if (!cloudio::save(FrameToolBase::resolveWritePath(m_path), *cloud, err))
    {
        m_lastError = err;
        return ToolResult::ToolError;
    }

    out["Success"] = true;
    out["PointCount"] = static_cast<int>(cloud->size());
    out["ColorImage"] = cloudutil::renderColorImage(*cloud);
    return ToolResult::ToolOk;
}

void PointCloudSaveTool::LoadParam(std::string) {}
void PointCloudSaveTool::SaveParam(std::string) {}

std::string PointCloudSaveTool::SaveParamsToJson() const
{
    FJsonObject o;
    o["path"] = FString::fromStdString(m_path);
    return FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
}

void PointCloudSaveTool::LoadParamsFromJson(const std::string& json)
{
    const FJsonObject o = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();
    m_path = o["path"].toString().toStdString();
}

VF_REGISTER_TOOL_ICON(PointCloudSaveTool, "PointCloudSaveTool", "点云保存", "3D", "cloud-save");
