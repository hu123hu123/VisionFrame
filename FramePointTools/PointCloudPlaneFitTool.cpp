#include "PointCloudPlaneFitTool.h"
#include "FJson.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
constexpr double kPi = 3.14159265358979323846;

double medianOf(std::vector<float>& zs)
{
    const size_t mid = zs.size() / 2;
    std::nth_element(zs.begin(), zs.begin() + static_cast<long>(mid), zs.end());
    double v = zs[mid];
    if (zs.size() % 2 == 0)
    {
        const double lo = *std::max_element(zs.begin(), zs.begin() + static_cast<long>(mid));
        v = 0.5 * (lo + v);
    }
    return v;
}
} // namespace

PointCloudPlaneFitTool::PointCloudPlaneFitTool()
    : m_regionRect(std::make_unique<Frame3DGraphicRect>())
    , m_resPlane(std::make_unique<Frame3DGraphicPlane>())
    , m_resLabel(std::make_unique<Frame3DGraphicLabel>())
{
    m_regionRect->setNumber("sideXLength", 0.1);
    m_regionRect->setNumber("sideYLength", 0.1);
    m_regionRect->color = 0xFF3399FF;
    m_resPlane->readOnly = true;
    m_resPlane->color = 0xFF33CC66;
    m_resPlane->visible = false;
    m_resLabel->readOnly = true;
    m_resLabel->color = 0xFF33CC66;
    m_resLabel->visible = false;
}

PointCloudPlaneFitTool::~PointCloudPlaneFitTool() = default;

void PointCloudPlaneFitTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal in;
    in.name = "InputImage";
    in.type = PinType::RangeImage;
    in.isInput = true;
    in.optional = false;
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

    // ---- 对齐 Result 的输出 ----
    FTerminal plane;
    plane.name = "Plane";
    plane.type = PinType::Plane;
    plane.isInput = false;
    ports.push_back(plane);

    FTerminal rms;
    rms.name = "ResidualsRMS";
    rms.type = PinType::Double;
    rms.isInput = false;
    ports.push_back(rms);

    FTerminal used;
    used.name = "NumberOfPointsUsedInEstimation";
    used.type = PinType::Int;
    used.isInput = false;
    ports.push_back(used);

    // Result.Plane 的成员（法向/偏移/倾斜/旋转），展开为终端便于接线；默认隐藏，按需在终端页显示
    for (const char* name : { "NormalX", "NormalY", "NormalZ", "PlaneOffset", "Tilt", "Rotation" })
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Double;
        t.isInput = false;
        t.visibleByDefault = false;
        ports.push_back(t);
    }
}

