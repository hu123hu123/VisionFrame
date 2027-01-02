#include "CloudUtil.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <utility>
#include <vector>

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

bool fetchPlane(const NodeData& data, FPlane3D* out)
{
    if (!out)
        return false;
    const auto* ptr = std::any_cast<FPlane3DPtr>(&data);
    if (!ptr || !*ptr)
        return false;
    const FPlane3D& p = **ptr;
    if (!std::isfinite(p.nx) || !std::isfinite(p.ny) || !std::isfinite(p.nz) || !std::isfinite(p.offset))
        return false;
    *out = p;
    return true;
}

FPlane3DPtr makePlanePtr(const FPlane3D& p)
{
    FPlane3D n = p;
    n.normalize();
    return std::make_shared<const FPlane3D>(n);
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

bool fetchRange(const NodeData& data, FRangeImagePtr* out)
{
    if (!out)
        return false;
    const auto* ptr = std::any_cast<FRangeImagePtr>(&data);
    if (!ptr || !*ptr || (*ptr)->empty())
        return false;
    *out = *ptr;
    return true;
}

bool fetchImage(const NodeData& data, cv::Mat* out)
{
    if (!out)
        return false;
    const auto* ptr = std::any_cast<cv::Mat>(&data);
    if (!ptr || ptr->empty())
        return false;
    *out = *ptr;
    return true;
}

bool inputCloudFromRange(const std::map<std::string, NodeData>& in,
                         FPointCloudPtr* out, std::string* err)
{
    auto fail = [err](const std::string& msg) {
        if (err)
            *err = msg;
        return false;
    };
    if (err)
        err->clear();

    const auto ii = in.find("InputImage");
    const auto icloud = in.find("InputCloud");
    // 两路都连不猜优先级：静默择一会让用户以为在用点云、实际跑的是栅格化结果，直接报错更安全
    if (ii != in.end() && icloud != in.end())
        return fail("InputImage 与 InputCloud 同时连接，请只连接一路");

    FRangeImagePtr range;
    // InputImage 优先，且绝不回退到 InputCloud——否则深度图解析失败会被静默吞掉
    if (ii != in.end())
    {
        if (!fetchRange(ii->second, &range))
            return fail("输入终端 InputImage 没有深度图数据");

        // ColorImage 只在深度图路径校验同宽高（点云直连路径没有栅格尺寸可比）；
        // 键在但载荷为空/类型不符时按「未连接」放过——它只是附带校验，空图不该把主输入判死。
        cv::Mat color;
        const auto ic = in.find("ColorImage");
        if (ic != in.end() && fetchImage(ic->second, &color)
            && (color.cols != range->width || color.rows != range->height))
        {
            char buf[160];
            std::snprintf(buf, sizeof(buf), "ColorImage 与深度图尺寸不一致（%d×%d ≠ %d×%d）",
                          color.cols, color.rows, range->width, range->height);
            return fail(buf);
        }

        FPointCloudPtr cloud;
        std::string why;
        if (!range->toPointCloud(&cloud, &why))
            return fail("输入深度图无法换算为点云：" + why);
        if (!cloud || cloud->empty())
            return fail("输入深度图换算后点云为空");

        if (out)
            *out = cloud;
        return true;
    }

    if (icloud != in.end())
    {
        FPointCloudPtr cloud;
        if (!fetchCloud(icloud->second, &cloud))
            return fail("输入终端 InputCloud 没有点云数据");
        if (out)
            *out = cloud;
        return true;
    }

    return fail("缺少输入：InputImage（深度图）或 InputCloud（点云）均未连接");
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

PlaneFit fitPlaneSubsetLS(const PclCloud& src, const std::vector<int>& indices)
{
    PlaneFit out;
    if (indices.size() < 3 || src.empty())
        return out;

    Eigen::Vector3d mean(0, 0, 0);
    for (int idx : indices)
    {
        if (idx < 0 || static_cast<size_t>(idx) >= src.size())
            return out;
        const auto& p = src.points[static_cast<size_t>(idx)];
        mean += Eigen::Vector3d(p.x, p.y, p.z);
    }
    mean /= static_cast<double>(indices.size());

    Eigen::Matrix3d cov = Eigen::Matrix3d::Zero();
    for (int idx : indices)
    {
        const auto& p = src.points[static_cast<size_t>(idx)];
        const Eigen::Vector3d d = Eigen::Vector3d(p.x, p.y, p.z) - mean;
        cov += d * d.transpose();
    }
    cov /= static_cast<double>(indices.size());

    Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d> solver(cov);
    if (solver.info() != Eigen::Success)
        return out;
    Eigen::Vector3d normal = solver.eigenvectors().col(0).normalized();
    if (!std::isfinite(normal.x()) || !std::isfinite(normal.y()) || !std::isfinite(normal.z()))
        return out;

    double sum2 = 0.0, maxAbs = 0.0;
    for (int idx : indices)
    {
        const auto& p = src.points[static_cast<size_t>(idx)];
        const double d = std::abs((Eigen::Vector3d(p.x, p.y, p.z) - mean).dot(normal));
        sum2 += d * d;
        if (d > maxAbs)
            maxAbs = d;
    }

    out.centroid[0] = mean.x(); out.centroid[1] = mean.y(); out.centroid[2] = mean.z();
    out.normal[0] = normal.x(); out.normal[1] = normal.y(); out.normal[2] = normal.z();
    out.rms = std::sqrt(sum2 / static_cast<double>(indices.size()));
    out.maxDist = maxAbs;
    out.valid = true;
    return out;
}

FPlane3D planeFromFit(const PlaneFit& fit)
{
    FPlane3D p;
    if (!fit.valid)
        return p;
    p.nx = fit.normal[0];
    p.ny = fit.normal[1];
    p.nz = fit.normal[2];
    p.offset = -(p.nx * fit.centroid[0] + p.ny * fit.centroid[1] + p.nz * fit.centroid[2]);
    p.normalize();
    return p;
}

double estimateSpacing(const PclCloud& src)
{
    const size_t n = src.size();
    if (n < 2)
        return 0.0;
    const size_t sampleCount = 200;
    const size_t step = std::max<size_t>(1, n / sampleCount);
    std::vector<double> mins;
    mins.reserve(std::min(sampleCount, n));
    for (size_t i = 0; i < n; i += step)
    {
        const auto& a = src.points[i];
        double best = 1e300;
        for (size_t j = 0; j < n; ++j)
        {
            if (j == i)
                continue;
            const auto& b = src.points[j];
            const double dx = static_cast<double>(a.x) - b.x;
            const double dy = static_cast<double>(a.y) - b.y;
            const double dz = static_cast<double>(a.z) - b.z;
            const double d2 = dx * dx + dy * dy + dz * dz;
            if (d2 > 0.0 && d2 < best)
                best = d2;
        }
        if (best < 1e299)
            mins.push_back(std::sqrt(best));
    }
    if (mins.empty())
        return 0.0;
    std::sort(mins.begin(), mins.end());
    return mins[mins.size() / 2];
}

double quantileSorted(const std::vector<double>& sorted, double q)
{
    if (sorted.empty())
        return 0.0;
    if (q <= 0.0)
        return sorted.front();
    if (q >= 1.0)
        return sorted.back();
    const double pos = q * static_cast<double>(sorted.size() - 1);
    const size_t i0 = static_cast<size_t>(std::floor(pos));
    const size_t i1 = std::min(sorted.size() - 1, i0 + 1);
    const double f = pos - static_cast<double>(i0);
    return sorted[i0] * (1.0 - f) + sorted[i1] * f;
}

bool pixelateXY(const PclCloud& src, double pixelSize, int zLookup, int winX, int winY, PclCloud& out)
{
    out.clear();
    if (src.empty() || !(pixelSize > 0.0))
        return false;

    double minX = 1e300, minY = 1e300, maxX = -1e300, maxY = -1e300;
    for (const auto& p : src.points)
    {
        minX = std::min<double>(minX, p.x);
        maxX = std::max<double>(maxX, p.x);
        minY = std::min<double>(minY, p.y);
        maxY = std::max<double>(maxY, p.y);
    }
    const double inv = 1.0 / pixelSize;
    struct Cell { std::vector<float> z; double bestDist2{ 1e300 }; float bestZ{ 0.f }; };
    std::map<std::pair<int, int>, Cell> cells;
    int imin = 0, imax = 0, jmin = 0, jmax = 0;
    bool first = true;
    for (const auto& p : src.points)
    {
        const int gi = static_cast<int>(std::floor((p.x - minX) * inv));
        const int gj = static_cast<int>(std::floor((p.y - minY) * inv));
        const double cx = minX + (gi + 0.5) * pixelSize;
        const double cy = minY + (gj + 0.5) * pixelSize;
        Cell& c = cells[{ gi, gj }];
        c.z.push_back(p.z);
        const double d2 = (p.x - cx) * (p.x - cx) + (p.y - cy) * (p.y - cy);
        if (d2 < c.bestDist2)
        {
            c.bestDist2 = d2;
            c.bestZ = p.z;
        }
        if (first) { imin = imax = gi; jmin = jmax = gj; first = false; }
        else
        {
            imin = std::min(imin, gi); imax = std::max(imax, gi);
            jmin = std::min(jmin, gj); jmax = std::max(jmax, gj);
        }
    }
    if (cells.empty())
        return false;

    const int hx = std::max(0, winX / 2);
    const int hy = std::max(0, winY / 2);
    auto cellZ = [&](int gi, int gj) -> const Cell* {
        auto it = cells.find({ gi, gj });
        return it == cells.end() ? nullptr : &it->second;
    };

    if (zLookup == 0)
    {
        // SinglePixel：每个有数据的像素取最近格心点的 Z
        for (const auto& kv : cells)
        {
            pcl::PointXYZ p;
            p.x = static_cast<float>(minX + (kv.first.first + 0.5) * pixelSize);
            p.y = static_cast<float>(minY + (kv.first.second + 0.5) * pixelSize);
            p.z = kv.second.bestZ;
            out.points.push_back(p);
        }
    }
    else
    {
        // Neighborhood / NeighborhoodMedian：按像素网格滑窗取值
        const long long approxCells = static_cast<long long>(imax - imin + 1) * (jmax - jmin + 1);
        if (approxCells > 4000000LL)
            return false; // 像素过密，避免内存/时间爆炸
        std::vector<float> zs;
        for (int gi = imin; gi <= imax; ++gi)
        {
            for (int gj = jmin; gj <= jmax; ++gj)
            {
                zs.clear();
                bool any = false;
                for (int di = -hx; di <= hx; ++di)
                {
                    for (int dj = -hy; dj <= hy; ++dj)
                    {
                        const Cell* c = cellZ(gi + di, gj + dj);
                        if (!c)
                            continue;
                        any = true;
                        zs.insert(zs.end(), c->z.begin(), c->z.end());
                    }
                }
                if (!any || zs.empty())
                    continue;
                float z = 0.f;
                if (zLookup == 1)
                {
                    std::nth_element(zs.begin(), zs.begin() + zs.size() / 2, zs.end());
                    z = zs[zs.size() / 2];
                }
                else
                {
                    double s = 0.0;
                    for (float v : zs) s += v;
                    z = static_cast<float>(s / static_cast<double>(zs.size()));
                }
                pcl::PointXYZ p;
                p.x = static_cast<float>(minX + (gi + 0.5) * pixelSize);
                p.y = static_cast<float>(minY + (gj + 0.5) * pixelSize);
                p.z = z;
                out.points.push_back(p);
            }
        }
    }
    out.width = static_cast<uint32_t>(out.points.size());
    out.height = 1;
    out.is_dense = true;
    return !out.empty();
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

bool inRectXY(double x, double y, double cx, double cy, double sideX, double sideY, double rotDeg)
{
    if (!(sideX > 0.0) || !(sideY > 0.0))
        return false;
    const double rad = rotDeg * 3.14159265358979323846 / 180.0;
    const double c = std::cos(rad), s = std::sin(rad);
    const double dx = x - cx, dy = y - cy;
    const double u = dx * c + dy * s;
    const double v = -dx * s + dy * c;
    return std::fabs(u) <= sideX * 0.5 && std::fabs(v) <= sideY * 0.5;
}

void rectXYCorners(double cx, double cy, double sideX, double sideY, double rotDeg, double out[8])
{
    const double rad = rotDeg * 3.14159265358979323846 / 180.0;
    const double c = std::cos(rad), s = std::sin(rad);
    const double hx = sideX * 0.5, hy = sideY * 0.5;
    const double lx[4] = { -hx, hx, hx, -hx };
    const double ly[4] = { -hy, -hy, hy, hy };
    for (int i = 0; i < 4; ++i)
    {
        out[i * 2] = cx + lx[i] * c - ly[i] * s;
        out[i * 2 + 1] = cy + lx[i] * s + ly[i] * c;
    }
}

PlaneModel fitPlaneRansac(const PclCloud& src, double distThreshold, int maxIter, double probability)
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
        if (probability > 0.0 && probability <= 1.0)
            seg.setProbability(probability);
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
