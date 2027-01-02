#include "PointCloudSectionTool.h"
#include "FJson.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <sstream>
#include <vector>

namespace
{
constexpr double kPi = 3.14159265358979323846;

struct ProfPt
{
    double u{ 0.0 };
    double h{ 0.0 };
};

bool fitLine2D(const std::vector<ProfPt>& pts, double& cx, double& cy, double& dx, double& dy)
{
    if (pts.size() < 2)
        return false;
    cx = cy = 0.0;
    for (const auto& p : pts) { cx += p.u; cy += p.h; }
    cx /= static_cast<double>(pts.size());
    cy /= static_cast<double>(pts.size());
    double sxx = 0.0, sxy = 0.0, syy = 0.0;
    for (const auto& p : pts)
    {
        const double x = p.u - cx, y = p.h - cy;
        sxx += x * x; sxy += x * y; syy += y * y;
    }
    if (sxx + syy < 1e-24)
        return false;
    const double theta = 0.5 * std::atan2(2.0 * sxy, sxx - syy);
    dx = std::cos(theta);
    dy = std::sin(theta);
    if (dx < 0.0) { dx = -dx; dy = -dy; }
    else if (std::fabs(dx) < 1e-12 && dy < 0.0) { dy = -dy; }
    return true;
}

bool solve3x3(double A[3][3], double b[3], double x[3])
{
    auto det3 = [](double M[3][3]) {
        return M[0][0] * (M[1][1] * M[2][2] - M[1][2] * M[2][1])
             - M[0][1] * (M[1][0] * M[2][2] - M[1][2] * M[2][0])
             + M[0][2] * (M[1][0] * M[2][1] - M[1][1] * M[2][0]);
    };
    const double D = det3(A);
    if (std::fabs(D) < 1e-18)
        return false;
    for (int k = 0; k < 3; ++k)
    {
        double M[3][3];
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                M[r][c] = (c == k) ? b[r] : A[r][c];
        x[k] = det3(M) / D;
    }
    return true;
}

bool operatorHasSecondary(int type)
{
    switch (type)
    {
    case PointCloudSectionTool::OpExtractPoint:
    case PointCloudSectionTool::OpExtractLineSegment:
    case PointCloudSectionTool::OpExtractCornerV2:
    case PointCloudSectionTool::OpExtractCircleFit:
    case PointCloudSectionTool::OpIntersectLineLine:
    case PointCloudSectionTool::OpPointLineSegment:
    case PointCloudSectionTool::OpLineSegmentPointPoint:
    case PointCloudSectionTool::OpMidpointPointPoint:
    case PointCloudSectionTool::OpNearestPoint:
    case PointCloudSectionTool::OpPointCircle:
    case PointCloudSectionTool::OpPointAreaResult:
        return true;
    default:
        return false;
    }
}

std::vector<std::string> uniqueOperatorTerminalNames(const std::vector<PointCloudSectionTool::Operator>& ops)
{
    std::vector<std::string> names;
    std::set<std::string> used;
    for (size_t i = 0; i < ops.size(); ++i)
    {
        std::string base = ops[i].name;
        while (!base.empty() && (base.front() == ' ' || base.front() == '\t'))
            base.erase(base.begin());
        while (!base.empty() && (base.back() == ' ' || base.back() == '\t'))
            base.pop_back();
        if (base.empty())
            base = "Operator" + std::to_string(i + 1);
        std::string cand = base;
        int suffix = 2;
        while (used.count(cand))
            cand = base + "_" + std::to_string(suffix++);
        used.insert(cand);
        names.push_back(cand);
    }
    return names;
}
} // namespace

PointCloudSectionTool::PointCloudSectionTool()
    : m_regionRect(std::make_unique<Frame3DGraphicRect>())
    , m_resPlane(std::make_unique<Frame3DGraphicPlane>())
    , m_resLabel(std::make_unique<Frame3DGraphicLabel>())
{
    m_regionRect->setNumber("sideXLength", 0.06);
    m_regionRect->setNumber("sideYLength", 0.004);
    m_regionRect->color = 0xFF3399FF;
    m_resPlane->readOnly = true;
    m_resPlane->color = 0xFF33CC66;
    m_resPlane->visible = false;
    m_resLabel->readOnly = true;
    m_resLabel->color = 0xFF33CC66;
    m_resLabel->visible = false;
}

PointCloudSectionTool::~PointCloudSectionTool() = default;

void PointCloudSectionTool::GetTerminals(std::vector<FTerminal>& ports) const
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

    FTerminal inp;
    inp.name = "InputProfile";
    inp.type = PinType::PointCloud;
    inp.isInput = true;
    inp.optional = true;
    inp.visibleByDefault = false;
    ports.push_back(inp);

    FTerminal out;
    out.name = "Output";
    out.type = PinType::PointCloud;
    out.isInput = false;
    ports.push_back(out);

    FTerminal prof;
    prof.name = "OutputProfile";
    prof.type = PinType::PointCloud;
    prof.isInput = false;
    ports.push_back(prof);

    FTerminal cut;
    cut.name = "CuttingPlane";
    cut.type = PinType::Plane;
    cut.isInput = false;
    ports.push_back(cut);

    const std::vector<std::string> names = uniqueOperatorTerminalNames(m_operators);
    for (size_t i = 0; i < m_operators.size(); ++i)
    {
        const Operator& op = m_operators[i];
        FTerminal mainT;
        mainT.name = names[i];
        mainT.type = PinType::Double;
        mainT.isInput = false;
        ports.push_back(mainT);

        if (operatorHasSecondary(op.type))
        {
            FTerminal sec;
            sec.name = names[i] + ".Y";
            sec.type = PinType::Double;
            sec.isInput = false;
            sec.visibleByDefault = false;
            ports.push_back(sec);
        }
        FTerminal st;
        st.name = names[i] + ".Status";
        st.type = PinType::Int;
        st.isInput = false;
        st.visibleByDefault = false;
        ports.push_back(st);
    }
}