ToolResult PointCloudPlaneFitTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudPlaneFitTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_lastError.clear();
    m_hasResult = false;

    FPointCloudPtr src;
    std::string err;
    if (!cloudutil::inputCloudFromRange(in, &src, &err))
    {
        m_lastError = err;
        return ToolResult::ToolError;
    }
    if (m_fitMethod != FitPoints && m_fitMethod != FitArea)
    {
        m_lastError = "拟合方法无效（应为 0=Points / 1=Area）";
        return ToolResult::ToolError;
    }
    if (m_zLookup < SinglePixel || m_zLookup > Neighborhood)
    {
        m_lastError = "Z 查找方法无效（应为 0=SinglePixel / 1=NeighborhoodMedian / 2=Neighborhood）";
        return ToolResult::ToolError;
    }
    if (m_fitMethod == FitPoints && numPoints() < 3)
    {
        m_lastError = "采样点少于 3 个：FitMethod=Points 至少需要 3 个点";
        return ToolResult::ToolError;
    }

    const auto t0 = std::chrono::steady_clock::now();
    auto timedOut = [&]() {
        if (!m_timeoutEnabled)
            return false;
        const double elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        return elapsed > m_timeout;
    };

    try
    {
        const auto srcPcl = cloudutil::toPcl(src);
        if (srcPcl->size() < 3)
        {
            m_lastError = "点云点数不足（至少 3 点才能拟合平面）";
            return ToolResult::ToolError;
        }

        // ---- 1) 准备拟合点集 ----
        cloudutil::PclCloud::Ptr fitCloud(new cloudutil::PclCloud);
        if (m_fitMethod == FitPoints)
        {
            const double spacing = cloudutil::estimateSpacing(*srcPcl) > 0.0 ? cloudutil::estimateSpacing(*srcPcl) : 0.001;
            const int nbX = std::max(1, m_nbX);
            const int nbY = std::max(1, m_nbY);
            const double hx = nbX * spacing * 0.5;
            const double hy = nbY * spacing * 0.5;
            for (int i = 0; i < numPoints(); ++i)
            {
                if (timedOut())
                {
                    m_lastError = "执行超时（Timeout）";
                    return ToolResult::ToolError;
                }
                const double sx = getPointX(i);
                const double sy = getPointY(i);
                const auto& raw = m_points[static_cast<size_t>(i)];
                if (m_zLookup == SinglePixel)
                {
                    // 单像素：取 XY 最近点；超过 1.5 像素间距视为像素缺失（该点不参与拟合）
                    double bestD2 = 1e300;
                    float bestZ = 0.f;
                    for (const auto& p : srcPcl->points)
                    {
                        const double dx = p.x - sx, dy = p.y - sy;
                        const double d2 = dx * dx + dy * dy;
                        if (d2 < bestD2)
                        {
                            bestD2 = d2;
                            bestZ = p.z;
                        }
                    }
                    if (bestD2 > (1.5 * spacing) * (1.5 * spacing))
                        continue;
                    pcl::PointXYZ q;
                    q.x = static_cast<float>(sx);
                    q.y = static_cast<float>(sy);
                    q.z = bestZ;
                    fitCloud->points.push_back(q);
                    raw->setNumber("centerZ", bestZ);
                }
                else if (m_zLookup == NeighborhoodMedian)
                {
                    std::vector<float> zs;
                    for (const auto& p : srcPcl->points)
                    {
                        if (std::fabs(p.x - sx) <= hx && std::fabs(p.y - sy) <= hy)
                            zs.push_back(p.z);
                    }
                    if (zs.empty())
                        continue;
                    const double z = medianOf(zs);
                    pcl::PointXYZ q;
                    q.x = static_cast<float>(sx);
                    q.y = static_cast<float>(sy);
                    q.z = static_cast<float>(z);
                    fitCloud->points.push_back(q);
                    raw->setNumber("centerZ", z);
                }
                else // Neighborhood：邻域内全部像素的高度值用于平面拟合
                {
                    bool any = false;
                    double nearD2 = 1e300;
                    float nearZ = 0.f;
                    for (const auto& p : srcPcl->points)
                    {
                        const double dx = p.x - sx, dy = p.y - sy;
                        if (std::fabs(dx) > hx || std::fabs(dy) > hy)
                            continue;
                        fitCloud->points.push_back(p);
                        any = true;
                        const double d2 = dx * dx + dy * dy;
                        if (d2 < nearD2) { nearD2 = d2; nearZ = p.z; }
                    }
                    if (!any)
                        continue;
                    raw->setNumber("centerZ", nearZ);
                }
            }
            if (fitCloud->points.size() < 3)
            {
                m_lastError = "参与拟合的点不足 3 个（采样点落在缺失区域或点云点数不足）";
                return ToolResult::ToolError;
            }
            fitCloud->width = static_cast<uint32_t>(fitCloud->points.size());
            fitCloud->height = 1;
            fitCloud->is_dense = true;
        }
        else // FitArea
        {
            if (m_regionShape == RectangleAffine)
            {
                const double cx = regionCenterX(), cy = regionCenterY();
                const double sx = regionSideX(), sy = regionSideY();
                const double rot = regionRotationDeg();
                if (!(sx > 0.0) || !(sy > 0.0))
                {
                    m_lastError = "区域矩形尺寸无效（边长必须大于 0）";
                    return ToolResult::ToolError;
                }
                for (const auto& p : srcPcl->points)
                {
                    if (cloudutil::inRectXY(p.x, p.y, cx, cy, sx, sy, rot))
                        fitCloud->points.push_back(p);
                }
            }
            else
            {
                *fitCloud = *srcPcl;
            }
            if (timedOut())
            {
                m_lastError = "执行超时（Timeout）";
                return ToolResult::ToolError;
            }
            if (fitCloud->points.size() < 3)
            {
                m_lastError = "区域内有效点不足 3 个（请检查区域位置/尺寸）";
                return ToolResult::ToolError;
            }
            fitCloud->width = static_cast<uint32_t>(fitCloud->points.size());
            fitCloud->height = 1;
            fitCloud->is_dense = true;
        }

        // ---- 2) 拟合：AllPoints = 最小二乘；AdaptiveRANSAC = RANSAC + 内点重拟合 ----
        cloudutil::PlaneFit fit;
        int usedPoints = static_cast<int>(fitCloud->size());
        // VP 说明：WorstCaseProportionOutliers 默认 0 时即使选了 AdaptiveRANSAC 也按 AllPoints 拟合
        const bool useRansac = (m_robustTechnique == AdaptiveRANSAC && m_worstCaseOutliers > 0.0);
        if (useRansac)
        {
            if (!(m_distanceThreshold > 0.0))
            {
                m_lastError = "DistanceThreshold 必须大于 0";
                return ToolResult::ToolError;
            }
            if (m_worstCaseOutliers >= 1.0)
            {
                m_lastError = "WorstCaseProportionOutliers 必须小于 1";
                return ToolResult::ToolError;
            }
            const double p = std::min(0.999999, std::max(0.001, m_assurance));
            const double w = 1.0 - m_worstCaseOutliers;
            int maxIter = 20000;
            if (w > 0.0 && w < 1.0)
            {
                const double sampleProb = w * w * w;
                const double denom = std::log(1.0 - sampleProb);
                if (denom < 0.0)
                {
                    const double need = std::log(1.0 - p) / denom;
                    maxIter = std::max(1, std::min(20000, static_cast<int>(std::ceil(need))));
                }
            }
            const cloudutil::PlaneModel model = cloudutil::fitPlaneRansac(*fitCloud, m_distanceThreshold, maxIter, p);
            if (!model.valid)
            {
                m_lastError = "AdaptiveRANSAC 平面拟合失败（点云不足、内点阈值过小或退化）";
                return ToolResult::ToolError;
            }
            if (timedOut())
            {
                m_lastError = "执行超时（Timeout）";
                return ToolResult::ToolError;
            }
            std::vector<int> inliers;
            const size_t n = fitCloud->size();
            for (size_t i = 0; i < n; ++i)
            {
                const auto& q = fitCloud->points[i];
                if (std::abs(model.a * q.x + model.b * q.y + model.c * q.z + model.d) <= m_distanceThreshold)
                    inliers.push_back(static_cast<int>(i));
            }
            if (inliers.size() < 3)
            {
                m_lastError = "RANSAC 内点不足 3 个，无法重拟合平面（可增大 DistanceThreshold）";
                return ToolResult::ToolError;
            }
            fit = cloudutil::fitPlaneSubsetLS(*fitCloud, inliers);
            if (!fit.valid)
            {
                m_lastError = "内点平面重拟合失败";
                return ToolResult::ToolError;
            }
            // 用重拟合后的平面再筛一遍内点并重拟合，结果更稳定
            const FPlane3D pf = cloudutil::planeFromFit(fit);
            std::vector<int> inliers2;
            for (size_t i = 0; i < n; ++i)
            {
                const auto& q = fitCloud->points[i];
                if (std::abs(pf.signedDistance(q.x, q.y, q.z)) <= m_distanceThreshold)
                    inliers2.push_back(static_cast<int>(i));
            }
            if (inliers2.size() >= 3)
            {
                const cloudutil::PlaneFit fit2 = cloudutil::fitPlaneSubsetLS(*fitCloud, inliers2);
                if (fit2.valid)
                {
                    fit = fit2;
                    inliers.swap(inliers2);
                }
            }
            usedPoints = static_cast<int>(inliers.size());
        }
        else
        {
            fit = cloudutil::fitPlaneLS(*fitCloud);
        }
        if (!fit.valid)
        {
            m_lastError = "平面拟合失败（点云退化或点数不足）";
            return ToolResult::ToolError;
        }

        // 残差 RMS 阈值（超过则 VP 抛异常，这里返回错误）
        if (std::isfinite(m_residualsThreshold) && m_residualsThreshold < 1e299 && fit.rms > m_residualsThreshold)
        {
            char buf[200];
            std::snprintf(buf, sizeof(buf), "拟合残差 RMS %.6f m 超过阈值 %.6f m", fit.rms, m_residualsThreshold);
            m_lastError = buf;
            return ToolResult::ToolError;
        }

        // ---- 3) 平面方向（PlaneDirection：法向 +Z / -Z）----
        FPlane3D plane = cloudutil::planeFromFit(fit);
        const bool wantPositive = (m_planeDirection == PositivePixelSpaceZ);
        if ((wantPositive && plane.nz < 0.0) || (!wantPositive && plane.nz > 0.0))
        {
            plane.nx = -plane.nx;
            plane.ny = -plane.ny;
            plane.nz = -plane.nz;
            plane.offset = -plane.offset;
        }

        out["Plane"] = cloudutil::makePlanePtr(plane);
        out["ResidualsRMS"] = fit.rms;
        out["NumberOfPointsUsedInEstimation"] = usedPoints;
        out["NormalX"] = plane.nx;
        out["NormalY"] = plane.ny;
        out["NormalZ"] = plane.nz;
        out["PlaneOffset"] = plane.offset;
        out["Tilt"] = plane.tilt();
        out["Rotation"] = plane.rotation();

        // ---- 4) 只读结果图形：平面 + 标签 ----
        m_resPlane->setNumber("nx", plane.nx);
        m_resPlane->setNumber("ny", plane.ny);
        m_resPlane->setNumber("nz", plane.nz);
        m_resPlane->setNumber("d", -plane.offset);   // 视图约定 n·p = d
        m_resPlane->visible = true;
        m_resPlane->readOnly = true;
        m_resLabel->setNumber("centerX", fit.centroid[0]);
        m_resLabel->setNumber("centerY", fit.centroid[1]);
        m_resLabel->setNumber("centerZ", fit.centroid[2] + 0.005);
        char buf[160];
        std::snprintf(buf, sizeof(buf), "ResidualsRMS=%.5f m  点数=%d", fit.rms, usedPoints);
        m_resLabel->setString("text", buf);
        m_resLabel->visible = true;
        m_resLabel->readOnly = true;
        m_hasResult = true;
        return ToolResult::ToolOk;
    }
    catch (const std::exception& e)
    {
        m_lastError = std::string("平面拟合失败：") + cloudutil::trimError(e.what());
        return ToolResult::ToolError;
    }
}

