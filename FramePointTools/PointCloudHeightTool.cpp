#include "PointCloudHeightTool.h"
#include "FJson.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

namespace
{
inline double orientedHeight(const FPlane3D& plane, double x, double y, double z, int side)
{
    const double d = plane.signedDistance(x, y, z);
    return side == 2 ? -d : d;
}
} // namespace

PointCloudHeightTool::PointCloudHeightTool()
    : m_regionRect(std::make_unique<Frame3DGraphicRect>())
{
    m_regionRect->setNumber("sideXLength", 0.1);
    m_regionRect->setNumber("sideYLength", 0.1);
    m_regionRect->color = 0xFF3399FF;
}

PointCloudHeightTool::~PointCloudHeightTool() = default;

void PointCloudHeightTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal in;
    in.name = "InputImage";
    in.type = PinType::RangeImage;
    in.isInput = true;
    ports.push_back(in);

    // 双输入口径：点云可直连 InputCloud（不经栅格化，层叠点不丢）；有 InputImage 时以深度图为准
    FTerminal cl;
    cl.name = "InputCloud";
    cl.type = PinType::PointCloud;
    cl.isInput = true;
    cl.optional = true;
    ports.push_back(cl);

    // 可由上游数据替代的终端默认隐藏（契约 §8.4.5）：ColorImage 本批只做尺寸校验
    FTerminal color;
    color.name = "ColorImage";
    color.type = PinType::Image;
    color.isInput = true;
    color.optional = true;
    color.visibleByDefault = false;
    ports.push_back(color);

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

    // ---- 对齐 VP Result ----
    for (const char* name : { "Minimum", "Maximum", "Mean", "Median", "LowTail", "HighTail",
                              "MeanPlusStdDevMult", "StdDevMult",
                              "HistogramHeightFromBinOffset", "HistogramHeightFromBinScale" })
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Double;
        t.isInput = false;
        ports.push_back(t);
    }
    {
        FTerminal h;
        h.name = "Histogram";
        h.type = PinType::String;
        h.isInput = false;
        ports.push_back(h);
    }
    for (const char* name : { "NumRegionBoundingBoxPixels", "NumCarePixels",
                              "NumVisibleCarePixels", "UsedPixels" })
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Int;
        t.isInput = false;
        ports.push_back(t);
    }

    // Result：全部结果键的 JSON 文本（VP 口径），默认隐藏，追加在所有输出末尾
    FTerminal res;
    res.name = "Result";
    res.type = PinType::String;
    res.isInput = false;
    res.visibleByDefault = false;
    ports.push_back(res);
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
    std::string err;
    if (!cloudutil::inputCloudFromRange(in, &src, &err))
    {
        m_lastError = err;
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
    if (m_filterMode != IncludeValuesInRange && m_filterMode != ExcludeValuesInRange)
    {
        m_lastError = "高度范围过滤模式无效（应为 0=IncludeValuesInRange / 1=ExcludeValuesInRange）";
        return ToolResult::ToolError;
    }
    if (m_filterEnabled && m_filterLow > m_filterHigh)
    {
        m_lastError = "HeightRangeFilterLow 不能大于 HeightRangeFilterHigh";
        return ToolResult::ToolError;
    }

    try
    {
        const auto srcPcl = cloudutil::toPcl(src);
        const double spacing = cloudutil::estimateSpacing(*srcPcl) > 0.0 ? cloudutil::estimateSpacing(*srcPcl) : 0.001;

        // ---- 1) 区域筛选 + 高度统计 ----
        struct UsedPoint { double x, y, z, h; };
        std::vector<UsedPoint> usedPts;
        std::vector<double> used;
        usedPts.reserve(src->size());
        used.reserve(src->size());

        int careCount = 0, visibleCare = 0;
        double bxmin = 1e300, bxmax = -1e300, bymin = 1e300, bymax = -1e300;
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
            const double h = orientedHeight(basePlane, x, y, z, m_planeSide);
            bool pass = true;
            if (m_filterEnabled)
            {
                const bool inRange = (h >= m_filterLow && h <= m_filterHigh);
                pass = (m_filterMode == ExcludeValuesInRange) ? !inRange : inRange;
            }
            if (pass)
            {
                used.push_back(h);
                usedPts.push_back({ x, y, z, h });
                bxmin = std::min(bxmin, x); bxmax = std::max(bxmax, x);
                bymin = std::min(bymin, y); bymax = std::max(bymax, y);
            }
        }
        const int numUsed = static_cast<int>(used.size());
        if (numUsed == 0)
        {
            m_lastError = "没有可用的点（区域或高度范围过滤后为空）";
            return ToolResult::ToolError;
        }

        std::sort(used.begin(), used.end());
        const double minH = used.front();
        const double maxH = used.back();
        double sum = 0.0;
        for (double v : used) sum += v;
        const double meanH = sum / static_cast<double>(used.size());
        const double medianH = cloudutil::quantileSorted(used, 0.5);
        const double lf = std::min(1.0, std::max(0.0, m_lowTailFrac));
        const double hf = std::min(1.0, std::max(0.0, m_highTailFrac));
        const double lowTail = cloudutil::quantileSorted(used, lf);
        const double highTail = cloudutil::quantileSorted(used, 1.0 - hf);
        double var = 0.0;
        for (double v : used)
        {
            const double d = v - meanH;
            var += d * d;
        }
        const double stdDev = std::sqrt(var / static_cast<double>(used.size()));
        const double stdDevMultTerm = m_stdDevMult * stdDev;
        const double meanPlusStd = meanH + stdDevMultTerm;

        // ---- 2) 直方图（256 bin；binHeight = index*scale + offset）----
        std::vector<int> hist;
        double histOffset = 0.0, histScale = 0.0;
        if (m_includeHistogram)
        {
            const int kBins = 256;
            hist.assign(kBins, 0);
            histOffset = minH;
            histScale = (maxH > minH) ? (maxH - minH) / static_cast<double>(kBins) : 0.0;
            for (double v : used)
            {
                int idx = 0;
                if (histScale > 0.0)
                    idx = std::max(0, std::min(kBins - 1, static_cast<int>(std::floor((v - minH) / histScale))));
                ++hist[static_cast<size_t>(idx)];
            }
        }

        // ---- 3) 像素计数（PixelCounts；点云按 XY 间距估算像素网格）----
        double rxmin = bxmin, rxmax = bxmax, rymin = bymin, rymax = bymax;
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
        else
        {
            rxmin = rxmax = src->size() ? src->x(0) : 0.0;
            rymin = rymax = src->size() ? src->y(0) : 0.0;
            for (size_t i = 0; i < n; ++i)
            {
                const double x = src->x(i), y = src->y(i);
                if (!std::isfinite(x) || !std::isfinite(y))
                    continue;
                rxmin = std::min(rxmin, x); rxmax = std::max(rxmax, x);
                rymin = std::min(rymin, y); rymax = std::max(rymax, y);
            }
        }
        long long regionBoxPixels = static_cast<long long>(n);
        if (spacing > 0.0 && rxmax >= rxmin && rymax >= rymin)
        {
            const double nx = std::max(1.0, std::floor((rxmax - rxmin) / spacing + 1.0));
            const double ny = std::max(1.0, std::floor((rymax - rymin) / spacing + 1.0));
            regionBoxPixels = static_cast<long long>(std::min(nx * ny, 2147483647.0));
        }

        // ---- 4) 按高度着色的已用点预览 ----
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
        out["Minimum"] = minH;
        out["Maximum"] = maxH;
        out["Mean"] = meanH;
        out["Median"] = medianH;
        out["LowTail"] = lowTail;
        out["HighTail"] = highTail;
        out["MeanPlusStdDevMult"] = meanPlusStd;
        out["StdDevMult"] = stdDevMultTerm;
        std::string histStr;
        {
            std::string hs = "[";
            for (size_t i = 0; i < hist.size(); ++i)
            {
                if (i)
                    hs.push_back(',');
                hs += std::to_string(hist[i]);
            }
            hs.push_back(']');
            histStr = hist.empty() ? std::string() : hs;
        }
        out["Histogram"] = histStr;
        out["HistogramHeightFromBinOffset"] = histOffset;
        out["HistogramHeightFromBinScale"] = histScale;
        const int regionBoxInt = static_cast<int>(std::min<long long>(regionBoxPixels, 2147483647LL));
        out["NumRegionBoundingBoxPixels"] = regionBoxInt;
        out["NumCarePixels"] = careCount;
        out["NumVisibleCarePixels"] = visibleCare;
        out["UsedPixels"] = numUsed;

        // Result：VP 口径的「除 Output(点云) 与 Result 自身外全部输出终端名 → 值」JSON，值与该终端同源。
        // 键集合以 GetTerminals 为准（单一事实来源），增删输出终端时这里必须同步，否则记录键会漂移。
        FJsonObject ro;
        ro["Minimum"] = minH;
        ro["Maximum"] = maxH;
        ro["Mean"] = meanH;
        ro["Median"] = medianH;
        ro["LowTail"] = lowTail;
        ro["HighTail"] = highTail;
        ro["MeanPlusStdDevMult"] = meanPlusStd;
        ro["StdDevMult"] = stdDevMultTerm;
        ro["Histogram"] = FString::fromStdString(histStr);
        ro["HistogramHeightFromBinOffset"] = histOffset;
        ro["HistogramHeightFromBinScale"] = histScale;
        ro["NumRegionBoundingBoxPixels"] = regionBoxInt;
        ro["NumCarePixels"] = careCount;
        ro["NumVisibleCarePixels"] = visibleCare;
        ro["UsedPixels"] = numUsed;
        out["Result"] = FJsonDocument(ro).toJson(FJsonDocument::Compact).toStdString();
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
    FJsonObject o;
    o["planeSide"] = m_planeSide;
    o["regionMode"] = m_regionMode;
    o["regionShape"] = m_regionShape;
    o["regionCenterX"] = regionCenterX();
    o["regionCenterY"] = regionCenterY();
    o["regionSideXLength"] = regionSideX();
    o["regionSideYLength"] = regionSideY();
    o["regionRotation"] = regionRotation();
    o["heightRangeFilterEnabled"] = m_filterEnabled;
    o["heightRangeFilterLow"] = m_filterLow;
    o["heightRangeFilterHigh"] = m_filterHigh;
    o["heightRangeFilterMode"] = m_filterMode;
    o["lowTailFrac"] = m_lowTailFrac;
    o["highTailFrac"] = m_highTailFrac;
    o["stdDevMult"] = m_stdDevMult;
    o["includeHistogramInResult"] = m_includeHistogram;
    o["computePixelCountsDiagImage"] = m_computeDiag;
    o["inputImageMask"] = m_imageMask;
    o["inputImageMaskOffsetX"] = m_imageMaskOffsetX;
    o["inputImageMaskOffsetY"] = m_imageMaskOffsetY;
    return FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
}

