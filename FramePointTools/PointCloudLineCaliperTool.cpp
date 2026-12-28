#include "PointCloudLineCaliperTool.h"
#include "FJson.h"
#include "FrameToolPlugin.h"

#include <algorithm>
#include <cmath>

namespace {

// 3x3 对称矩阵的主特征向量（幂迭代，初值取最大对角元对应的轴）
void principalAxis(const double C[9], double d[3])
{
    int k = 0;
    if (C[4] > C[k * 4]) k = 1;
    if (C[8] > C[k * 4]) k = 2;
    d[0] = d[1] = d[2] = 0.0;
    d[k] = 1.0;
    for (int it = 0; it < 64; ++it)
    {
        double nx = C[0] * d[0] + C[1] * d[1] + C[2] * d[2];
        double ny = C[3] * d[0] + C[4] * d[1] + C[5] * d[2];
        double nz = C[6] * d[0] + C[7] * d[1] + C[8] * d[2];
        const double len = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (len < 1e-15)
            break;
        nx /= len; ny /= len; nz /= len;
        if (std::fabs(nx - d[0]) + std::fabs(ny - d[1]) + std::fabs(nz - d[2]) < 1e-12)
        {
            d[0] = nx; d[1] = ny; d[2] = nz;
            break;
        }
        d[0] = nx; d[1] = ny; d[2] = nz;
    }
    const double len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (len > 1e-12) { d[0] /= len; d[1] /= len; d[2] /= len; }
}

} // namespace

PointCloudLineCaliperTool::PointCloudLineCaliperTool()
    : m_graphic(std::make_unique<Frame3DGraphicLineCaliper>())
{
}

PointCloudLineCaliperTool::~PointCloudLineCaliperTool() = default;

Frame3DGraphicLineCaliper* PointCloudLineCaliperTool::caliper() const
{
    return static_cast<Frame3DGraphicLineCaliper*>(m_graphic.get());
}

Frame3DGraphicBase* PointCloudLineCaliperTool::get3DGraphicBase(int index) const
{
    return index == 0 ? m_graphic.get() : nullptr;
}

void PointCloudLineCaliperTool::set3DGraphicBase(int index, Frame3DGraphicBase* g)
{
    (void)index;
    if (!g)
        return;
    if (g->typeName() != "LineCaliper3D")
    {
        delete g;
        return;
    }
    m_graphic.reset(g);
}

void PointCloudLineCaliperTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal in;
    in.name = "Input";
    in.type = PinType::PointCloud;
    in.isInput = true;
    ports.push_back(in);

    FTerminal cnt;
    cnt.name = "EdgeCount";
    cnt.type = PinType::Int;
    cnt.isInput = false;
    ports.push_back(cnt);

    for (const char* name : { "DirX", "DirY", "DirZ" })
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Double;
        t.isInput = false;
        ports.push_back(t);
    }
}

