#include "PointCloudVoxelTool.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <pcl/filters/voxel_grid.h>

PointCloudVoxelTool::PointCloudVoxelTool() = default;
PointCloudVoxelTool::~PointCloudVoxelTool() = default;

void PointCloudVoxelTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal in;
    in.name = "Input";
    in.type = PinType::PointCloud;
    in.isInput = true;
    ports.push_back(in);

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

    FTerminal inCnt;
    inCnt.name = "InputCount";
    inCnt.type = PinType::Int;
    inCnt.isInput = false;
    ports.push_back(inCnt);
    cloudutil::addColorImagePort(ports);
}

ToolResult PointCloudVoxelTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudVoxelTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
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
    if (!(m_leafSize > 0.0))
    {
        m_lastError = "体素边长必须大于 0";
        return ToolResult::ToolError;
    }

    try
    {
        const auto pclIn = cloudutil::toPcl(src);
        pcl::PointCloud<pcl::PointXYZ> pclOut;
        pcl::VoxelGrid<pcl::PointXYZ> vg;
        vg.setInputCloud(pclIn);
        const float leaf = static_cast<float>(m_leafSize);
        vg.setLeafSize(leaf, leaf, leaf);
        vg.filter(pclOut);

        FPointCloudPtr dst = cloudutil::fromPcl(pclOut);
        if (dst->empty())
        {
            m_lastError = "体素降采样后没有剩余点（体素过大？）";
            return ToolResult::ToolError;
        }
        out["Output"] = dst;
        out["PointCount"] = static_cast<int>(dst->size());
        out["InputCount"] = static_cast<int>(src->size());
        out["ColorImage"] = cloudutil::renderColorImage(*dst);
        return ToolResult::ToolOk;
    }
    catch (const std::exception& e)
    {
        m_lastError = std::string("体素降采样失败：") + cloudutil::trimError(e.what());
        return ToolResult::ToolError;
    }
}

void PointCloudVoxelTool::LoadParam(std::string) {}
void PointCloudVoxelTool::SaveParam(std::string) {}

std::string PointCloudVoxelTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["leafSize"] = m_leafSize;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void PointCloudVoxelTool::LoadParamsFromJson(const std::string& json)
{
    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_leafSize = o["leafSize"].toDouble(m_leafSize);
}

VF_REGISTER_TOOL_ICON(PointCloudVoxelTool, "PointCloudVoxelTool", "体素降采样", "3D", "cloud-voxel");