void PointCloudHeightTool::LoadParamsFromJson(const std::string& json)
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
    m_filterEnabled = o["heightRangeFilterEnabled"].toBool(m_filterEnabled);
    m_filterLow = o["heightRangeFilterLow"].toDouble(m_filterLow);
    m_filterHigh = o["heightRangeFilterHigh"].toDouble(m_filterHigh);
    m_filterMode = o["heightRangeFilterMode"].toInt(m_filterMode);
    m_lowTailFrac = o["lowTailFrac"].toDouble(m_lowTailFrac);
    m_highTailFrac = o["highTailFrac"].toDouble(m_highTailFrac);
    m_stdDevMult = o["stdDevMult"].toDouble(m_stdDevMult);
    m_includeHistogram = o["includeHistogramInResult"].toBool(m_includeHistogram);
    m_computeDiag = o["computePixelCountsDiagImage"].toBool(m_computeDiag);
    m_imageMask = o["inputImageMask"].toString().toStdString();
    m_imageMaskOffsetX = o["inputImageMaskOffsetX"].toInt(m_imageMaskOffsetX);
    m_imageMaskOffsetY = o["inputImageMaskOffsetY"].toInt(m_imageMaskOffsetY);
}

VF_REGISTER_TOOL_ICON(PointCloudHeightTool, "PointCloudHeightTool", "高度计算", "3D", "cloud-height-calc");
