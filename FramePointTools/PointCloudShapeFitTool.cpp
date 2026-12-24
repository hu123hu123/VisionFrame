#include "PointCloudShapeFitTool.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <pcl/features/normal_3d.h>
#include <pcl/filters/extract_indices.h>
#include <pcl/sample_consensus/method_types.h>
#include <pcl/sample_consensus/model_types.h>
#include <pcl/search/kdtree.h>
#include <pcl/segmentation/sac_segmentation.h>

#include <Eigen/Core>
#include <Eigen/Eigenvalues>
#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <vector>

namespace
{
using PclXYZ = pcl::PointCloud<pcl::PointXYZ>;

// 2D 三点定圆：返回 false 表示三点共线/退化
bool circleFrom3(double ax, double ay, double bx, double by, double cx, double cy,
                 double& ox, double& oy, double& r)
{
    const double d = 2.0 * (ax * (by - cy) + bx * (cy - ay) + cx * (ay - by));
    if (std::abs(d) < 1e-14)
        return false;
    const double a2 = ax * ax + ay * ay;
    const double b2 = bx * bx + by * by;
    const double c2 = cx * cx + cy * cy;
    ox = (a2 * (by - cy) + b2 * (cy - ay) + c2 * (ay - by)) / d;
    oy = (a2 * (cx - bx) + b2 * (ax - cx) + c2 * (bx - ax)) / d;
    r = std::hypot(ax - ox, ay - oy);
    return std::isfinite(r);
}

// Kasa 代数最小二乘圆：x^2+y^2 = A x + B y + C → 圆心 (A/2,B/2)，半径 sqrt(C+(A^2+B^2)/4)
bool circleFitLS(const std::vector<double>& xs, const std::vector<double>& ys,
                 double& ox, double& oy, double& r)
{
    const size_t n = xs.size();
    if (n < 3)
        return false;
    Eigen::Matrix3d M = Eigen::Matrix3d::Zero();
    Eigen::Vector3d rhs = Eigen::Vector3d::Zero();
    for (size_t i = 0; i < n; ++i)
    {
        const double x = xs[i], y = ys[i];
        const double row[3] = { 2.0 * x, 2.0 * y, 1.0 };
        const double b = x * x + y * y;
        for (int r = 0; r < 3; ++r)
        {
            rhs[r] += row[r] * b;
            for (int c = 0; c < 3; ++c)
                M(r, c) += row[r] * row[c];
        }
    }
    const Eigen::Vector3d sol = M.colPivHouseholderQr().solve(rhs);
    ox = sol[0];
    oy = sol[1];
    const double q = sol[2] + ox * ox + oy * oy;
    if (!(q > 0.0))
        return false;
    r = std::sqrt(q);
    return std::isfinite(r);
}

// 圆拟合（3D）：先对点云拟合平面并投影 2D，RANSAC 三点定圆 + 内点最小二乘精修。
// PCL 1.14 的 SACMODEL_CIRCLE3D 在 SACSegmentation 下返回 0 内点（实测），故自行实现。
bool fitCircle(const PclXYZ& in, double threshold, int maxIter, double minR, double maxR,
               double center[3], double normal[3], double& radius,
               std::vector<int>& inliers, std::string& err)
{
    const cloudutil::PlaneFit pf = cloudutil::fitPlaneLS(in);
    if (!pf.valid)
    {
        err = "圆拟合需要至少 3 个点";
        return false;
    }
    Eigen::Vector3d n(pf.normal[0], pf.normal[1], pf.normal[2]);
    if (n.z() < 0.0)
        n = -n;
    Eigen::Vector3d u;
    if (std::abs(n.z()) < 0.9)
        u = n.cross(Eigen::Vector3d(0, 0, 1)).normalized();
    else
        u = n.cross(Eigen::Vector3d(0, 1, 0)).normalized();
    const Eigen::Vector3d v = n.cross(u).normalized();
    const Eigen::Vector3d c3(pf.centroid[0], pf.centroid[1], pf.centroid[2]);

    const size_t count = in.size();
    std::vector<double> xs(count), ys(count);
    for (size_t i = 0; i < count; ++i)
    {
        const Eigen::Vector3d d(in.points[i].x - c3.x(), in.points[i].y - c3.y(), in.points[i].z - c3.z());
        xs[i] = d.dot(u);
        ys[i] = d.dot(v);
    }

    std::mt19937 rng(20261224u);
    std::uniform_int_distribution<int> pick(0, static_cast<int>(count) - 1);
    int bestInl = 0;
    double bcx = 0, bcy = 0, br = 0;
    const int iters = std::max(100, std::min(maxIter, 20000));
    for (int it = 0; it < iters; ++it)
    {
        const int i0 = pick(rng), i1 = pick(rng), i2 = pick(rng);
        if (i0 == i1 || i1 == i2 || i0 == i2)
            continue;
        double ox = 0, oy = 0, r = 0;
        if (!circleFrom3(xs[i0], ys[i0], xs[i1], ys[i1], xs[i2], ys[i2], ox, oy, r))
            continue;
        if (maxR > 0.0 && (r > maxR || r < minR))
            continue;
        if (maxR <= 0.0 && minR > 0.0 && r < minR)
            continue;
        int cnt = 0;
        for (size_t i = 0; i < count; ++i)
        {
            if (std::abs(std::hypot(xs[i] - ox, ys[i] - oy) - r) <= threshold)
                ++cnt;
        }
        if (cnt > bestInl)
        {
            bestInl = cnt;
            bcx = ox; bcy = oy; br = r;
            if (bestInl > static_cast<int>(count * 0.95))
                break;
        }
    }
    if (bestInl < 3)
    {
        err = "未找到满足阈值的圆（阈值过大/过小或点云不是圆弧？）";
        return false;
    }

    // 用最优内点精修
    std::vector<double> ix, iy;
    std::vector<int> tmpInl;
    for (size_t i = 0; i < count; ++i)
    {
        if (std::abs(std::hypot(xs[i] - bcx, ys[i] - bcy) - br) <= threshold)
        {
            tmpInl.push_back(static_cast<int>(i));
            ix.push_back(xs[i]);
            iy.push_back(ys[i]);
        }
    }
    double rcx = bcx, rcy = bcy, rr = br;
    double lsx = 0, lsy = 0, lsr = 0;
    if (circleFitLS(ix, iy, lsx, lsy, lsr) && lsr > 0.0 &&
        (!(maxR > 0.0) || (lsr <= maxR && lsr >= minR)))
    {
        rcx = lsx; rcy = lsy; rr = lsr;
    }
    inliers.clear();
    for (size_t i = 0; i < count; ++i)
    {
        if (std::abs(std::hypot(xs[i] - rcx, ys[i] - rcy) - rr) <= threshold)
            inliers.push_back(static_cast<int>(i));
    }
    if (inliers.size() < 3)
    {
        err = "圆拟合内点不足 3 个";
        return false;
    }

    const Eigen::Vector3d c3f = c3 + u * rcx + v * rcy;
    center[0] = c3f.x(); center[1] = c3f.y(); center[2] = c3f.z();
    normal[0] = n.x(); normal[1] = n.y(); normal[2] = n.z();
    radius = rr;
    return true;
}

// 估计平均最近邻间距，用来定法线估计半径
double estimateSpacing(const PclXYZ::Ptr& in)
{
    if (!in || in->size() < 2)
        return 0.01;
    pcl::KdTreeFLANN<pcl::PointXYZ> kd;
    kd.setInputCloud(in);
    const size_t sampleN = std::min<size_t>(in->size(), 200);
    double sum = 0.0;
    int good = 0;
    std::vector<int> idx(2);
    std::vector<float> d2(2);
    const size_t step = std::max<size_t>(1, in->size() / sampleN);
    for (size_t i = 0; i < in->size() && good < static_cast<int>(sampleN); i += step)
    {
        if (kd.nearestKSearch((*in)[i], 2, idx, d2) == 2 && d2[1] > 0.0f)
        {
            sum += std::sqrt(static_cast<double>(d2[1]));
            ++good;
        }
    }
    return good > 0 ? sum / good : 0.01;
}
} // namespace

