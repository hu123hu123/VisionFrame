#include "CaliperCore.h"

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>

namespace vfcaliper {

namespace {

constexpr double kPi = 3.14159265358979323846;

// 双线性采样（越界返回 NaN）
inline double sampleGray(const cv::Mat& g, double x, double y)
{
    if (x < 0.0 || y < 0.0 || x > g.cols - 1.0 || y > g.rows - 1.0)
        return std::nan("");
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    const int x1 = std::min(x0 + 1, g.cols - 1);
    const int y1 = std::min(y0 + 1, g.rows - 1);
    const double fx = x - x0, fy = y - y0;
    const double v00 = g.at<uchar>(y0, x0), v10 = g.at<uchar>(y0, x1);
    const double v01 = g.at<uchar>(y1, x0), v11 = g.at<uchar>(y1, x1);
    return (v00 * (1 - fx) + v10 * fx) * (1 - fy) + (v01 * (1 - fx) + v11 * fx) * fy;
}

// 从一维灰度剖面提取一个边点。
// 返回 true 并写回 outT（剖面参数坐标 0..n-1 的亚像素位置），同时写回 gradVal（带符号，用于判断极性）。
bool findEdgeInProfile(const std::vector<double>& prof, int polarity, double threshold, int edgeSelect,
                       double& outT, double& gradSigned)
{
    const int n = static_cast<int>(prof.size());
    if (n < 5)
        return false;
    // 3 点平滑
    std::vector<double> sm(n);
    for (int i = 0; i < n; ++i)
    {
        const double a = prof[std::max(0, i - 1)];
        const double b = prof[i];
        const double c = prof[std::min(n - 1, i + 1)];
        sm[i] = (a + 2.0 * b + c) * 0.25;
    }
    // 一阶差分（梯度，带符号：正值=由暗到亮）
    std::vector<double> grad(n, 0.0);
    for (int i = 1; i < n - 1; ++i)
        grad[i] = (sm[i + 1] - sm[i - 1]) * 0.5;

    const double th = threshold > 0.0 ? threshold : 8.0;

    int best = -1;
    double bestAbs = 0.0;
    for (int i = 1; i < n - 1; ++i)
    {
        const double g = grad[i];
        const double ag = std::fabs(g);
        if (ag < th)
            continue;
        // 极性：1=由暗到亮（g>0），2=由亮到暗（g<0）
        if (polarity == 1 && g <= 0.0)
            continue;
        if (polarity == 2 && g >= 0.0)
            continue;
        // 要求为局部极值
        if (ag < std::fabs(grad[i - 1]) || ag < std::fabs(grad[i + 1]))
            continue;
        if (edgeSelect == 0)
        {
            // 第一个（沿剖面正方向）
            best = i;
            bestAbs = ag;
            break;
        }
        if (ag > bestAbs)
        {
            bestAbs = ag;
            best = i;
        }
    }
    if (best < 0)
        return false;
    if (edgeSelect == 1 && best > 0)
    {
        // 最后一个：再从后往前找一遍
        for (int i = n - 2; i >= 1; --i)
        {
            const double g = grad[i];
            const double ag = std::fabs(g);
            if (ag < th)
                continue;
            if (polarity == 1 && g <= 0.0)
                continue;
            if (polarity == 2 && g >= 0.0)
                continue;
            best = i;
            break;
        }
    }

    // 抛物线亚像素精修（在 |grad| 上）
    double t = best;
    if (best > 0 && best < n - 1)
    {
        const double y0 = std::fabs(grad[best - 1]);
        const double y1 = std::fabs(grad[best]);
        const double y2 = std::fabs(grad[best + 1]);
        const double den = (y0 - 2.0 * y1 + y2);
        if (std::fabs(den) > 1e-12)
        {
            const double d = 0.5 * (y0 - y2) / den;
            if (std::fabs(d) <= 1.0)
                t = best + d;
        }
    }
    outT = t;
    gradSigned = grad[best];
    return true;
}

// 在一条线段 a->b 上采样剖面并找边点
EdgePoint sampleToothEdge(const cv::Mat& g, double ax, double ay, double bx, double by,
                          int polarity, double threshold, int edgeSelect)
{
    EdgePoint ep;
    const double len = std::hypot(bx - ax, by - ay);
    const int n = std::max(9, static_cast<int>(std::ceil(len * 2.0)) + 1); // 0.5px 步长
    std::vector<double> prof;
    prof.reserve(n);
    std::vector<double> px(n), py(n);
    for (int i = 0; i < n; ++i)
    {
        const double u = static_cast<double>(i) / (n - 1);
        px[i] = ax + (bx - ax) * u;
        py[i] = ay + (by - ay) * u;
        const double v = sampleGray(g, px[i], py[i]);
        if (std::isnan(v))
        {
            prof.clear();
            break;
        }
        prof.push_back(v);
    }
    if (prof.size() < 5)
        return ep;

    double t = 0.0, gs = 0.0;
    if (!findEdgeInProfile(prof, polarity, threshold, edgeSelect, t, gs))
        return ep;
    const double u = t / (n - 1);
    ep.x = ax + (bx - ax) * u;
    ep.y = ay + (by - ay) * u;
    ep.ok = true;
    return ep;
}

// 总体最小二乘拟合直线（含残差剔除：剔除的边点 ok 置 false）
bool fitLineTLS(std::vector<EdgePoint>& pts, double& cx, double& cy, double& dx, double& dy)
{
    std::vector<int> idx;
    for (int i = 0; i < static_cast<int>(pts.size()); ++i)
        if (pts[i].ok)
            idx.push_back(i);
    if (idx.size() < 2)
        return false;

    auto fit = [&](const std::vector<int>& ids) {
        double mx = 0, my = 0;
        for (int i : ids) { mx += pts[i].x; my += pts[i].y; }
        mx /= ids.size();
        my /= ids.size();
        double sxx = 0, syy = 0, sxy = 0;
        for (int i : ids)
        {
            const double ex = pts[i].x - mx, ey = pts[i].y - my;
            sxx += ex * ex;
            syy += ey * ey;
            sxy += ex * ey;
        }
        // 主方向：协方差矩阵最大特征值对应的特征向量
        const double theta = 0.5 * std::atan2(2.0 * sxy, sxx - syy);
        cx = mx;
        cy = my;
        dx = std::cos(theta);
        dy = std::sin(theta);
    };

    fit(idx);
    for (int round = 0; round < 2 && idx.size() > 3; ++round)
    {
        std::vector<double> res;
        res.reserve(idx.size());
        for (int i : idx)
            res.push_back(std::fabs(-(pts[i].x - cx) * dy + (pts[i].y - cy) * dx));
        std::vector<double> sorted = res;
        std::sort(sorted.begin(), sorted.end());
        const double med = sorted[sorted.size() / 2];
        const double lim = std::max(1.5, 2.5 * med);
        std::vector<int> keep;
        for (size_t k = 0; k < idx.size(); ++k)
        {
            if (res[k] <= lim)
                keep.push_back(idx[k]);
            else
                pts[idx[k]].ok = false;
        }
        if (keep.size() < 2)
            break;
        idx = keep;
        fit(idx);
    }
    return true;
}

// 拟合圆（Kasa 代数法 + 两轮残差剔除）
bool fitCircleRobust(std::vector<EdgePoint>& pts, double& ocx, double& ocy, double& orad)
{
    std::vector<int> idx;
    for (int i = 0; i < static_cast<int>(pts.size()); ++i)
        if (pts[i].ok)
            idx.push_back(i);

    auto solve = [&](const std::vector<int>& ids, double& ccx, double& ccy, double& cr) -> bool {
        if (ids.size() < 3)
            return false;
        double Sx = 0, Sy = 0, Sxx = 0, Syy = 0, Sxy = 0, Sxz = 0, Syz = 0, Sz = 0;
        for (int i : ids)
        {
            const double x = pts[i].x, y = pts[i].y;
            const double z = x * x + y * y;
            Sx += x; Sy += y; Sxx += x * x; Syy += y * y; Sxy += x * y;
            Sxz += x * z; Syz += y * z; Sz += z;
        }
        const double n = static_cast<double>(ids.size());
        // 解 [Sxx Sxy Sx; Sxy Syy Sy; Sx Sy n] * [a b c]^T = [Sxz Syz Sz]^T（x²+y² = a x + b y + c）
        cv::Matx33d A(Sxx, Sxy, Sx, Sxy, Syy, Sy, Sx, Sy, n);
        cv::Vec3d B(Sxz, Syz, Sz);
        cv::Vec3d sol;
        if (std::fabs(cv::determinant(A)) < 1e-12)
            return false;
        if (!cv::solve(A, B, sol, cv::DECOMP_SVD))
            return false;
        ccx = sol[0] * 0.5;
        ccy = sol[1] * 0.5;
        const double r2 = sol[2] + ccx * ccx + ccy * ccy;
        if (r2 <= 0.0)
            return false;
        cr = std::sqrt(r2);
        return std::isfinite(cr) && cr > 0.5;
    };

    if (!solve(idx, ocx, ocy, orad))
        return false;
    for (int round = 0; round < 2 && idx.size() > 4; ++round)
    {
        std::vector<double> res;
        res.reserve(idx.size());
        for (int i : idx)
            res.push_back(std::fabs(std::hypot(pts[i].x - ocx, pts[i].y - ocy) - orad));
        std::vector<double> sorted = res;
        std::sort(sorted.begin(), sorted.end());
        const double med = sorted[sorted.size() / 2];
        const double lim = std::max(1.5, 3.0 * med);
        std::vector<int> keep;
        for (size_t k = 0; k < idx.size(); ++k)
        {
            if (res[k] <= lim)
                keep.push_back(idx[k]);
            else
                pts[idx[k]].ok = false;
        }
        if (keep.size() < 3)
            break;
        idx = keep;
        double nx = 0, ny = 0, nr = 0;
        if (solve(idx, nx, ny, nr))
        {
            ocx = nx;
            ocy = ny;
            orad = nr;
        }
    }
    return true;
}

} // namespace

cv::Mat toGray8(const cv::Mat& src)
{
    if (src.empty())
        return cv::Mat();
    cv::Mat gray;
    if (src.channels() == 3)
        cv::cvtColor(src, gray, cv::COLOR_BGR2GRAY);
    else if (src.channels() == 4)
        cv::cvtColor(src, gray, cv::COLOR_BGRA2GRAY);
    else
        gray = src;
    if (gray.depth() != CV_8U)
    {
        cv::Mat conv;
        gray.convertTo(conv, CV_8U);
        gray = conv;
    }
    if (!gray.isContinuous())
        gray = gray.clone();
    return gray;
}

LineResult findLine(const cv::Mat& gray, double cx, double cy, double length, double depth,
                    double rotDeg, int teeth, int polarity, double threshold, int edgeSelect)
{
    LineResult res;
    if (gray.empty() || gray.type() != CV_8UC1)
        return res;
    const double len = std::max(2.0, length);
    const double dep = std::max(2.0, depth);
    const int n = std::max(1, teeth);
    const double a = rotDeg * kPi / 180.0;
    const double ux = std::cos(a), uy = std::sin(a);   // 搜索方向（齿分布）
    const double vx = -uy, vy = ux;                    // 搜索深度方向

    res.edges.resize(n);
    for (int i = 0; i < n; ++i)
    {
        const double t = ((i + 0.5) / n - 0.5) * len;
        // 每齿沿深度方向采样：-depth/2 → +depth/2
        const double ax = cx + ux * t - vx * dep * 0.5;
        const double ay = cy + uy * t - vy * dep * 0.5;
        const double bx = cx + ux * t + vx * dep * 0.5;
        const double by = cy + uy * t + vy * dep * 0.5;
        res.edges[i] = sampleToothEdge(gray, ax, ay, bx, by, polarity, threshold, edgeSelect);
    }

    double ox = 0, oy = 0, dx = 0, dy = 0;
    if (!fitLineTLS(res.edges, ox, oy, dx, dy))
        return res;

    // 端点：把有效边点投影到直线上取范围（至少覆盖投影范围）
    double tmin = 1e300, tmax = -1e300;
    int valid = 0;
    for (const auto& ep : res.edges)
    {
        if (!ep.ok)
            continue;
        const double t = (ep.x - ox) * dx + (ep.y - oy) * dy;
        tmin = std::min(tmin, t);
        tmax = std::max(tmax, t);
        ++valid;
    }
    if (valid < 2)
        return res;
    res.ok = true;
    res.x1 = ox + dx * tmin; res.y1 = oy + dy * tmin;
    res.x2 = ox + dx * tmax; res.y2 = oy + dy * tmax;
    double ang = std::atan2(dy, dx) * 180.0 / kPi;
    if (ang > 90.0) ang -= 180.0;
    if (ang <= -90.0) ang += 180.0;
    res.angleDeg = ang;
    // 法向偏移：卡尺中心到直线的有符号距离（沿方向旋转 90° 的法向）
    res.offset = -(cx - ox) * dy + (cy - oy) * dx;
    return res;
}

CircleResult findCircle(const cv::Mat& gray, double cx, double cy, double rInner, double rOuter,
                        double startDeg, double sweepDeg, int teeth, int polarity,
                        double threshold, int edgeSelect)
{
    CircleResult res;
    if (gray.empty() || gray.type() != CV_8UC1)
        return res;
    const double ri = std::max(0.0, rInner);
    const double ro = std::max(ri + 1.0, rOuter);
    const double a0 = startDeg;
    const double sw = std::clamp(sweepDeg, 1.0, 360.0);
    const int n = std::max(1, teeth);

    res.edges.resize(n);
    for (int i = 0; i < n; ++i)
    {
        const double a = (a0 + sw * (i + 0.5) / n) * kPi / 180.0;
        const double ca = std::cos(a), sa = std::sin(a);
        const double ax = cx + ri * ca, ay = cy + ri * sa;
        const double bx = cx + ro * ca, by = cy + ro * sa;
        res.edges[i] = sampleToothEdge(gray, ax, ay, bx, by, polarity, threshold, edgeSelect);
    }

    double ocx = 0, ocy = 0, orad = 0;
    if (!fitCircleRobust(res.edges, ocx, ocy, orad))
        return res;
    res.ok = true;
    res.cx = ocx;
    res.cy = ocy;
    res.radius = orad;
    return res;
}

} // namespace vfcaliper
