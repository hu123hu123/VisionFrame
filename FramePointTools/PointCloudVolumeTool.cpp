#include "PointCloudVolumeTool.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

PointCloudVolumeTool::PointCloudVolumeTool() = default;
PointCloudVolumeTool::~PointCloudVolumeTool() = default;

void PointCloudVolumeTool::GetTerminals(std::vector<FTerminal>& ports) const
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

    for (const char* name : { "Volume", "BaseArea", "MaxHeight" })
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

ToolResult PointCloudVolumeTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudVolumeTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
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
    if (!(m_resolution > 0.0))
    {
        m_lastError = "栅格边长必须大于 0";
        return ToolResult::ToolError;
    }

    FPointCloudPtr ref;
    const auto ir = in.find("Reference");
    if (ir != in.end())
        cloudutil::fetchCloud(ir->second, &ref);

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

        // 基准面上正交基 u/v（法向 n = (a,b,c)，已归一化）
        double n[3] = { plane.a, plane.b, plane.c };
        double up[3] = { 0, 0, 1 };
        if (std::abs(n[2]) > 0.99)
        {
            up[0] = 0; up[1] = 1; up[2] = 0;
        }
        // u = normalize(cross(n, up))
        double u[3] = { n[1] * up[2] - n[2] * up[1],
                        n[2] * up[0] - n[0] * up[2],
                        n[0] * up[1] - n[1] * up[0] };
        const double ul = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
        if (!(ul > 1e-12))
        {
            m_lastError = "基准面正交基构建失败";
            return ToolResult::ToolError;
        }
        u[0] /= ul; u[1] /= ul; u[2] /= ul;
        // v = cross(n, u)
        double v[3] = { n[1] * u[2] - n[2] * u[1],
                        n[2] * u[0] - n[0] * u[2],
                        n[0] * u[1] - n[1] * u[0] };

        // 平面上一点 p0 = -d * n
        const double p0[3] = { -plane.d * n[0], -plane.d * n[1], -plane.d * n[2] };

        // 用输入点云平面坐标求栅格范围
        auto proj = [&](size_t i, double& cu, double& cv, double& h) {
            const double px[3] = { src->x(i) - p0[0], src->y(i) - p0[1], src->z(i) - p0[2] };
            cu = px[0] * u[0] + px[1] * u[1] + px[2] * u[2];
            cv = px[0] * v[0] + px[1] * v[1] + px[2] * v[2];
            h = plane.a * src->x(i) + plane.b * src->y(i) + plane.c * src->z(i) + plane.d;
        };

        // 高度不超过基准面距离阈值的点视为基准面本身（噪声带），不计入体积/底面积
        const double deadZone = m_threshold;
        std::map<std::pair<int, int>, double> cellMax; // 每格最高点高度
        double umin = 1e300, umax = -1e300, vmin = 1e300, vmax = -1e300;
        int positive = 0;
        for (size_t i = 0; i < src->size(); ++i)
        {
            double cu = 0, cv = 0, h = 0;
            proj(i, cu, cv, h);
            if (!(h > deadZone))
                continue;
            umin = std::min(umin, cu); umax = std::max(umax, cu);
            vmin = std::min(vmin, cv); vmax = std::max(vmax, cv);
            ++positive;
        }
        if (positive == 0)
        {
            m_lastError = "点云没有高于基准面死区（距离阈值）的点，无法积分体积";
            return ToolResult::ToolError;
        }
        const double inv = 1.0 / m_resolution;
        double maxH = 0.0;
        for (size_t i = 0; i < src->size(); ++i)
        {
            double cu = 0, cv = 0, h = 0;
            proj(i, cu, cv, h);
            if (!(h > deadZone))
                continue;
            const int gi = static_cast<int>(std::floor((cu - umin) * inv));
            const int gj = static_cast<int>(std::floor((cv - vmin) * inv));
            auto key = std::make_pair(gi, gj);
            auto found = cellMax.find(key);
            if (found == cellMax.end() || h > found->second)
                cellMax[key] = h;
            maxH = std::max(maxH, h);
        }

        const double cellArea = m_resolution * m_resolution;
        double volume = 0.0;
        for (const auto& kv : cellMax)
            volume += kv.second * cellArea;
        const double baseArea = static_cast<double>(cellMax.size()) * cellArea;

        out["ColorImage"] = cloudutil::renderColorImage(*src);
        out["Volume"] = volume;
        out["BaseArea"] = baseArea;
        out["MaxHeight"] = maxH;
        out["PointCount"] = positive;
        return ToolResult::ToolOk;
    }
    catch (const std::exception& e)
    {
        m_lastError = std::string("体积计算失败：") + cloudutil::trimError(e.what());
        return ToolResult::ToolError;
    }
}

void PointCloudVolumeTool::LoadParam(std::string) {}
void PointCloudVolumeTool::SaveParam(std::string) {}

std::string PointCloudVolumeTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["gridResolution"] = m_resolution;
    o["distanceThreshold"] = m_threshold;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void PointCloudVolumeTool::LoadParamsFromJson(const std::string& json)
{
    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_resolution = o["gridResolution"].toDouble(m_resolution);
    m_threshold = o["distanceThreshold"].toDouble(m_threshold);
}

VF_REGISTER_TOOL_ICON(PointCloudVolumeTool, "PointCloudVolumeTool", "体积计算", "3D", "cloud-volume");