ToolResult PointCloudLineCaliperTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudLineCaliperTool::execute(const std::map<std::string, NodeData>& in,
                                              std::map<std::string, NodeData>& out)
{
    out.clear();
    m_lastError.clear();
    m_edgeCount = 0;

    const auto it = in.find("Input");
    if (it == in.end())
    {
        m_lastError = "缺少输入点云";
        return ToolResult::ToolError;
    }
    const FPointCloudPtr* cp = std::any_cast<FPointCloudPtr>(&it->second);
    if (!cp || !*cp || (*cp)->empty())
    {
        m_lastError = "输入点云为空";
        return ToolResult::ToolError;
    }
    const FPointCloud& cloud = **cp;

    const Frame3DGraphicLineCaliper* cal = caliper();
    const double cx = cal->getNumber("centerX"), cy = cal->getNumber("centerY"), cz = cal->getNumber("centerZ");
    const double len = std::max(0.001, cal->getNumber("length"));
    const double dep = std::max(0.001, cal->getNumber("depth"));
    const double band = std::max(1e-5, cal->getNumber("band"));
    const int teeth = std::max(1, static_cast<int>(std::lround(cal->getNumber("teeth"))));
    const int polarity = static_cast<int>(std::lround(cal->getNumber("polarity")));
    double U[3], V[3], N[3];
    cal->frame(U, V, N);

    const double cell = len / teeth;
    std::vector<float> bestB(teeth, polarity == 1 ? 1e30f : -1e30f);
    std::vector<int> bestPt(teeth, -1);
    const size_t n = cloud.size();
    for (size_t i = 0; i < n; ++i)
    {
        const double rx = cloud.x(i) - cx, ry = cloud.y(i) - cy, rz = cloud.z(i) - cz;
        const double a = rx * U[0] + ry * U[1] + rz * U[2];
        const double b = rx * V[0] + ry * V[1] + rz * V[2];
        const double nn = rx * N[0] + ry * N[1] + rz * N[2];
        if (std::fabs(nn) > band || std::fabs(b) > dep * 0.5)
            continue;
        const int ti = static_cast<int>(std::floor((a + len * 0.5) / cell));
        if (ti < 0 || ti >= teeth)
            continue;
        const bool first = polarity == 1;
        if ((first && b < bestB[ti]) || (!first && b > bestB[ti]))
        {
            bestB[ti] = static_cast<float>(b);
            bestPt[ti] = static_cast<int>(i);
        }
    }

    std::vector<double> ep;
    std::vector<double> pts; // 有效边点 xyz
    for (int t = 0; t < teeth; ++t)
    {
        if (bestPt[t] >= 0)
        {
            const size_t i = static_cast<size_t>(bestPt[t]);
            ep.push_back(cloud.x(i));
            ep.push_back(cloud.y(i));
            ep.push_back(cloud.z(i));
            ep.push_back(1.0);
            pts.push_back(cloud.x(i));
            pts.push_back(cloud.y(i));
            pts.push_back(cloud.z(i));
        }
        else
        {
            ep.push_back(0.0);
            ep.push_back(0.0);
            ep.push_back(0.0);
            ep.push_back(0.0);
        }
    }

    std::vector<double> fitLine;
    double dir[3] = { U[0], U[1], U[2] };
    const int valid = static_cast<int>(pts.size() / 3);
    if (valid >= 2)
    {
        double mx = 0, my = 0, mz = 0;
        for (int i = 0; i < valid; ++i)
        {
            mx += pts[i * 3]; my += pts[i * 3 + 1]; mz += pts[i * 3 + 2];
        }
        mx /= valid; my /= valid; mz /= valid;
        double C[9] = { 0, 0, 0, 0, 0, 0, 0, 0, 0 };
        for (int i = 0; i < valid; ++i)
        {
            const double x = pts[i * 3] - mx, y = pts[i * 3 + 1] - my, z = pts[i * 3 + 2] - mz;
            C[0] += x * x; C[1] += x * y; C[2] += x * z;
            C[4] += y * y; C[5] += y * z; C[8] += z * z;
        }
        C[3] = C[1]; C[6] = C[2]; C[7] = C[5];
        principalAxis(C, dir);
        double tmin = 1e300, tmax = -1e300;
        for (int i = 0; i < valid; ++i)
        {
            const double t = (pts[i * 3] - mx) * dir[0] + (pts[i * 3 + 1] - my) * dir[1] + (pts[i * 3 + 2] - mz) * dir[2];
            tmin = std::min(tmin, t);
            tmax = std::max(tmax, t);
        }
        fitLine = { mx + dir[0] * tmin, my + dir[1] * tmin, mz + dir[2] * tmin,
                    mx + dir[0] * tmax, my + dir[1] * tmax, mz + dir[2] * tmax };
    }

    caliper()->setDoubles("edgePoints", ep);
    caliper()->setDoubles("fitLine", fitLine);
    caliper()->setNumber("edgeCount", static_cast<double>(valid));
    caliper()->setNumber("fitDirX", dir[0]);
    caliper()->setNumber("fitDirY", dir[1]);
    caliper()->setNumber("fitDirZ", dir[2]);
    m_edgeCount = valid;

    out["EdgeCount"] = valid;
    out["DirX"] = dir[0];
    out["DirY"] = dir[1];
    out["DirZ"] = dir[2];
    if (valid < 2)
        m_lastError = "有效边点不足（至少 2 个），请调整卡尺位置/厚差/深度";
    return ToolResult::ToolOk;
}

std::string PointCloudLineCaliperTool::SaveParamsToJson() const
{
    FJsonObject o;
    o["graphic"] = FString(m_graphic->toJson());
    return FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
}

void PointCloudLineCaliperTool::LoadParamsFromJson(const std::string& json)
{
    const FJsonObject o = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();
    if (o.contains("graphic"))
    {
        auto g = std::make_unique<Frame3DGraphicLineCaliper>();
        if (g->fromJson(o["graphic"].toString().toStdString()))
            m_graphic = std::move(g);
    }
}

VF_REGISTER_TOOL_ICON(PointCloudLineCaliperTool, "PointCloudLineCaliperTool", "3D 直线卡尺", "3D", "line-find");
