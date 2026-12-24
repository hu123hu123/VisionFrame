#include "PointCloudHeightTool.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <limits>

PointCloudHeightTool::PointCloudHeightTool() = default;
PointCloudHeightTool::~PointCloudHeightTool() = default;

void PointCloudHeightTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal in;
    in.name = "Input";
    in.type = PinType::PointCloud;
    in.isInput = true;
    ports.push_back(in);

    FTerminal ref;
    ref.name = "Reference";
    ref.type = PinType::PointCloud;
    ref.isInput = true;
    ref.optional = true;
    ports.push_back(ref);

    FTerminal out;
    out.name = "Output";
    out.type = PinType::PointCloud;
    out.isInput = false;
    ports.push_back(out);

    for (const char* name : { "MaxHeight", "MinHeight", "MeanHeight", "Range" })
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

ToolResult PointCloudHeightTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudHeightTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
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

    FPointCloudPtr ref;
    const auto ir = in.find("Reference");
    if (ir != in.end())
        cloudutil::fetchCloud(ir->second, &ref); // 可选：失败则退回对 Input 自身拟合

    try
    {
        const auto srcPcl = cloudutil::toPcl(src);
        // 注意：必须把共享指针存下来，否则临时 shared_ptr 析构会释放点云，引用悬空
        cloudutil::PclCloud::Ptr refPcl;
        if (ref && !ref->empty())
            refPcl = cloudutil::toPcl(ref);
        const cloudutil::PclCloud& base = refPcl ? *refPcl : *srcPcl;
        const cloudutil::PlaneModel plane = cloudutil::fitPlaneRansac(base, m_threshold, 1000);
        if (!plane.valid)
        {
            m_lastError = "基准面拟合失败（点云不足或阈值设置不合适）";
            return ToolResult::ToolError;
        }

        const size_t n = src->size();
        double hmax = -std::numeric_limits<double>::max();
        double hmin = std::numeric_limits<double>::max();
        double hsum = 0.0;
        for (size_t i = 0; i < n; ++i)
        {
            const double h = plane.a * src->x(i) + plane.b * src->y(i) + plane.c * src->z(i) + plane.d;
            hmax = std::max(hmax, h);
            hmin = std::min(hmin, h);
            hsum += h;
        }
        const double span = std::max(1e-12, hmax - hmin);

        auto dst = std::make_shared<FPointCloud>();
        dst->xyz.reserve(n * 3);
        dst->rgb.reserve(n * 3);
        for (size_t i = 0; i < n; ++i)
        {
            const double h = plane.a * src->x(i) + plane.b * src->y(i) + plane.c * src->z(i) + plane.d;
            uint8_t r = 0, g = 0, b = 0;
            cloudutil::jetColor((h - hmin) / span, r, g, b);
            dst->xyz.push_back(src->x(i));
            dst->xyz.push_back(src->y(i));
            dst->xyz.push_back(src->z(i));
            dst->rgb.push_back(r);
            dst->rgb.push_back(g);
            dst->rgb.push_back(b);
        }

        out["Output"] = FPointCloudPtr(dst);
        out["ColorImage"] = cloudutil::renderColorImage(*dst);
        out["MaxHeight"] = hmax;
        out["MinHeight"] = hmin;
        out["MeanHeight"] = n > 0 ? hsum / static_cast<double>(n) : 0.0;
        out["Range"] = hmax - hmin;
        out["PointCount"] = static_cast<int>(n);
        return ToolResult::ToolOk;
    }
    catch (const std::exception& e)
    {
        m_lastError = std::string("高度计算失败：") + cloudutil::trimError(e.what());
        return ToolResult::ToolError;
    }
}

void PointCloudHeightTool::LoadParam(std::string) {}
void PointCloudHeightTool::SaveParam(std::string) {}

std::string PointCloudHeightTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["distanceThreshold"] = m_threshold;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void PointCloudHeightTool::LoadParamsFromJson(const std::string& json)
{
    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_threshold = o["distanceThreshold"].toDouble(m_threshold);
}

VF_REGISTER_TOOL_ICON(PointCloudHeightTool, "PointCloudHeightTool", "高度计算", "3D", "cloud-height-calc");
