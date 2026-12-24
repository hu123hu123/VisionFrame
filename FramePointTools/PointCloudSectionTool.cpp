#include "PointCloudSectionTool.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

PointCloudSectionTool::PointCloudSectionTool() = default;
PointCloudSectionTool::~PointCloudSectionTool() = default;

void PointCloudSectionTool::GetTerminals(std::vector<FTerminal>& ports) const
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

    for (const char* name : { "Width", "Height" })
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Double;
        t.isInput = false;
        ports.push_back(t);
    }
    cloudutil::addColorImagePort(ports);
}

ToolResult PointCloudSectionTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudSectionTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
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
    if (m_axis < 0 || m_axis > 2)
    {
        m_lastError = "截面法向轴无效（应为 X / Y / Z）";
        return ToolResult::ToolError;
    }
    if (!(m_thick > 0.0))
    {
        m_lastError = "截面厚度必须大于 0";
        return ToolResult::ToolError;
    }

    const double half = m_thick * 0.5;
    const int a1 = (m_axis + 1) % 3;
    const int a2 = (m_axis + 2) % 3;
    double lo1 = 1e300, hi1 = -1e300, lo2 = 1e300, hi2 = -1e300;

    auto dst = std::make_shared<FPointCloud>();
    const size_t n = src->size();
    for (size_t i = 0; i < n; ++i)
    {
        const double p[3] = { src->x(i), src->y(i), src->z(i) };
        if (std::abs(p[m_axis] - m_pos) > half)
            continue;
        dst->xyz.push_back(static_cast<float>(p[0]));
        dst->xyz.push_back(static_cast<float>(p[1]));
        dst->xyz.push_back(static_cast<float>(p[2]));
        if (src->hasRgb())
        {
            dst->rgb.push_back(src->rgb[i * 3 + 0]);
            dst->rgb.push_back(src->rgb[i * 3 + 1]);
            dst->rgb.push_back(src->rgb[i * 3 + 2]);
        }
        lo1 = std::min(lo1, p[a1]); hi1 = std::max(hi1, p[a1]);
        lo2 = std::min(lo2, p[a2]); hi2 = std::max(hi2, p[a2]);
    }

    if (dst->empty())
    {
        m_lastError = "截面内没有点（位置或厚度设置不合适？）";
        return ToolResult::ToolError;
    }

    out["Output"] = FPointCloudPtr(dst);
    out["PointCount"] = static_cast<int>(dst->size());
    out["Width"] = hi1 - lo1;
    out["Height"] = hi2 - lo2;
    out["ColorImage"] = cloudutil::renderColorImage(*dst);
    return ToolResult::ToolOk;
}

void PointCloudSectionTool::LoadParam(std::string) {}
void PointCloudSectionTool::SaveParam(std::string) {}

std::string PointCloudSectionTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["axis"] = m_axis;
    o["position"] = m_pos;
    o["thickness"] = m_thick;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void PointCloudSectionTool::LoadParamsFromJson(const std::string& json)
{
    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_axis = o["axis"].toInt(m_axis);
    m_pos = o["position"].toDouble(m_pos);
    m_thick = o["thickness"].toDouble(m_thick);
}

VF_REGISTER_TOOL_ICON(PointCloudSectionTool, "PointCloudSectionTool", "截面提取", "3D", "cloud-section");
