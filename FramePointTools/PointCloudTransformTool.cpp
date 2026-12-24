#include "PointCloudTransformTool.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>

namespace
{
constexpr double kPi = 3.14159265358979323846;
}

PointCloudTransformTool::PointCloudTransformTool() = default;
PointCloudTransformTool::~PointCloudTransformTool() = default;

void PointCloudTransformTool::GetTerminals(std::vector<FTerminal>& ports) const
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
    cloudutil::addColorImagePort(ports);
}

ToolResult PointCloudTransformTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudTransformTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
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

    const double ax = m_rx * kPi / 180.0, ay = m_ry * kPi / 180.0, az = m_rz * kPi / 180.0;
    const double cx = std::cos(ax), sx = std::sin(ax);
    const double cy = std::cos(ay), sy = std::sin(ay);
    const double cz = std::cos(az), sz = std::sin(az);
    // R = Rz * Ry * Rx
    const double r00 = cz * cy;
    const double r01 = cz * sy * sx - sz * cx;
    const double r02 = cz * sy * cx + sz * sx;
    const double r10 = sz * cy;
    const double r11 = sz * sy * sx + cz * cx;
    const double r12 = sz * sy * cx - cz * sx;
    const double r20 = -sy;
    const double r21 = cy * sx;
    const double r22 = cy * cx;

    auto dst = std::make_shared<FPointCloud>();
    const size_t n = src->size();
    dst->xyz.resize(n * 3);
    const bool keepRgb = src->hasRgb();
    if (keepRgb)
        dst->rgb = src->rgb;
    for (size_t i = 0; i < n; ++i)
    {
        const double x = src->x(i), y = src->y(i), z = src->z(i);
        dst->xyz[i * 3 + 0] = static_cast<float>(r00 * x + r01 * y + r02 * z + m_tx);
        dst->xyz[i * 3 + 1] = static_cast<float>(r10 * x + r11 * y + r12 * z + m_ty);
        dst->xyz[i * 3 + 2] = static_cast<float>(r20 * x + r21 * y + r22 * z + m_tz);
    }

    out["Output"] = FPointCloudPtr(dst);
    out["PointCount"] = static_cast<int>(n);
    out["ColorImage"] = cloudutil::renderColorImage(*dst);
    return ToolResult::ToolOk;
}

void PointCloudTransformTool::LoadParam(std::string) {}
void PointCloudTransformTool::SaveParam(std::string) {}

std::string PointCloudTransformTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["tx"] = m_tx; o["ty"] = m_ty; o["tz"] = m_tz;
    o["rx"] = m_rx; o["ry"] = m_ry; o["rz"] = m_rz;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void PointCloudTransformTool::LoadParamsFromJson(const std::string& json)
{
    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_tx = o["tx"].toDouble(m_tx); m_ty = o["ty"].toDouble(m_ty); m_tz = o["tz"].toDouble(m_tz);
    m_rx = o["rx"].toDouble(m_rx); m_ry = o["ry"].toDouble(m_ry); m_rz = o["rz"].toDouble(m_rz);
}

VF_REGISTER_TOOL_ICON(PointCloudTransformTool, "PointCloudTransformTool", "点云变换", "3D", "cloud-transform");