ToolResult PointCloudSectionTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudSectionTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_lastError.clear();
    m_hasResult = false;
    m_results.assign(m_operators.size(), OpResult());

    FPointCloudPtr src;
    std::string err;
    if (!cloudutil::inputCloudFromRange(in, &src, &err))
    {
        m_lastError = err;
        return ToolResult::ToolError;
    }
    if (m_profileRegionShape != RegionRectangleAffine && m_profileRegionShape != RegionWholeImage)
    {
        m_lastError = "轮廓区域形状无效（应为 0=RectangleAffine / 1=WholeImage）";
        return ToolResult::ToolError;
    }
    if (m_spaceSelection != ProfileSpaceDefault && m_spaceSelection != ProfileSpaceExisting
        && m_spaceSelection != ProfileSpaceNew)
    {
        m_lastError = "夹具的空间选择无效（应为 0=Default / 1=Existing / 2=New）";
        return ToolResult::ToolError;
    }

    try
    {
        const auto srcPcl = cloudutil::toPcl(src);
        const double spacing = cloudutil::estimateSpacing(*srcPcl) > 0.0 ? cloudutil::estimateSpacing(*srcPcl) : 0.001;

        // ---- 1) 区域几何（切割中心线 + 切割方向 U + 法向 V）----
        double cx = 0.0, cy = 0.0, halfW = 0.0, halfH = 0.0, theta = 0.0;
        if (m_profileRegionShape == RegionRectangleAffine)
        {
            cx = profileCenterX();
            cy = profileCenterY();
            halfW = profileSideX() * 0.5;
            halfH = profileSideY() * 0.5;
            theta = profileRotation();
            if (!(halfW > 0.0) || !(halfH > 0.0))
            {
                m_lastError = "轮廓区域矩形尺寸无效（边长必须大于 0）";
                return ToolResult::ToolError;
            }
        }
        else
        {
            double mn[3], mx[3];
            cloudutil::boundsOf(*srcPcl, mn, mx);
            cx = 0.5 * (mn[0] + mx[0]);
            cy = 0.5 * (mn[1] + mx[1]);
            halfW = std::max(1e-6, 0.5 * (mx[0] - mn[0]));
            halfH = std::max(1e-6, 0.5 * (mx[1] - mn[1]));
            theta = 0.0;
        }
        const double ux = std::cos(theta), uy = std::sin(theta);
        const double vx = -std::sin(theta), vy = std::cos(theta);

        // 切割平面：过区域中心线（沿 U）且平行于世界 Z 轴的竖直平面，法向 = (-sin, cos, 0)
        FPlane3D cutPlane;
        cutPlane.nx = vx;
        cutPlane.ny = vy;
        cutPlane.nz = 0.0;
        cutPlane.offset = -(cutPlane.nx * cx + cutPlane.ny * cy);
        cutPlane.normalize();

        // ---- 2) 截面点云 + 轮廓提取 ----
        std::vector<ProfPt> prof;
        std::shared_ptr<FPointCloud> slabOut = std::make_shared<FPointCloud>();
        if (!m_useInputProfile)
        {
            double pitch = spacing > 0.0 ? spacing : (2.0 * halfW) / 128.0;
            int bins = std::max(1, static_cast<int>(std::ceil((2.0 * halfW) / pitch)));
            if (bins > 8192)
            {
                bins = 8192;
                pitch = (2.0 * halfW) / static_cast<double>(bins);
            }
            std::vector<double> sumZ(static_cast<size_t>(bins), 0.0);
            std::vector<int> cnt(static_cast<size_t>(bins), 0);
            for (size_t i = 0; i < src->size(); ++i)
            {
                const double x = src->x(i), y = src->y(i), z = src->z(i);
                if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
                    continue;
                const double du = (x - cx) * ux + (y - cy) * uy;
                const double dv = (x - cx) * vx + (y - cy) * vy;
                if (std::fabs(du) > halfW + 1e-12 || std::fabs(dv) > halfH + 1e-12)
                    continue;
                slabOut->pushPoint(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z));
                int b = static_cast<int>(std::floor((du + halfW) / pitch));
                b = std::max(0, std::min(bins - 1, b));
                sumZ[static_cast<size_t>(b)] += z;
                cnt[static_cast<size_t>(b)] += 1;
            }
            for (int b = 0; b < bins; ++b)
            {
                if (cnt[static_cast<size_t>(b)] <= 0)
                    continue;
                ProfPt p;
                p.u = -halfW + (static_cast<double>(b) + 0.5) * pitch;
                p.h = sumZ[static_cast<size_t>(b)] / static_cast<double>(cnt[static_cast<size_t>(b)]);
                prof.push_back(p);
            }
            m_profilePitch = pitch;
        }
        else
        {
            FPointCloudPtr inp;
            const auto iprof = in.find("InputProfile");
            if (iprof == in.end() || !cloudutil::fetchCloud(iprof->second, &inp))
            {
                m_lastError = "UseInputProfile=true 但未连接 InputProfile 输入点云";
                return ToolResult::ToolError;
            }
            for (size_t i = 0; i < inp->size(); ++i)
            {
                const double u = inp->x(i), h = inp->y(i);
                if (!std::isfinite(u) || !std::isfinite(h))
                    continue;
                prof.push_back({ u, h });
            }
            std::sort(prof.begin(), prof.end(), [](const ProfPt& a, const ProfPt& b) { return a.u < b.u; });
            m_profilePitch = 0.0;
            std::vector<double> diffs;
            for (size_t i = 1; i < prof.size(); ++i)
            {
                const double d = prof[i].u - prof[i - 1].u;
                if (d > 1e-12)
                    diffs.push_back(d);
            }
            if (!diffs.empty())
            {
                std::sort(diffs.begin(), diffs.end());
                m_profilePitch = diffs[diffs.size() / 2];
            }
        }
        if (prof.size() < 2)
        {
            m_lastError = "截面有效轮廓点不足（请检查区域位置/尺寸与点云）";
            return ToolResult::ToolError;
        }

        // ---- 3) 输出 Profile 点云（3D：位于切割平面上，高度为 Z）与 CuttingPlane ----
        auto profCloud = std::make_shared<FPointCloud>();
        profCloud->reserve(prof.size());
        for (const auto& p : prof)
            profCloud->pushPoint(static_cast<float>(cx + p.u * ux), static_cast<float>(cy + p.u * uy),
                                 static_cast<float>(p.h));

        // ---- 4) 夹具：Profile 选定空间（算子在其中计算）----
        std::vector<ProfPt> opPts = prof;
        if (m_spaceSelection == ProfileSpaceNew)
        {
            const double th = m_spaceRotationDeg * kPi / 180.0;
            const double c = std::cos(th), s = std::sin(th);
            for (auto& p : opPts)
            {
                const double dx = p.u - m_spaceOffsetX;
                const double dy = p.h - m_spaceOffsetY;
                p.u = c * dx + s * dy;
                p.h = -s * dx + c * dy;
            }
        }

        // ---- 5) 依次执行运算符 ----
        const std::vector<std::string> termNames = uniqueOperatorTerminalNames(m_operators);
        const int opCount = static_cast<int>(m_operators.size());

        auto findPrior = [&](const std::string& name, int before) -> int {
            if (name.empty())
                return -1;
            for (int k = before - 1; k >= 0; --k)
                if (m_operators[static_cast<size_t>(k)].name == name)
                    return k;
            return -1;
        };
        auto resolvePoint = [&](const std::string& name, int before, OpPoint& out) -> int {
            const int k = findPrior(name, before);
            if (k < 0)
                return StatusInputFeatureMissing;
            const OpResult& r = m_results[static_cast<size_t>(k)];
            if (!r.point.valid)
                return StatusFeatureNotComputed;
            out = r.point;
            return StatusPassed;
        };
        auto resolveLine = [&](const std::string& name, int before, OpLine& out) -> int {
            const int k = findPrior(name, before);
            if (k < 0)
                return StatusInputFeatureMissing;
            const OpResult& r = m_results[static_cast<size_t>(k)];
            if (!r.line.valid)
                return StatusFeatureNotComputed;
            out = r.line;
            return StatusPassed;
        };
        auto resolveCircle = [&](const std::string& name, int before, OpCircle& out) -> int {
            const int k = findPrior(name, before);
            if (k < 0)
                return StatusInputFeatureMissing;
            const OpResult& r = m_results[static_cast<size_t>(k)];
            if (!r.circle.valid)
                return StatusFeatureNotComputed;
            out = r.circle;
            return StatusPassed;
        };
        auto resolveArea = [&](const std::string& name, int before, OpArea& out) -> int {
            const int k = findPrior(name, before);
            if (k < 0)
                return StatusInputFeatureMissing;
            const OpResult& r = m_results[static_cast<size_t>(k)];
            if (!r.area.valid)
                return StatusFeatureNotComputed;
            out = r.area;
            return StatusPassed;
        };
        auto subsetOf = [&](const Operator& op) {
            std::vector<ProfPt> sub;
            const bool useRegion = op.regionSideX > 0.0 && op.regionSideY > 0.0;
            if (!useRegion)
                return opPts;
            if (!(op.regionRotationDeg == 0.0))
            {
                // 算子区域旋转：以区域中心为原点按 -rot 旋转后判断
                const double th = op.regionRotationDeg * kPi / 180.0;
                const double c = std::cos(th), s = std::sin(th);
                const double hx = op.regionSideX * 0.5, hy = op.regionSideY * 0.5;
                for (const auto& p : opPts)
                {
                    const double dx = p.u - op.regionCenterX, dy = p.h - op.regionCenterY;
                    const double a = dx * c + dy * s, b = -dx * s + dy * c;
                    if (std::fabs(a) <= hx && std::fabs(b) <= hy)
                        sub.push_back(p);
                }
            }
            else
            {
                const double hx = op.regionSideX * 0.5, hy = op.regionSideY * 0.5;
                for (const auto& p : opPts)
                {
                    if (std::fabs(p.u - op.regionCenterX) <= hx && std::fabs(p.h - op.regionCenterY) <= hy)
                        sub.push_back(p);
                }
            }
            return sub;
        };
        auto evalLineAt = [](const OpLine& l, double u, double& y) -> bool {
            const double dx = l.x2 - l.x1;
            if (std::fabs(dx) < 1e-12)
                return false;
            y = l.y1 + (l.y2 - l.y1) * (u - l.x1) / dx;
            return true;
        };

        for (int i = 0; i < opCount; ++i)
        {
            const Operator& op = m_operators[static_cast<size_t>(i)];
            OpResult& res = m_results[static_cast<size_t>(i)];

            switch (op.type)
            {
            case OpExtractPoint:
            {
                std::vector<ProfPt> sub = subsetOf(op);
                if (sub.empty())
                {
                    res.status = StatusFeatureNotExtracted;
                    break;
                }
                double ang = 0.0;
                if (op.directionMode == DirectionFromAngle)
                    ang = op.directionAngle;
                else if (op.directionMode == DirectionFromLineSegment)
                {
                    OpLine base;
                    const int rs = resolveLine(op.input1, i, base);
                    if (rs != StatusPassed)
                    {
                        res.status = rs;
                        break;
                    }
                    static const double offs[4] = { 0.0, kPi, kPi * 0.5, -kPi * 0.5 };
                    ang = base.angle + offs[std::max(0, std::min(3, op.lineSegmentDirection))];
                }
                const double ca = std::cos(ang), sa = std::sin(ang);
                auto selU = [&](const ProfPt& p) { return p.u * ca + p.h * sa; };
                auto selV = [&](const ProfPt& p) { return -p.u * sa + p.h * ca; };
                auto pick = [&]() -> ProfPt {
                    const ProfPt* best = &sub[0];
                    if (op.pointType == PointMean)
                    {
                        ProfPt avg{ 0.0, 0.0 };
                        for (const auto& p : sub) { avg.u += p.u; avg.h += p.h; }
                        avg.u /= static_cast<double>(sub.size());
                        avg.h /= static_cast<double>(sub.size());
                        return avg;
                    }
                    if (op.pointType >= PointTopLeft)
                    {
                        double minU = 1e300, maxU = -1e300, minH = 1e300, maxH = -1e300;
                        for (const auto& p : sub)
                        {
                            const double a = selU(p), b = selV(p);
                            minU = std::min(minU, a); maxU = std::max(maxU, a);
                            minH = std::min(minH, b); maxH = std::max(maxH, b);
                        }
                        const double ru = std::max(1e-12, maxU - minU), rh = std::max(1e-12, maxH - minH);
                        auto score = [&](const ProfPt& p) {
                            const double a = (selU(p) - minU) / ru;   // 0 左 -> 1 右
                            const double b = (selV(p) - minH) / rh;   // 0 下 -> 1 上
                            switch (op.pointType)
                            {
                            case PointTopLeft: return -a + b;
                            case PointTopRight: return a + b;
                            case PointBottomLeft: return -a - b;
                            default: return a - b; // BottomRight
                            }
                        };
                        double bs = score(sub[0]);
                        for (const auto& p : sub)
                        {
                            const double s = score(p);
                            if (s > bs) { bs = s; best = &p; }
                        }
                        return *best;
                    }
                    double bv = (op.pointType == PointTop || op.pointType == PointRight) ? -1e300 : 1e300;
                    for (const auto& p : sub)
                    {
                        const double v = (op.pointType == PointTop || op.pointType == PointBottom) ? selV(p) : selU(p);
                        if (op.pointType == PointTop || op.pointType == PointRight)
                        {
                            if (v > bv) { bv = v; best = &p; }
                        }
                        else
                        {
                            if (v < bv) { bv = v; best = &p; }
                        }
                    }
                    return *best;
                };
                const ProfPt sel = pick();
                if (op.pointType == PointMean)
                {
                    res.point.x = sel.u;
                    res.point.y = sel.h;
                }
                else if (std::fabs(ang) < 1e-15)
                {
                    res.point.x = sel.u;
                    res.point.y = sel.h;
                }
                else
                {
                    // 旋转坐标系中选出的点：坐标转换回原轮廓空间
                    const double a = selU(sel), b = selV(sel);
                    res.point.x = a * ca - b * sa;
                    res.point.y = a * sa + b * ca;
                }
                res.point.valid = true;
                res.status = StatusPassed;
                break;
            }
            case OpExtractLineSegment:
            {
                const std::vector<ProfPt> sub = subsetOf(op);
                if (sub.size() < 2)
                {
                    res.status = StatusFeatureNotExtracted;
                    break;
                }
                double mx, my, dx, dy;
                if (!fitLine2D(sub, mx, my, dx, dy))
                {
                    res.status = StatusFailedToMeasure;
                    break;
                }
                double tmin = 1e300, tmax = -1e300;
                for (const auto& p : sub)
                {
                    const double t = (p.u - mx) * dx + (p.h - my) * dy;
                    tmin = std::min(tmin, t);
                    tmax = std::max(tmax, t);
                }
                double sum2 = 0.0;
                for (const auto& p : sub)
                {
                    const double d = -(p.u - mx) * dy + (p.h - my) * dx;
                    sum2 += d * d;
                }
                res.line.x1 = mx + dx * tmin;
                res.line.y1 = my + dy * tmin;
                res.line.x2 = mx + dx * tmax;
                res.line.y2 = my + dy * tmax;
                res.line.angle = std::atan2(dy, dx);
                res.line.rmse = std::sqrt(sum2 / static_cast<double>(sub.size()));
                res.line.valid = true;
                res.status = StatusPassed;
                break;
            }
            case OpExtractCornerV2:
            {
                std::vector<ProfPt> sub = subsetOf(op);
                std::sort(sub.begin(), sub.end(), [](const ProfPt& a, const ProfPt& b) { return a.u < b.u; });
                if (sub.size() < 3)
                {
                    res.status = StatusFeatureNotExtracted;
                    break;
                }
                const double spanU = std::max(1e-9, sub.back().u - sub.front().u);
                double len = op.lineFitLength > 0.0 ? op.lineFitLength : std::max(4.0 * m_profilePitch, spanU * 0.125);
                double gap = op.lineFitSpacing > 0.0 ? op.lineFitSpacing : std::max(2.0 * m_profilePitch, len * 0.25);
                const double minA = std::min(op.minCornerAngle, op.maxCornerAngle);
                const double maxA = std::max(op.minCornerAngle, op.maxCornerAngle);
                struct Cand { ProfPt p; double angle; };
                std::vector<Cand> cands;
                for (size_t k = 1; k + 1 < sub.size(); ++k)
                {
                    const double uk = sub[k].u, hk = sub[k].h;
                    std::vector<ProfPt> left, right;
                    for (size_t j = 0; j < sub.size(); ++j)
                    {
                        if (j == k)
                            continue;
                        const double u = sub[j].u;
                        if (u < uk - gap + 1e-15 && u >= uk - gap - len - 1e-15)
                            left.push_back(sub[j]);
                        else if (u > uk + gap - 1e-15 && u <= uk + gap + len + 1e-15)
                            right.push_back(sub[j]);
                    }
                    if (left.size() < 2 || right.size() < 2)
                        continue;
                    double lmx, lmy, ldx, ldy, rmx, rmy, rdx, rdy;
                    if (!fitLine2D(left, lmx, lmy, ldx, ldy) || !fitLine2D(right, rmx, rmy, rdx, rdy))
                        continue;
                    // 射线方向：从角点分别指向左右窗口
                    double rayLx = -ldx, rayLy = -ldy;
                    double rayRx = rdx, rayRy = rdy;
                    // 保证左射线指向左、右射线指向右
                    if (rayLx > 0.0) { rayLx = -rayLx; rayLy = -rayLy; }
                    if (rayRx < 0.0) { rayRx = -rayRx; rayRy = -rayRy; }
                    double dot = rayLx * rayRx + rayLy * rayRy;
                    dot = std::max(-1.0, std::min(1.0, dot));
                    const double ang = std::acos(dot) * 180.0 / kPi;
                    if (ang < minA - 1e-9 || ang > maxA + 1e-9)
                        continue;
                    const double hL = sub[k - 1].h, hR = sub[k + 1].h;
                    bool ok = true;
                    switch (op.cornerType)
                    {
                    case CornerPeak: ok = hk >= hL - 1e-12 && hk >= hR - 1e-12; break;
                    case CornerValley: ok = hk <= hL + 1e-12 && hk <= hR + 1e-12; break;
                    default: break;
                    }
                    if (!ok)
                        continue;
                    cands.push_back({ sub[k], ang });
                }
                if (cands.empty())
                {
                    res.status = StatusFeatureNotExtracted;
                    break;
                }
                if (op.cornerType == CornerTop || op.cornerType == CornerLeft || op.cornerType == CornerRight)
                {
                    size_t best = 0;
                    for (size_t c = 1; c < cands.size(); ++c)
                    {
                        if (op.cornerType == CornerTop && cands[c].p.h > cands[best].p.h) best = c;
                        if (op.cornerType == CornerLeft && cands[c].p.u < cands[best].p.u) best = c;
                        if (op.cornerType == CornerRight && cands[c].p.u > cands[best].p.u) best = c;
                    }
                    Cand chosen = cands[best];
                    cands.clear();
                    cands.push_back(chosen);
                }
                if (op.sortType == 1)
                    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.p.u < b.p.u; });
                else if (op.sortType == 2)
                    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.p.u > b.p.u; });
                else
                    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.angle < b.angle; });
                const int idx = std::max(0, std::min(static_cast<int>(cands.size()) - 1, op.cornerIndex));
                res.point.x = cands[static_cast<size_t>(idx)].p.u;
                res.point.y = cands[static_cast<size_t>(idx)].p.h;
                res.point.valid = true;
                res.status = StatusPassed;
                break;
            }
            case OpExtractCircleFit:
            {
                const std::vector<ProfPt> sub = subsetOf(op);
                if (sub.size() < 3)
                {
                    res.status = StatusFeatureNotExtracted;
                    break;
                }
                double A[3][3] = { { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 } };
                double b[3] = { 0, 0, 0 };
                for (const auto& p : sub)
                {
                    const double x = p.u, y = p.h;
                    const double z = x * x + y * y;
                    A[0][0] += x * x; A[0][1] += x * y; A[0][2] += x;
                    A[1][0] += x * y; A[1][1] += y * y; A[1][2] += y;
                    A[2][0] += x;     A[2][1] += y;     A[2][2] += 1.0;
                    b[0] -= x * z; b[1] -= y * z; b[2] -= z;
                }
                double sol[3];
                if (!solve3x3(A, b, sol))
                {
                    res.status = StatusFailedToMeasure;
                    break;
                }
                const double ccx = -sol[0] * 0.5, ccy = -sol[1] * 0.5;
                const double r2 = ccx * ccx + ccy * ccy - sol[2];
                if (!(r2 > 0.0))
                {
                    res.status = StatusFailedToMeasure;
                    break;
                }
                const double r = std::sqrt(r2);
                double sum2 = 0.0;
                for (const auto& p : sub)
                {
                    const double d = std::hypot(p.u - ccx, p.h - ccy) - r;
                    sum2 += d * d;
                }
                res.circle.cx = ccx;
                res.circle.cy = ccy;
                res.circle.r = r;
                res.circle.rms = std::sqrt(sum2 / static_cast<double>(sub.size()));
                res.circle.valid = true;
                res.status = StatusPassed;
                break;
            }
            case OpDistancePointPoint:
            {
                OpPoint p1, p2;
                int rs = resolvePoint(op.input1, i, p1);
                if (rs == StatusPassed)
                    rs = resolvePoint(op.input2, i, p2);
                if (rs != StatusPassed)
                {
                    res.status = rs;
                    break;
                }
                const double dx = p2.x - p1.x, dy = p2.y - p1.y;
                if (op.distanceType == DistanceX)
                    res.value = std::fabs(dx);
                else if (op.distanceType == DistanceY)
                    res.value = std::fabs(dy);
                else
                    res.value = std::hypot(dx, dy);
                res.status = StatusPassed;
                break;
            }
            case OpDistancePointLine:
            case OpNearestPoint:
            {
                OpPoint pp;
                OpLine ll;
                int rs = resolvePoint(op.input1, i, pp);
                if (rs == StatusPassed)
                    rs = resolveLine(op.input2, i, ll);
                if (rs != StatusPassed)
                {
                    res.status = rs;
                    break;
                }
                const double ldx = ll.x2 - ll.x1, ldy = ll.y2 - ll.y1;
                const double len = std::hypot(ldx, ldy);
                if (len < 1e-12)
                {
                    res.status = StatusFailedToMeasure;
                    break;
                }
                const double dx = ldx / len, dy = ldy / len;
                double t = (pp.x - ll.x1) * dx + (pp.y - ll.y1) * dy;
                if (op.nearestType == NearestToLineSegment)
                    t = std::max(0.0, std::min(len, t));
                const double nx = ll.x1 + dx * t, ny = ll.y1 + dy * t;
                if (op.type == OpDistancePointLine)
                {
                    res.value = std::hypot(pp.x - nx, pp.y - ny);
                }
                else
                {
                    res.point.x = nx;
                    res.point.y = ny;
                    res.point.valid = true;
                }
                res.status = StatusPassed;
                break;
            }
            case OpAngleLineLine:
            {
                OpLine l1, l2;
                int rs = resolveLine(op.input1, i, l1);
                if (rs == StatusPassed)
                    rs = resolveLine(op.input2, i, l2);
                if (rs != StatusPassed)
                {
                    res.status = rs;
                    break;
                }
                const double d1x = l1.x2 - l1.x1, d1y = l1.y2 - l1.y1;
                const double d2x = l2.x2 - l2.x1, d2y = l2.y2 - l2.y1;
                const double n1 = std::hypot(d1x, d1y), n2 = std::hypot(d2x, d2y);
                if (n1 < 1e-12 || n2 < 1e-12)
                {
                    res.status = StatusFailedToMeasure;
                    break;
                }
                const double a1x = d1x / n1, a1y = d1y / n1;
                double a2x = d2x / n2, a2y = d2y / n2;
                if (op.supplementaryAngle) { a2x = -a2x; a2y = -a2y; }
                // supplementary：从 -LineSegment2 到 LineSegment1；否则从 LineSegment1 到 LineSegment2
                const double cross = op.supplementaryAngle ? (a2x * a1y - a2y * a1x) : (a1x * a2y - a1y * a2x);
                const double dot = a1x * a2x + a1y * a2y;
                res.value = std::atan2(cross, dot);
                res.status = StatusPassed;
                break;
            }
            case OpAreaLineSegments:
            {
                std::vector<std::string> names;
                {
                    std::stringstream ss(op.lineSegmentNames);
                    std::string item;
                    while (std::getline(ss, item, ','))
                    {
                        while (!item.empty() && (item.front() == ' ' || item.front() == '\t')) item.erase(item.begin());
                        while (!item.empty() && (item.back() == ' ' || item.back() == '\t')) item.pop_back();
                        if (!item.empty())
                            names.push_back(item);
                    }
                }
                if (names.empty())
                {
                    res.status = StatusInputFeatureMissing;
                    break;
                }
                std::vector<OpLine> lines;
                int bad = StatusPassed;
                for (const auto& nm : names)
                {
                    OpLine l;
                    bad = resolveLine(nm, i, l);
                    if (bad != StatusPassed)
                        break;
                    lines.push_back(l);
                }
                if (bad != StatusPassed)
                {
                    res.status = bad;
                    break;
                }
                const std::vector<ProfPt> sub = subsetOf(op);
                if (sub.size() < 2)
                {
                    res.status = StatusFeatureNotExtracted;
                    break;
                }
                bool any = false;
                OpArea ar;
                ar.valid = true;
                double prevU = 0.0, prevV = 0.0;
                bool havePrev = false;
                for (const auto& p : sub)
                {
                    double ref = 0.0;
                    bool refOk = false;
                    for (const auto& l : lines)
                    {
                        double y;
                        if (!evalLineAt(l, p.u, y))
                            continue;
                        if (!refOk)
                        {
                            ref = y;
                            refOk = true;
                        }
                        else
                        {
                            ref = (op.areaReference == 1) ? std::min(ref, y) : std::max(ref, y);
                        }
                    }
                    if (!refOk)
                        continue;
                    any = true;
                    double f = p.h - ref;
                    if (std::fabs(f) < op.areaHeightThreshold)
                        f = 0.0;
                    double val = 0.0;
                    if (op.areaSide == AreaAboveReference) val = std::max(0.0, f);
                    else if (op.areaSide == AreaBelowReference) val = std::max(0.0, -f);
                    else val = std::fabs(f);
                    if (havePrev)
                    {
                        const double du = p.u - prevU;
                        if (du > 1e-15)
                            ar.area += 0.5 * (prevV + val) * du;
                    }
                    prevU = p.u;
                    prevV = val;
                    havePrev = true;
                    // 记录最左/最右点
                    if (!ar.left.valid || p.u < ar.left.x) { ar.left.x = p.u; ar.left.y = p.h; ar.left.valid = true; }
                    if (!ar.right.valid || p.u > ar.right.x) { ar.right.x = p.u; ar.right.y = p.h; ar.right.valid = true; }
                }
                if (!any)
                {
                    res.status = StatusFailedToMeasure;
                    break;
                }
                // 第二遍计算最近/最远参考点（需要 |f| 比较）
                double maxAbove = -1e300, minAbove = 1e300, maxBelow = -1e300, minBelow = 1e300;
                for (const auto& p : sub)
                {
                    double ref = 0.0;
                    bool refOk = false;
                    for (const auto& l : lines)
                    {
                        double y;
                        if (!evalLineAt(l, p.u, y))
                            continue;
                        if (!refOk) { ref = y; refOk = true; }
                        else ref = (op.areaReference == 1) ? std::min(ref, y) : std::max(ref, y);
                    }
                    if (!refOk)
                        continue;
                    const double f = p.h - ref;
                    if (f > 1e-12)
                    {
                        if (f > maxAbove) { maxAbove = f; ar.farthestAbove.x = p.u; ar.farthestAbove.y = p.h; ar.farthestAbove.valid = true; }
                        if (f < minAbove) { minAbove = f; ar.closestAbove.x = p.u; ar.closestAbove.y = p.h; ar.closestAbove.valid = true; }
                    }
                    else if (f < -1e-12)
                    {
                        const double g = -f;
                        if (g > maxBelow) { maxBelow = g; ar.farthestBelow.x = p.u; ar.farthestBelow.y = p.h; ar.farthestBelow.valid = true; }
                        if (g < minBelow) { minBelow = g; ar.closestBelow.x = p.u; ar.closestBelow.y = p.h; ar.closestBelow.valid = true; }
                    }
                }
                res.area = ar;
                res.status = StatusPassed;
                break;
            }
            case OpIntersectLineLine:
            {
                OpLine l1, l2;
                int rs = resolveLine(op.input1, i, l1);
                if (rs == StatusPassed)
                    rs = resolveLine(op.input2, i, l2);
                if (rs != StatusPassed)
                {
                    res.status = rs;
                    break;
                }
                const double d1x = l1.x2 - l1.x1, d1y = l1.y2 - l1.y1;
                const double d2x = l2.x2 - l2.x1, d2y = l2.y2 - l2.y1;
                const double den = d1x * d2y - d1y * d2x;
                if (std::fabs(den) < 1e-15)
                {
                    res.status = StatusFailedToMeasure;
                    break;
                }
                const double t = ((l2.x1 - l1.x1) * d2y - (l2.y1 - l1.y1) * d2x) / den;
                res.point.x = l1.x1 + d1x * t;
                res.point.y = l1.y1 + d1y * t;
                res.point.valid = true;
                res.status = StatusPassed;
                break;
            }
            case OpPointLineSegment:
            {
                OpLine l;
                const int rs = resolveLine(op.input1, i, l);
                if (rs != StatusPassed)
                {
                    res.status = rs;
                    break;
                }
                if (op.lineSegmentPoint == LinePointEnd)
                {
                    res.point.x = l.x2; res.point.y = l.y2;
                }
                else if (op.lineSegmentPoint == LinePointMiddle)
                {
                    res.point.x = 0.5 * (l.x1 + l.x2); res.point.y = 0.5 * (l.y1 + l.y2);
                }
                else
                {
                    res.point.x = l.x1; res.point.y = l.y1;
                }
                res.point.valid = true;
                res.status = StatusPassed;
                break;
            }
            case OpLineSegmentPointPoint:
            {
                OpPoint p1, p2;
                int rs = resolvePoint(op.input1, i, p1);
                if (rs == StatusPassed)
                    rs = resolvePoint(op.input2, i, p2);
                if (rs != StatusPassed)
                {
                    res.status = rs;
                    break;
                }
                const double dx = p2.x - p1.x, dy = p2.y - p1.y;
                if (std::hypot(dx, dy) < 1e-15)
                {
                    res.status = StatusFailedToMeasure;
                    break;
                }
                res.line.x1 = p1.x; res.line.y1 = p1.y;
                res.line.x2 = p2.x; res.line.y2 = p2.y;
                res.line.angle = std::atan2(dy, dx);
                res.line.rmse = 0.0;
                res.line.valid = true;
                res.status = StatusPassed;
                break;
            }
            case OpMidpointPointPoint:
            {
                OpPoint p1, p2;
                int rs = resolvePoint(op.input1, i, p1);
                if (rs == StatusPassed)
                    rs = resolvePoint(op.input2, i, p2);
                if (rs != StatusPassed)
                {
                    res.status = rs;
                    break;
                }
                res.point.x = 0.5 * (p1.x + p2.x);
                res.point.y = 0.5 * (p1.y + p2.y);
                res.point.valid = true;
                res.status = StatusPassed;
                break;
            }
            case OpPointCircle:
            {
                OpCircle c;
                const int rs = resolveCircle(op.input1, i, c);
                if (rs != StatusPassed)
                {
                    res.status = rs;
                    break;
                }
                res.point.x = c.cx; res.point.y = c.cy;
                res.point.valid = true;
                res.status = StatusPassed;
                break;
            }
            case OpPointAreaResult:
            {
                OpArea ar;
                const int rs = resolveArea(op.input1, i, ar);
                if (rs != StatusPassed)
                {
                    res.status = rs;
                    break;
                }
                const OpPoint* sel = nullptr;
                switch (op.pointType)
                {
                case AreaPointLeft: sel = &ar.left; break;
                case AreaPointRight: sel = &ar.right; break;
                case AreaPointFarthestAbove: sel = &ar.farthestAbove; break;
                case AreaPointClosestAbove: sel = &ar.closestAbove; break;
                case AreaPointFarthestBelow: sel = &ar.farthestBelow; break;
                default: sel = &ar.closestBelow; break;
                }
                if (!sel || !sel->valid)
                {
                    res.status = StatusFeatureNotComputed;
                    break;
                }
                res.point = *sel;
                res.status = StatusPassed;
                break;
            }
            default:
                res.status = StatusFeatureNotComputed;
                break;
            }

            // ---- 公差检查 ----
            if (res.status == StatusPassed)
            {
                double prim = 0.0, sec = 0.0;
                bool hasSec = false;
                switch (op.type)
                {
                case OpExtractPoint: case OpExtractCornerV2: case OpIntersectLineLine:
                case OpPointLineSegment: case OpMidpointPointPoint: case OpNearestPoint:
                case OpPointCircle: case OpPointAreaResult:
                    prim = res.point.x; sec = res.point.y; hasSec = true;
                    break;
                case OpExtractLineSegment:
                    prim = res.line.rmse; sec = res.line.angle; hasSec = true;
                    break;
                case OpLineSegmentPointPoint:
                    prim = res.line.angle; hasSec = false;
                    break;
                case OpExtractCircleFit:
                    prim = res.circle.r; sec = res.circle.rms; hasSec = true;
                    break;
                case OpAreaLineSegments:
                    prim = res.area.area; hasSec = false;
                    break;
                default: // 距离/角度：数值结果
                    prim = res.value; hasSec = false;
                    break;
                }
                auto check = [](const Tolerance& t, double v) {
                    if (!t.enabled)
                        return true;
                    return v >= t.min - 1e-12 && v <= t.max + 1e-12;
                };
                if (!check(op.tol[0], prim) || (hasSec && !check(op.tol[1], sec)))
                    res.status = StatusFailedTolerance;
            }
        }

        // ---- 6) 写出输出终端 ----
        out["Output"] = FPointCloudPtr(slabOut);
        out["OutputProfile"] = FPointCloudPtr(profCloud);
        out["CuttingPlane"] = cloudutil::makePlanePtr(cutPlane);

        int passed = 0;
        for (int i = 0; i < opCount; ++i)
        {
            const Operator& op = m_operators[static_cast<size_t>(i)];
            const OpResult& res = m_results[static_cast<size_t>(i)];
            if (res.status == StatusPassed)
                ++passed;
            double prim = 0.0, sec = 0.0;
            switch (op.type)
            {
            case OpExtractPoint: case OpExtractCornerV2: case OpIntersectLineLine:
            case OpPointLineSegment: case OpMidpointPointPoint: case OpNearestPoint:
            case OpPointCircle: case OpPointAreaResult:
                prim = res.point.x; sec = res.point.y;
                break;
            case OpExtractLineSegment:
                prim = res.line.rmse; sec = res.line.angle;
                break;
            case OpLineSegmentPointPoint:
                prim = res.line.angle;
                sec = std::hypot(res.line.x2 - res.line.x1, res.line.y2 - res.line.y1);
                break;
            case OpExtractCircleFit:
                prim = res.circle.r; sec = res.circle.rms;
                break;
            case OpAreaLineSegments:
                prim = res.area.area;
                break;
            default:
                prim = res.value;
                break;
            }
            out[termNames[static_cast<size_t>(i)]] = prim;
            if (operatorHasSecondary(op.type))
                out[termNames[static_cast<size_t>(i)] + ".Y"] = sec;
            out[termNames[static_cast<size_t>(i)] + ".Status"] = res.status;
        }

        // ---- 7) 只读结果图形：切割平面 + 状态标签 ----
        m_resPlane->setNumber("nx", cutPlane.nx);
        m_resPlane->setNumber("ny", cutPlane.ny);
        m_resPlane->setNumber("nz", cutPlane.nz);
        m_resPlane->setNumber("d", -cutPlane.offset);
        m_resPlane->visible = true;
        m_resPlane->readOnly = true;
        // 标签放在轮廓中点上方
        const ProfPt& mid = prof[prof.size() / 2];
        m_resLabel->setNumber("centerX", cx + mid.u * ux);
        m_resLabel->setNumber("centerY", cy + mid.u * uy);
        m_resLabel->setNumber("centerZ", mid.h + 0.005);
        char buf[160];
        std::snprintf(buf, sizeof(buf), "截面轮廓 %d 点 / 算子 %d 通过 %d", static_cast<int>(prof.size()), opCount, passed);
        m_resLabel->setString("text", buf);
        m_resLabel->visible = true;
        m_resLabel->readOnly = true;
        m_hasResult = true;
        return ToolResult::ToolOk;
    }
    catch (const std::exception& e)
    {
        m_lastError = std::string("截面分析失败：") + cloudutil::trimError(e.what());
        return ToolResult::ToolError;
    }
}

