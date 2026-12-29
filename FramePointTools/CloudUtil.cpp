#include "CloudUtil.h"

#include <cmath>

#include <Eigen/Core>
#include <Eigen/Eigenvalues>

#include <pcl/sample_consensus/method_types.h>
#include <pcl/sample_consensus/model_types.h>
#include <pcl/segmentation/sac_segmentation.h>

namespace cloudutil
{

PclCloud::Ptr toPcl(const FPointCloudPtr& src)
{
    PclCloud::Ptr out(new PclCloud);
    if (!src || src->empty())
        return out;

    const size_t n = src->size();
    out->width = static_cast<uint32_t>(n);
    out->height = 1;
    out->is_dense = true;
    out->points.resize(n);
    for (size_t i = 0; i < n; ++i)
    {
        pcl::PointXYZ& p = out->points[i];
        p.x = src->x(i);
        p.y = src->y(i);
        p.z = src->z(i);
    }
    return out;
}

FPointCloudPtr fromPcl(const PclCloud& src)
{
    auto out = std::make_shared<FPointCloud>();
    out->xyz.reserve(src.size() * 3);
    for (const pcl::PointXYZ& p : src.points)
    {
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
            continue;
        out->xyz.push_back(p.x);
        out->xyz.push_back(p.y);
        out->xyz.push_back(p.z);
    }
    return out;
}

bool fetchCloud(const NodeData& data, FPointCloudPtr* out)
{
    if (!out)
        return false;
    const auto* ptr = std::any_cast<FPointCloudPtr>(&data);
    if (!ptr || !*ptr || (*ptr)->empty())
        return false;
    *out = *ptr;
    return true;
}

std::string trimError(const std::string& s)
{
    std::string r;
    r.reserve(s.size());
    for (char c : s)
    {
        if (c == '\n' || c == '\r')
            r.push_back(' ');
        else
            r.push_back(c);
    }
    // 压掉连续空格并裁剪两端
    std::string out;
    bool space = false;
    for (char c : r)
    {
        if (c == ' ')
        {
            space = true;
            continue;
        }
        if (space && !out.empty())
            out.push_back(' ');
        space = false;
        out.push_back(c);
    }
    return out;
}

PlaneFit fitPlaneLS(const PclCloud& src)
{
    PlaneFit out;
    const size_t n = src.size();
    if (n < 3)
        return out;

    Eigen::Vector3d mean(0, 0, 0);
    for (const auto& p : src.points)
        mean += Eigen::Vector3d(p.x, p.y, p.z);
    mean /= static_cast<double>(n);

    Eigen::Matrix3d cov = Eigen::Matrix3d::Zero();
    for (const auto& p : src.points)
    {
        const Eigen::Vector3d d = Eigen::Vector3d(p.x, p.y, p.z) - mean;
        cov += d * d.transpose();
    }
    cov /= static_cast<double>(n);

    Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d> solver(cov);
    if (solver.info() != Eigen::Success)
        return out;

    // 特征值升序：最小特征值对应法向，最大特征值对应直线拟合方向
    const Eigen::Vector3d normal = solver.eigenvectors().col(0).normalized();

    double sum2 = 0.0, maxAbs = 0.0;
    for (const auto& p : src.points)
    {
        const double d = std::abs((Eigen::Vector3d(p.x, p.y, p.z) - mean).dot(normal));
        sum2 += d * d;
        if (d > maxAbs)
            maxAbs = d;
    }

    out.centroid[0] = mean.x(); out.centroid[1] = mean.y(); out.centroid[2] = mean.z();
    out.normal[0] = normal.x(); out.normal[1] = normal.y(); out.normal[2] = normal.z();
    out.rms = std::sqrt(sum2 / static_cast<double>(n));
    out.maxDist = maxAbs;
    out.valid = true;
    return out;
}

void boundsOf(const PclCloud& src, double mn[3], double mx[3])
{
    for (int k = 0; k < 3; ++k)
    {
        mn[k] = 1e300;
        mx[k] = -1e300;
    }
    for (const auto& p : src.points)
    {
        const double v[3] = { p.x, p.y, p.z };
        for (int k = 0; k < 3; ++k)
        {
            if (v[k] < mn[k]) mn[k] = v[k];
            if (v[k] > mx[k]) mx[k] = v[k];
        }
    }
}

PlaneModel fitPlaneRansac(const PclCloud& src, double distThreshold, int maxIter)
{
    PlaneModel out;
    if (src.size() < 3 || !(distThreshold > 0.0) || maxIter < 1)
        return out;
    try
    {
        PclCloud::Ptr in(new PclCloud(src));
        pcl::ModelCoefficients::Ptr coeffs(new pcl::ModelCoefficients);
        pcl::PointIndices::Ptr inliers(new pcl::PointIndices);
        pcl::SACSegmentation<pcl::PointXYZ> seg;
        seg.setOptimizeCoefficients(true);
        seg.setModelType(pcl::SACMODEL_PLANE);
        seg.setMethodType(pcl::SAC_RANSAC);
        seg.setDistanceThreshold(static_cast<float>(distThreshold));
        seg.setMaxIterations(maxIter);
        seg.setInputCloud(in);
        seg.segment(*inliers, *coeffs);
        if (inliers->indices.empty() || coeffs->values.size() < 4)
            return out;
        double a = coeffs->values[0], b = coeffs->values[1], c = coeffs->values[2], d = coeffs->values[3];
        const double len = std::sqrt(a * a + b * b + c * c);
        if (!(len > 1e-12))
            return out;
        a /= len; b /= len; c /= len; d /= len;
        if (c < 0.0)
        {
            a = -a; b = -b; c = -c; d = -d;
        }
        out.a = a; out.b = b; out.c = c; out.d = d;
        out.valid = true;
        return out;
    }
    catch (...)
    {
        return out;
    }
}

void jetColor(double t, uint8_t& r, uint8_t& g, uint8_t& b)
{
    t = std::max(0.0, std::min(1.0, t));
    double rr = 0, gg = 0, bb = 0;
    if (t < 0.25) { bb = 1.0; gg = t / 0.25; }
    else if (t < 0.5) { bb = 1.0 - (t - 0.25) / 0.25; gg = 1.0; }
    else if (t < 0.75) { gg = 1.0; rr = (t - 0.5) / 0.25; }
    else { gg = 1.0 - (t - 0.75) / 0.25; rr = 1.0; }
    r = static_cast<uint8_t>(std::lround(rr * 255.0));
    g = static_cast<uint8_t>(std::lround(gg * 255.0));
    b = static_cast<uint8_t>(std::lround(bb * 255.0));
}

} // namespace cloudutil