PointCloudShapeFitTool::PointCloudShapeFitTool() = default;
PointCloudShapeFitTool::~PointCloudShapeFitTool() = default;

void PointCloudShapeFitTool::GetTerminals(std::vector<FTerminal>& ports) const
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

    for (const char* name : { "CenterX", "CenterY", "CenterZ", "Radius",
                              "AxisX", "AxisY", "AxisZ" })
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Double;
        t.isInput = false;
        ports.push_back(t);
    }
    FTerminal cnt;
    cnt.name = "InlierCount";
    cnt.type = PinType::Int;
    cnt.isInput = false;
    ports.push_back(cnt);
    cloudutil::addColorImagePort(ports);
}

ToolResult PointCloudShapeFitTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudShapeFitTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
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
    if (!(m_threshold > 0.0))
    {
        m_lastError = "距离阈值必须大于 0";
        return ToolResult::ToolError;
    }
    if (m_maxRadius > 0.0 && m_maxRadius < m_minRadius)
    {
        m_lastError = "最大半径小于最小半径";
        return ToolResult::ToolError;
    }
    if (m_mode != Sphere && m_mode != Cylinder && m_mode != Circle)
    {
        m_lastError = "未知的拟合模型";
        return ToolResult::ToolError;
    }

    try
    {
        const auto pclIn = cloudutil::toPcl(src);
        double cx = 0, cy = 0, cz = 0, radius = 0;
        double ax = 0, ay = 0, az = 0;
        pcl::PointCloud<pcl::PointXYZ>::Ptr inlierCloud(new pcl::PointCloud<pcl::PointXYZ>);

        if (m_mode == Circle)
        {
            double center[3], normal[3];
            std::vector<int> inliers;
            std::string err;
            if (!fitCircle(*pclIn, m_threshold, m_maxIter, m_minRadius, m_maxRadius,
                           center, normal, radius, inliers, err))
            {
                m_lastError = err;
                return ToolResult::ToolError;
            }
            cx = center[0]; cy = center[1]; cz = center[2];
            ax = normal[0]; ay = normal[1]; az = normal[2];
            inlierCloud->points.reserve(inliers.size());
            for (int idx : inliers)
                inlierCloud->points.push_back(pclIn->points[idx]);
            inlierCloud->width = static_cast<uint32_t>(inlierCloud->points.size());
            inlierCloud->height = 1;
            inlierCloud->is_dense = true;
        }
        else
        {
            pcl::ModelCoefficients::Ptr coeffs(new pcl::ModelCoefficients);
            pcl::PointIndices::Ptr inliers(new pcl::PointIndices);

            if (m_mode == Sphere)
            {
                pcl::SACSegmentation<pcl::PointXYZ> seg;
                seg.setOptimizeCoefficients(true);
                seg.setModelType(pcl::SACMODEL_SPHERE);
                seg.setMethodType(pcl::SAC_RANSAC);
                seg.setDistanceThreshold(static_cast<float>(m_threshold));
                seg.setMaxIterations(m_maxIter);
                if (m_maxRadius > 0.0)
                    seg.setRadiusLimits(static_cast<float>(m_minRadius), static_cast<float>(m_maxRadius));
                seg.setInputCloud(pclIn);
                seg.segment(*inliers, *coeffs);
                if (inliers->indices.empty() || coeffs->values.size() < 4)
                {
                    m_lastError = "未拟合到球（阈值过大/过小或模型不匹配？）";
                    return ToolResult::ToolError;
                }
                cx = coeffs->values[0]; cy = coeffs->values[1]; cz = coeffs->values[2];
                radius = coeffs->values[3];
                ax = 0; ay = 0; az = 1;
            }
            else // Cylinder：必须走带法线的 SACSegmentationFromNormals
            {
                pcl::PointCloud<pcl::Normal>::Ptr normals(new pcl::PointCloud<pcl::Normal>);
                pcl::search::KdTree<pcl::PointXYZ>::Ptr tree(new pcl::search::KdTree<pcl::PointXYZ>);
                const double spacing = estimateSpacing(pclIn);
                const double normalRadius = std::clamp(spacing * 4.0, 1e-4, 0.25);
                pcl::NormalEstimation<pcl::PointXYZ, pcl::Normal> ne;
                ne.setInputCloud(pclIn);
                ne.setSearchMethod(tree);
                ne.setRadiusSearch(normalRadius);
                ne.compute(*normals);

                pcl::SACSegmentationFromNormals<pcl::PointXYZ, pcl::Normal> seg;
                seg.setOptimizeCoefficients(true);
                seg.setModelType(pcl::SACMODEL_CYLINDER);
                seg.setMethodType(pcl::SAC_RANSAC);
                seg.setNormalDistanceWeight(0.1);
                seg.setDistanceThreshold(static_cast<float>(m_threshold));
                seg.setMaxIterations(m_maxIter);
                if (m_maxRadius > 0.0)
                    seg.setRadiusLimits(static_cast<float>(m_minRadius), static_cast<float>(m_maxRadius));
                seg.setInputCloud(pclIn);
                seg.setInputNormals(normals);
                seg.segment(*inliers, *coeffs);
                if (inliers->indices.empty() || coeffs->values.size() < 7)
                {
                    m_lastError = "未拟合到圆柱（阈值/半径范围不合适或点云不是圆柱面？）";
                    return ToolResult::ToolError;
                }
                // [point_on_axis.x/y/z, axis.x/y/z, radius]
                cx = coeffs->values[0]; cy = coeffs->values[1]; cz = coeffs->values[2];
                ax = coeffs->values[3]; ay = coeffs->values[4]; az = coeffs->values[5];
                radius = coeffs->values[6];
            }

            pcl::ExtractIndices<pcl::PointXYZ> ext;
            ext.setInputCloud(pclIn);
            ext.setIndices(inliers);
            ext.setNegative(false);
            ext.filter(*inlierCloud);
        }

        const FPointCloudPtr outCloud = cloudutil::fromPcl(*inlierCloud);
        out["Output"] = outCloud;
        out["ColorImage"] = cloudutil::renderColorImage(*outCloud);
        out["CenterX"] = cx; out["CenterY"] = cy; out["CenterZ"] = cz;
        out["Radius"] = radius;
        out["AxisX"] = ax; out["AxisY"] = ay; out["AxisZ"] = az;
        out["InlierCount"] = static_cast<int>(inlierCloud->size());
        return ToolResult::ToolOk;
    }
    catch (const std::exception& e)
    {
        m_lastError = std::string("几何体拟合失败：") + cloudutil::trimError(e.what());
        return ToolResult::ToolError;
    }
}

void PointCloudShapeFitTool::LoadParam(std::string) {}
void PointCloudShapeFitTool::SaveParam(std::string) {}

std::string PointCloudShapeFitTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["mode"] = m_mode;
    o["distanceThreshold"] = m_threshold;
    o["maxIterations"] = m_maxIter;
    o["minRadius"] = m_minRadius;
    o["maxRadius"] = m_maxRadius;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void PointCloudShapeFitTool::LoadParamsFromJson(const std::string& json)
{
    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_mode = o["mode"].toInt(m_mode);
    m_threshold = o["distanceThreshold"].toDouble(m_threshold);
    m_maxIter = o["maxIterations"].toInt(m_maxIter);
    m_minRadius = o["minRadius"].toDouble(m_minRadius);
    m_maxRadius = o["maxRadius"].toDouble(m_maxRadius);
}

VF_REGISTER_TOOL_ICON(PointCloudShapeFitTool, "PointCloudShapeFitTool", "几何体拟合", "3D", "cloud-shape");
