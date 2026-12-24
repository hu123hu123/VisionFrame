#include "PointCloudPassThroughTool.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <pcl/filters/passthrough.h>

PointCloudPassThroughTool::PointCloudPassThroughTool() = default;
PointCloudPassThroughTool::~PointCloudPassThroughTool() = default;

void PointCloudPassThroughTool::GetTerminals(std::vector<FTerminal>& ports) const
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

    FTerminal removed;
    removed.name = "RemovedCount";
    removed.type = PinType::Int;
    removed.isInput = false;
    ports.push_back(removed);
    cloudutil::addColorImagePort(ports);
}

ToolResult PointCloudPassThroughTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudPassThroughTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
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
    if (m_min > m_max)
    {
        m_lastError = "直通滤波下限大于上限";
        return ToolResult::ToolError;
    }
    static const char* kFields[3] = { "x", "y", "z" };
    if (m_axis < 0 || m_axis > 2)
    {
        m_lastError = "过滤轴无效（应为 X / Y / Z）";
        return ToolResult::ToolError;
    }

    try
    {
        const auto pclIn = cloudutil::toPcl(src);
        pcl::PointCloud<pcl::PointXYZ> pclOut;
        pcl::PassThrough<pcl::PointXYZ> pass;
        pass.setInputCloud(pclIn);
        pass.setFilterFieldName(kFields[m_axis]);
        pass.setFilterLimits(static_cast<float>(m_min), static_cast<float>(m_max));
        pass.setNegative(m_negative);
        pass.filter(pclOut);

        FPointCloudPtr dst = cloudutil::fromPcl(pclOut);
        if (dst->empty())
        {
            m_lastError = "直通滤波后没有剩余点（区间外全部被剔除）";
            return ToolResult::ToolError;
        }
        out["Output"] = dst;
        out["PointCount"] = static_cast<int>(dst->size());
        out["RemovedCount"] = static_cast<int>(src->size() - dst->size());
        out["ColorImage"] = cloudutil::renderColorImage(*dst);
        return ToolResult::ToolOk;
    }
    catch (const std::exception& e)
    {
        m_lastError = std::string("直通滤波失败：") + cloudutil::trimError(e.what());
        return ToolResult::ToolError;
    }
}

void PointCloudPassThroughTool::LoadParam(std::string) {}
void PointCloudPassThroughTool::SaveParam(std::string) {}

std::string PointCloudPassThroughTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["axis"] = m_axis;
    o["min"] = m_min;
    o["max"] = m_max;
    o["negative"] = m_negative;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void PointCloudPassThroughTool::LoadParamsFromJson(const std::string& json)
{
    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_axis = o["axis"].toInt(m_axis);
    m_min = o["min"].toDouble(m_min);
    m_max = o["max"].toDouble(m_max);
    m_negative = o["negative"].toBool(m_negative);
}

VF_REGISTER_TOOL_ICON(PointCloudPassThroughTool, "PointCloudPassThroughTool", "直通滤波", "3D", "cloud-pass");