void PointCloudSectionTool::LoadParam(std::string) {}
void PointCloudSectionTool::SaveParam(std::string) {}

static void writeOperatorJson(FJsonObject& o, const PointCloudSectionTool::Operator& op)
{
    o["type"] = op.type;
    o["name"] = op.name;
    o["regionCenterX"] = op.regionCenterX;
    o["regionCenterY"] = op.regionCenterY;
    o["regionSideX"] = op.regionSideX;
    o["regionSideY"] = op.regionSideY;
    o["regionRotationDeg"] = op.regionRotationDeg;
    o["input1"] = op.input1;
    o["input2"] = op.input2;
    o["pointType"] = op.pointType;
    o["directionMode"] = op.directionMode;
    o["directionAngle"] = op.directionAngle;
    o["lineSegmentDirection"] = op.lineSegmentDirection;
    o["cornerType"] = op.cornerType;
    o["lineFitLength"] = op.lineFitLength;
    o["lineFitSpacing"] = op.lineFitSpacing;
    o["minCornerAngle"] = op.minCornerAngle;
    o["maxCornerAngle"] = op.maxCornerAngle;
    o["cornerIndex"] = op.cornerIndex;
    o["sortType"] = op.sortType;
    o["maxGapToFill"] = op.maxGapToFill;
    o["stopLineFitAtGap"] = op.stopLineFitAtGap;
    o["distanceType"] = op.distanceType;
    o["nearestType"] = op.nearestType;
    o["lineSegmentPoint"] = op.lineSegmentPoint;
    o["supplementaryAngle"] = op.supplementaryAngle;
    o["lineSegmentNames"] = op.lineSegmentNames;
    o["areaReference"] = op.areaReference;
    o["areaSide"] = op.areaSide;
    o["areaHeightThreshold"] = op.areaHeightThreshold;
    o["areaMaxFillLength"] = op.areaMaxFillLength;
    o["tol0Enabled"] = op.tol[0].enabled;
    o["tol0Min"] = op.tol[0].min;
    o["tol0Max"] = op.tol[0].max;
    o["tol1Enabled"] = op.tol[1].enabled;
    o["tol1Min"] = op.tol[1].min;
    o["tol1Max"] = op.tol[1].max;
    o["combineGraphicsEnabled"] = op.combineGraphicsEnabled;
    o["inputGraphicsEnabled"] = op.inputGraphicsEnabled;
    o["outputGraphicsEnabled"] = op.outputGraphicsEnabled;
}