void PointCloudPlaneFitTool::LoadParam(std::string) {}
void PointCloudPlaneFitTool::SaveParam(std::string) {}

std::string PointCloudPlaneFitTool::SaveParamsToJson() const
{
    FJsonObject o;
    o["fitMethod"] = m_fitMethod;
    o["zLookupMethod"] = m_zLookup;
    o["neighborhoodSizeXInPixels"] = m_nbX;
    o["neighborhoodSizeYInPixels"] = m_nbY;
    o["planeDirection"] = m_planeDirection;
    o["robustFitTechnique"] = m_robustTechnique;
    o["distanceThreshold"] = m_distanceThreshold;
    o["assurance"] = m_assurance;
    o["worstCaseProportionOutliers"] = m_worstCaseOutliers;
    o["worstCaseProportionOutliersMode"] = m_worstCaseOutliersMode;
    o["residualsRMSThreshold"] = m_residualsThreshold;
    o["timeout"] = m_timeout;
    o["timeoutEnabled"] = m_timeoutEnabled;
    o["regionShape"] = m_regionShape;
    o["regionMode"] = m_regionMode;
    o["regionCenterX"] = regionCenterX();
    o["regionCenterY"] = regionCenterY();
    o["regionSideXLength"] = regionSideX();
    o["regionSideYLength"] = regionSideY();
    o["regionRotation"] = regionRotation();   // 弧度，对齐 CogRectangleAffine.Rotation
    o["inputImageMask"] = m_imageMask;
    o["inputImageMaskOffsetX"] = m_imageMaskOffsetX;
    o["inputImageMaskOffsetY"] = m_imageMaskOffsetY;

    std::vector<FJsonValue> pts;
    pts.reserve(m_points.size());
    for (const auto& m : m_points)
    {
        std::vector<FJsonValue> xy;
        xy.push_back(FJsonValue(m->getNumber("centerX")));
        xy.push_back(FJsonValue(m->getNumber("centerY")));
        pts.push_back(FJsonValue(xy));
    }
    o["samplePoints"] = FJsonValue(pts);
    return FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
}

