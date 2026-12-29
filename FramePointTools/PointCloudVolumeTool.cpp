#include "PointCloudVolumeTool.h"
#include "FJson.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

PointCloudVolumeTool::PointCloudVolumeTool()
    : m_regionRect(std::make_unique<Frame3DGraphicRect>())
{
    m_regionRect->setNumber("sideXLength", 0.1);
    m_regionRect->setNumber("sideYLength", 0.1);
    m_regionRect->color = 0xFF3399FF;
}

PointCloudVolumeTool::~PointCloudVolumeTool() = default;

void PointCloudVolumeTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal in;
    in.name = "Input";
    in.type = PinType::PointCloud;
    in.isInput = true;
    ports.push_back(in);

    FTerminal bp;
    bp.name = "BasePlane";
    bp.type = PinType::Plane;
    bp.isInput = true;
    bp.optional = false;
    ports.push_back(bp);

    // 按高度着色的已用点预览（点云等效于 VP LastRun 诊断图）
    FTerminal out;
    out.name = "Output";
    out.type = PinType::PointCloud;
    out.isInput = false;
    ports.push_back(out);

    FTerminal vol;
    vol.name = "Volume";
    vol.type = PinType::Double;
    vol.isInput = false;
    ports.push_back(vol);

    for (const char* name : { "NumRegionBoundingBoxPixels", "NumCarePixels",
                              "NumVisibleCarePixels", "NumUsedPixels" })
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Int;
        t.isInput = false;
        ports.push_back(t);
    }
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
    FPlane3D basePlane;
    const auto ip = in.find("BasePlane");
    if (ip == in.end() || !cloudutil::fetchPlane(ip->second, &basePlane))
    {
        m_lastError = "缺少基准平面 BasePlane（请连接平面估计工具的 Plane 输出）";
        return ToolResult::ToolError;
    }
    if (m_planeSide != IncreasingPlaneNormal && m_planeSide != DecreasingPlaneNormal)
    {
        m_lastError = "基准面方向无效（应为 1=IncreasingPlaneNormal / 2=DecreasingPlaneNormal）";
        return ToolResult::ToolError;
    }

    try
    {
        const auto srcPcl = cloudutil::toPcl(src);
        const double spacing = cloudutil::estimateSpacing(*srcPcl) > 0.0 ? cloudutil::estimateSpacing(*srcPcl) : 0.001;
        const double cellArea = spacing * spacing;

        struct UsedPoint { double x, y, z, h; };
        std::vector<UsedPoint> usedPts;
        usedPts.reserve(src->size());

        int careCount = 0, visibleCare = 0;
        double volume = 0.0;
        double minH = 1e300, maxH = -1e300;
        double uxmin = 1e300, uxmax = -1e300, uymin = 1e300, uymax = -1e300;
        const size_t n = src->size();
        for (size_t i = 0; i < n; ++i)
        {
            const double x = src->x(i), y = src->y(i), z = src->z(i);
            if (m_regionShape == RectangleAffine
                && !cloudutil::inRectXY(x, y, regionCenterX(), regionCenterY(),
                                        regionSideX(), regionSideY(), regionRotationDeg()))
                continue;
            ++careCount;
            if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
                continue;
            ++visibleCare;
            const double d = basePlane.signedDistance(x, y, z);
            const double h = (m_planeSide == DecreasingPlaneNormal) ? -d : d;
            if (!(h >= m_minHeight) || !(h > 0.0))
                continue;
            volume += h * cellArea;
            usedPts.push_back({ x, y, z, h });
            minH = std::min(minH, h);
            maxH = std::max(maxH, h);
            uxmin = std::min(uxmin, x); uxmax = std::max(uxmax, x);
            uymin = std::min(uymin, y); uymax = std::max(uymax, y);
        }
        const int numUsed = static_cast<int>(usedPts.size());

        // ---- 像素计数 ----
        double rxmin = uxmin, rxmax = uxmax, rymin = uymin, rymax = uymax;
        if (numUsed == 0)
        {
            rxmin = rymin = 1e300;
            rxmax = rymax = -1e300;
            for (size_t i = 0; i < n; ++i)
            {
                const double x = src->x(i), y = src->y(i);
                if (!std::isfinite(x) || !std::isfinite(y))
                    continue;
                rxmin = std::min(rxmin, x); rxmax = std::max(rxmax, x);
                rymin = std::min(rymin, y); rymax = std::max(rymax, y);
            }
            minH = maxH = 0.0;
        }
        if (m_regionShape == RectangleAffine)
        {
            double c[8];
            cloudutil::rectXYCorners(regionCenterX(), regionCenterY(), regionSideX(), regionSideY(),
                                     regionRotationDeg(), c);
            rxmin = rymin = 1e300;
            rxmax = rymax = -1e300;
            for (int k = 0; k < 4; ++k)
            {
                rxmin = std::min(rxmin, c[k * 2]); rxmax = std::max(rxmax, c[k * 2]);
                rymin = std::min(rymin, c[k * 2 + 1]); rymax = std::max(rymax, c[k * 2 + 1]);
            }
        }
        long long regionBoxPixels = static_cast<long long>(n);
        if (spacing > 0.0 && rxmax >= rxmin && rymax >= rymin)
        {
            const double nx = std::max(1.0, std::floor((rxmax - rxmin) / spacing + 1.0));
            const double ny = std::max(1.0, std::floor((rymax - rymin) / spacing + 1.0));
            regionBoxPixels = static_cast<long long>(std::min(nx * ny, 2147483647.0));
        }

        // ---- 预览点云（已用点按高度着色） ----
        const double span = std::max(1e-12, maxH - minH);
        auto dst = std::make_shared<FPointCloud>();
        dst->reserve(usedPts.size());
        for (const UsedPoint& p : usedPts)
        {
            uint8_t r = 0, g = 0, b = 0;
            cloudutil::jetColor((p.h - minH) / span, r, g, b);
            const uint8_t col[3] = { r, g, b };
            dst->pushPoint(static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z), col);
        }

        out["Output"] = FPointCloudPtr(dst);
        out["Volume"] = volume;
        out["NumRegionBoundingBoxPixels"] = static_cast<int>(std::min<long long>(regionBoxPixels, 2147483647LL));
        out["NumCarePixels"] = careCount;
        out["NumVisibleCarePixels"] = visibleCare;
        out["NumUsedPixels"] = numUsed;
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
    FJsonObject o;
    o["planeSide"] = m_planeSide;
    o["regionMode"] = m_regionMode;
    o["regionShape"] = m_regionShape;
    o["regionCenterX"] = regionCenterX();
    o["regionCenterY"] = regionCenterY();
    o["regionSideXLength"] = regionSideX();
    o["regionSideYLength"] = regionSideY();
    o["regionRotation"] = regionRotation();
    o["minimumHeightThreshold"] = m_minHeight;
    o["computePixelCountsDiagImage"] = m_computeDiag;
    o["inputImageMask"] = m_imageMask;
    o["inputImageMaskOffsetX"] = m_imageMaskOffsetX;
    o["inputImageMaskOffsetY"] = m_imageMaskOffsetY;
    return FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
}