static PointCloudSectionTool::Operator readOperatorJson(const FJsonObject& o)
{
    PointCloudSectionTool::Operator op;
    op.type = o["type"].toInt(op.type);
    op.name = o["name"].toString(FString(op.name)).toStdString();
    op.regionCenterX = o["regionCenterX"].toDouble(op.regionCenterX);
    op.regionCenterY = o["regionCenterY"].toDouble(op.regionCenterY);
    op.regionSideX = o["regionSideX"].toDouble(op.regionSideX);
    op.regionSideY = o["regionSideY"].toDouble(op.regionSideY);
    op.regionRotationDeg = o["regionRotationDeg"].toDouble(op.regionRotationDeg);
    op.input1 = o["input1"].toString().toStdString();
    op.input2 = o["input2"].toString().toStdString();
    op.pointType = o["pointType"].toInt(op.pointType);
    op.directionMode = o["directionMode"].toInt(op.directionMode);
    op.directionAngle = o["directionAngle"].toDouble(op.directionAngle);
    op.lineSegmentDirection = o["lineSegmentDirection"].toInt(op.lineSegmentDirection);
    op.cornerType = o["cornerType"].toInt(op.cornerType);
    op.lineFitLength = o["lineFitLength"].toDouble(op.lineFitLength);
    op.lineFitSpacing = o["lineFitSpacing"].toDouble(op.lineFitSpacing);
    op.minCornerAngle = o["minCornerAngle"].toDouble(op.minCornerAngle);
    op.maxCornerAngle = o["maxCornerAngle"].toDouble(op.maxCornerAngle);
    op.cornerIndex = o["cornerIndex"].toInt(op.cornerIndex);
    op.sortType = o["sortType"].toInt(op.sortType);
    op.maxGapToFill = o["maxGapToFill"].toDouble(op.maxGapToFill);
    op.stopLineFitAtGap = o["stopLineFitAtGap"].toBool(op.stopLineFitAtGap);
    op.distanceType = o["distanceType"].toInt(op.distanceType);
    op.nearestType = o["nearestType"].toInt(op.nearestType);
    op.lineSegmentPoint = o["lineSegmentPoint"].toInt(op.lineSegmentPoint);
    op.supplementaryAngle = o["supplementaryAngle"].toBool(op.supplementaryAngle);
    op.lineSegmentNames = o["lineSegmentNames"].toString().toStdString();
    op.areaReference = o["areaReference"].toInt(op.areaReference);
    op.areaSide = o["areaSide"].toInt(op.areaSide);
    op.areaHeightThreshold = o["areaHeightThreshold"].toDouble(op.areaHeightThreshold);
    op.areaMaxFillLength = o["areaMaxFillLength"].toDouble(op.areaMaxFillLength);
    op.tol[0].enabled = o["tol0Enabled"].toBool(op.tol[0].enabled);
    op.tol[0].min = o["tol0Min"].toDouble(op.tol[0].min);
    op.tol[0].max = o["tol0Max"].toDouble(op.tol[0].max);
    op.tol[1].enabled = o["tol1Enabled"].toBool(op.tol[1].enabled);
    op.tol[1].min = o["tol1Min"].toDouble(op.tol[1].min);
    op.tol[1].max = o["tol1Max"].toDouble(op.tol[1].max);
    op.combineGraphicsEnabled = o["combineGraphicsEnabled"].toBool(op.combineGraphicsEnabled);
    op.inputGraphicsEnabled = o["inputGraphicsEnabled"].toBool(op.inputGraphicsEnabled);
    op.outputGraphicsEnabled = o["outputGraphicsEnabled"].toBool(op.outputGraphicsEnabled);
    return op;
}