void PointCloudPlaneFitTool::LoadParamsFromJson(const std::string& json)
{
    const FJsonObject o = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();
    m_fitMethod = o["fitMethod"].toInt(m_fitMethod);
    m_zLookup = o["zLookupMethod"].toInt(m_zLookup);
    m_nbX = std::max(1, o["neighborhoodSizeXInPixels"].toInt(m_nbX));
    m_nbY = std::max(1, o["neighborhoodSizeYInPixels"].toInt(m_nbY));
    m_planeDirection = o["planeDirection"].toInt(m_planeDirection);
    m_robustTechnique = o["robustFitTechnique"].toInt(m_robustTechnique);
    m_distanceThreshold = o["distanceThreshold"].toDouble(m_distanceThreshold);
    m_assurance = o["assurance"].toDouble(m_assurance);
    m_worstCaseOutliers = o["worstCaseProportionOutliers"].toDouble(m_worstCaseOutliers);
    m_worstCaseOutliersMode = o["worstCaseProportionOutliersMode"].toInt(m_worstCaseOutliersMode);
    m_residualsThreshold = o["residualsRMSThreshold"].toDouble(m_residualsThreshold);
    m_timeout = std::max(0.0, o["timeout"].toDouble(m_timeout));
    m_timeoutEnabled = o["timeoutEnabled"].toBool(m_timeoutEnabled);
    m_regionShape = o["regionShape"].toInt(m_regionShape);
    m_regionMode = o["regionMode"].toInt(m_regionMode);
    setRegionCenterX(o["regionCenterX"].toDouble(regionCenterX()));
    setRegionCenterY(o["regionCenterY"].toDouble(regionCenterY()));
    setRegionSideX(o["regionSideXLength"].toDouble(regionSideX()));
    setRegionSideY(o["regionSideYLength"].toDouble(regionSideY()));
    setRegionRotation(o["regionRotation"].toDouble(regionRotation()));
    m_imageMask = o["inputImageMask"].toString().toStdString();
    m_imageMaskOffsetX = o["inputImageMaskOffsetX"].toInt(m_imageMaskOffsetX);
    m_imageMaskOffsetY = o["inputImageMaskOffsetY"].toInt(m_imageMaskOffsetY);

    const FJsonValue ptsVal = o["samplePoints"];
    if (ptsVal.isArray())
    {
        m_points.clear();
        for (const FJsonValue& v : ptsVal.rawArray())
        {
            const auto& xy = v.rawArray();
            if (xy.size() < 2)
                continue;
            addPoint(xy[0].toDouble(0.0), xy[1].toDouble(0.0));
        }
    }
}

VF_REGISTER_TOOL_ICON(PointCloudPlaneFitTool, "PointCloudPlaneFitTool", "平面拟合", "3D", "cloud-plane-fit");