void PointCloudVolumeTool::LoadParamsFromJson(const std::string& json)
{
    const FJsonObject o = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();
    m_planeSide = o["planeSide"].toInt(m_planeSide);
    m_regionMode = o["regionMode"].toInt(m_regionMode);
    m_regionShape = o["regionShape"].toInt(m_regionShape);
    setRegionCenterX(o["regionCenterX"].toDouble(regionCenterX()));
    setRegionCenterY(o["regionCenterY"].toDouble(regionCenterY()));
    setRegionSideX(o["regionSideXLength"].toDouble(regionSideX()));
    setRegionSideY(o["regionSideYLength"].toDouble(regionSideY()));
    setRegionRotation(o["regionRotation"].toDouble(regionRotation()));
    m_minHeight = o["minimumHeightThreshold"].toDouble(m_minHeight);
    m_computeDiag = o["computePixelCountsDiagImage"].toBool(m_computeDiag);
    m_imageMask = o["inputImageMask"].toString().toStdString();
    m_imageMaskOffsetX = o["inputImageMaskOffsetX"].toInt(m_imageMaskOffsetX);
    m_imageMaskOffsetY = o["inputImageMaskOffsetY"].toInt(m_imageMaskOffsetY);
}

VF_REGISTER_TOOL_ICON(PointCloudVolumeTool, "PointCloudVolumeTool", "体积计算", "3D", "cloud-volume-calc");