std::string PointCloudSectionTool::SaveParamsToJson() const
{
    FJsonObject o;
    o["profileRegionShape"] = m_profileRegionShape;
    o["profileCenterX"] = profileCenterX();
    o["profileCenterY"] = profileCenterY();
    o["profileSideXLength"] = profileSideX();
    o["profileSideYLength"] = profileSideY();
    o["profileRotation"] = profileRotation();
    o["profileDefaultSpaceName"] = m_profileDefaultSpace;
    o["useInputProfile"] = m_useInputProfile;
    o["profileSpaceSelection"] = m_spaceSelection;
    o["profileExistingSpaceName"] = m_existingSpace;
    o["profileNewSpaceName"] = m_newSpace;
    o["pinRegions"] = m_pinRegions;
    o["profileSpaceOffsetX"] = m_spaceOffsetX;
    o["profileSpaceOffsetY"] = m_spaceOffsetY;
    o["profileSpaceRotationDeg"] = m_spaceRotationDeg;

    std::vector<FJsonValue> ops;
    for (const auto& op : m_operators)
    {
        FJsonObject oo;
        writeOperatorJson(oo, op);
        ops.push_back(FJsonValue(oo));
    }
    o["operators"] = FJsonValue(ops);
    return FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
}

void PointCloudSectionTool::LoadParamsFromJson(const std::string& json)
{
    const FJsonObject o = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();
    m_profileRegionShape = o["profileRegionShape"].toInt(m_profileRegionShape);
    setProfileCenterX(o["profileCenterX"].toDouble(profileCenterX()));
    setProfileCenterY(o["profileCenterY"].toDouble(profileCenterY()));
    setProfileSideX(o["profileSideXLength"].toDouble(profileSideX()));
    setProfileSideY(o["profileSideYLength"].toDouble(profileSideY()));
    setProfileRotation(o["profileRotation"].toDouble(profileRotation()));
    m_profileDefaultSpace = o["profileDefaultSpaceName"].toString(FString(m_profileDefaultSpace)).toStdString();
    m_useInputProfile = o["useInputProfile"].toBool(m_useInputProfile);
    m_spaceSelection = o["profileSpaceSelection"].toInt(m_spaceSelection);
    m_existingSpace = o["profileExistingSpaceName"].toString().toStdString();
    m_newSpace = o["profileNewSpaceName"].toString().toStdString();
    m_pinRegions = o["pinRegions"].toBool(m_pinRegions);
    m_spaceOffsetX = o["profileSpaceOffsetX"].toDouble(m_spaceOffsetX);
    m_spaceOffsetY = o["profileSpaceOffsetY"].toDouble(m_spaceOffsetY);
    m_spaceRotationDeg = o["profileSpaceRotationDeg"].toDouble(m_spaceRotationDeg);

    m_operators.clear();
    const FJsonValue opsVal = o["operators"];
    if (opsVal.isArray())
    {
        for (const FJsonValue& v : opsVal.rawArray())
            m_operators.push_back(readOperatorJson(v.toObject()));
    }
    m_results.assign(m_operators.size(), OpResult());
}

VF_REGISTER_TOOL_ICON(PointCloudSectionTool, "PointCloudSectionTool", "截面分析", "3D", "cross-section");
