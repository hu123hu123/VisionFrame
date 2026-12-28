#include "Frame2DGraphic.h"
#include "FJson.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr double kPi = 3.14159265358979323846;

inline double d2r(double d) { return d * kPi / 180.0; }
inline double r2d(double r) { return r * 180.0 / kPi; }
inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

// 绕原点旋转（角度为度，图像坐标 y 向下：正角在屏幕上是顺时针）
inline void rot(double deg, double x, double y, double& ox, double& oy)
{
    const double a = d2r(deg);
    const double c = std::cos(a), s = std::sin(a);
    ox = c * x - s * y;
    oy = s * x + c * y;
}

inline void invRot(double deg, double x, double y, double& ox, double& oy)
{
    rot(-deg, x, y, ox, oy);
}

void pushPt(std::vector<double>& v, double x, double y)
{
    v.push_back(x);
    v.push_back(y);
}

// 矩形局部坐标（含倾斜）转世界坐标
void rectLocalToWorld(const Frame2DGraphicBase& g, double lx, double ly, double& wx, double& wy)
{
    const double ox = g.getNumber("originX");
    const double oy = g.getNumber("originY");
    const double skew = g.getNumber("skew");
    const double rx = lx + std::tan(d2r(skew)) * ly;
    double rx2 = 0, ry2 = 0;
    rot(g.getNumber("rotation"), rx, ly, rx2, ry2);
    wx = ox + rx2;
    wy = oy + ry2;
}

// 世界坐标转矩形局部（去旋转 + 去倾斜）
void rectWorldToLocal(const Frame2DGraphicBase& g, double wx, double wy, double& lx, double& ly)
{
    const double ox = g.getNumber("originX");
    const double oy = g.getNumber("originY");
    double rx = 0, ry = 0;
    invRot(g.getNumber("rotation"), wx - ox, wy - oy, rx, ry);
    ly = ry;
    lx = rx - std::tan(d2r(g.getNumber("skew"))) * ry;
}

} // namespace

// =============================================================================
// 基类
// =============================================================================
Frame2DGraphicBase::~Frame2DGraphicBase() = default;

void Frame2DGraphicBase::addProp(const std::string& id, const std::string& label,
                                 FrameGraphicPropType type, double min, double max, double step,
                                 const std::string& unit, bool readOnly)
{
    FrameGraphicProperty p;
    p.id = id;
    p.label = label;
    p.type = type;
    p.min = min;
    p.max = max;
    p.step = step;
    p.unit = unit;
    p.readOnly = readOnly;
    m_props.push_back(p);
}

void Frame2DGraphicBase::addEnumProp(const std::string& id, const std::string& label,
                                     const std::vector<std::string>& names)
{
    FrameGraphicProperty p;
    p.id = id;
    p.label = label;
    p.type = FrameGraphicPropType::Enum;
    p.enumNames = names;
    m_props.push_back(p);
}

double Frame2DGraphicBase::getNumber(const std::string& id) const
{
    const auto it = m_num.find(id);
    return it == m_num.end() ? 0.0 : it->second;
}

void Frame2DGraphicBase::setNumber(const std::string& id, double v)
{
    m_num[id] = v;
}

bool Frame2DGraphicBase::getBool(const std::string& id) const
{
    return getNumber(id) != 0.0;
}

void Frame2DGraphicBase::setBool(const std::string& id, bool v)
{
    m_num[id] = v ? 1.0 : 0.0;
}

std::string Frame2DGraphicBase::getString(const std::string& id) const
{
    return id == "text" ? m_text : std::string();
}

void Frame2DGraphicBase::setString(const std::string& id, const std::string& v)
{
    if (id == "text")
        m_text = v;
}

std::vector<double> Frame2DGraphicBase::getDoubles(const std::string& id) const
{
    const auto it = m_arr.find(id);
    return it == m_arr.end() ? std::vector<double>() : it->second;
}

void Frame2DGraphicBase::setDoubles(const std::string& id, const std::vector<double>& v)
{
    m_arr[id] = v;
}

void Frame2DGraphicBase::fitToImage(int imgW, int imgH)
{
    (void)imgW;
    (void)imgH;
}

void Frame2DGraphicBase::centerToImage(int imgW, int imgH)
{
    (void)imgW;
    (void)imgH;
}

std::string Frame2DGraphicBase::toJson() const
{
    FJsonObject root;
    root["type"] = FString(typeName());

    std::map<std::string, bool> readonly;
    for (const auto& p : m_props)
        if (p.readOnly)
            readonly[p.id] = true;

    FJsonObject nums;
    for (const auto& kv : m_num)
        if (!readonly.count(kv.first))
            nums[kv.first] = kv.second;
    root["nums"] = nums;
    if (!m_text.empty())
        root["text"] = FString(m_text);

    if (!m_arr.empty())
    {
        FJsonObject arrs;
        for (const auto& kv : m_arr)
        {
            std::vector<FJsonValue> vals;
            for (double v : kv.second)
                vals.push_back(FJsonValue(v));
            arrs[kv.first] = FJsonValue(vals);
        }
        root["arr"] = arrs;
    }
    root["color"] = color;
    root["lineWidth"] = lineWidth;
    root["filled"] = filled;
    root["visible"] = visible;
    return FJsonDocument(root).toJson(FJsonDocument::Compact).toStdString();
}

bool Frame2DGraphicBase::fromJson(const std::string& json)
{
    const FJsonObject root = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();
    if (root.isEmpty())
        return false;
    if (const std::string t = root["type"].toString().toStdString(); !t.empty() && t != typeName())
        return false;

    const FJsonObject nums = root["nums"].toObject();
    for (const auto& kv : nums.members())
        m_num[kv.first] = kv.second.toDouble();
    if (root.contains("text"))
        m_text = root["text"].toString().toStdString();
    const FJsonObject arrs = root["arr"].toObject();
    for (const auto& kv : arrs.members())
    {
        std::vector<double> vals;
        for (const auto& v : kv.second.rawArray())
            vals.push_back(v.toDouble());
        m_arr[kv.first] = vals;
    }
    if (root.contains("color")) color = root["color"].toInt(color);
    if (root.contains("lineWidth")) lineWidth = root["lineWidth"].toDouble(lineWidth);
    if (root.contains("filled")) filled = root["filled"].toBool(filled);
    if (root.contains("visible")) visible = root["visible"].toBool(visible);
    return true;
}

void Frame2DGraphicBase::copyFrom(const Frame2DGraphicBase& other)
{
    m_num = other.m_num;
    m_text = other.m_text;
    m_arr = other.m_arr;
    color = other.color;
    lineWidth = other.lineWidth;
    filled = other.filled;
    visible = other.visible;
    readOnly = other.readOnly;
}

std::unique_ptr<Frame2DGraphicBase> Frame2DGraphicBase::clone() const
{
    std::unique_ptr<Frame2DGraphicBase> c = Frame2DGraphicFactory::create(typeName());
    if (c)
        c->copyFrom(*this);
    return c;
}

// =============================================================================
// Rect / RotatedRect
// =============================================================================
Frame2DGraphicRect::Frame2DGraphicRect()
{
    addProp("originX", "原点 X", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    addProp("originY", "原点 Y", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    addProp("sizeX", "边长 X", FrameGraphicPropType::Double, 1.0, 1e9, 1.0, "px");
    addProp("sizeY", "边长 Y", FrameGraphicPropType::Double, 1.0, 1e9, 1.0, "px");
    addProp("rotation", "旋转", FrameGraphicPropType::Double, -360.0, 360.0, 1.0, "deg");
    addProp("skew", "倾斜", FrameGraphicPropType::Double, -85.0, 85.0, 1.0, "deg");
    m_num["originX"] = 40.0;
    m_num["originY"] = 40.0;
    m_num["sizeX"] = 120.0;
    m_num["sizeY"] = 80.0;
    m_num["rotation"] = 0.0;
    m_num["skew"] = 0.0;
}

std::vector<double> Frame2DGraphicRect::outline() const
{
    const double sx = std::max(1.0, getNumber("sizeX"));
    const double sy = std::max(1.0, getNumber("sizeY"));
    std::vector<double> pts;
    const double cs[4][2] = { { 0, 0 }, { sx, 0 }, { sx, sy }, { 0, sy } };
    for (int i = 0; i < 4; ++i)
    {
        double x = 0, y = 0;
        rectLocalToWorld(*this, cs[i][0], cs[i][1], x, y);
        pushPt(pts, x, y);
    }
    return pts;
}

std::vector<double> Frame2DGraphicRect::handles() const
{
    return outline();
}

void Frame2DGraphicRect::moveHandle(int index, double x, double y)
{
    if (index < 0 || index > 3)
        return;
    const double sx = std::max(1.0, getNumber("sizeX"));
    const double sy = std::max(1.0, getNumber("sizeY"));
    const double ox = getNumber("originX");
    const double oy = getNumber("originY");

    double lx = 0, ly = 0;
    rectWorldToLocal(*this, x, y, lx, ly);
    // 对角点固定（局部坐标）
    const double tx = (index == 0 || index == 3) ? sx : 0.0;
    const double ty = (index == 0 || index == 1) ? sy : 0.0;
    const double nx0 = std::min(lx, tx), nx1 = std::max(lx, tx);
    const double ny0 = std::min(ly, ty), ny1 = std::max(ly, ty);
    const double nsx = std::max(1.0, nx1 - nx0);
    const double nsy = std::max(1.0, ny1 - ny0);

    // 新左上角（局部）换算回世界坐标作为新原点
    const double skew = getNumber("skew");
    const double lox = nx0 + std::tan(d2r(skew)) * ny0;
    double wx = 0, wy = 0;
    rot(getNumber("rotation"), lox, ny0, wx, wy);
    setNumber("originX", ox + wx);
    setNumber("originY", oy + wy);
    setNumber("sizeX", nsx);
    setNumber("sizeY", nsy);
}

void Frame2DGraphicRect::translate(double dx, double dy)
{
    setNumber("originX", getNumber("originX") + dx);
    setNumber("originY", getNumber("originY") + dy);
}

void Frame2DGraphicRect::fitToImage(int imgW, int imgH)
{
    const double sx = imgW * 0.8;
    const double sy = imgH * 0.8;
    setNumber("sizeX", std::max(1.0, sx));
    setNumber("sizeY", std::max(1.0, sy));
    centerToImage(imgW, imgH);
}

void Frame2DGraphicRect::centerToImage(int imgW, int imgH)
{
    const double sx = std::max(1.0, getNumber("sizeX"));
    const double sy = std::max(1.0, getNumber("sizeY"));
    setNumber("originX", (imgW - sx) * 0.5);
    setNumber("originY", (imgH - sy) * 0.5);
}

Frame2DGraphicRotatedRect::Frame2DGraphicRotatedRect() : Frame2DGraphicRect()
{
    m_num["rotation"] = 0.0;
}

// =============================================================================
// Circle
// =============================================================================
Frame2DGraphicCircle::Frame2DGraphicCircle()
{
    addProp("originX", "原点 X", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    addProp("originY", "原点 Y", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    addProp("radius", "半径", FrameGraphicPropType::Double, 1.0, 1e9, 1.0, "px");
    m_num["originX"] = 160.0;
    m_num["originY"] = 120.0;
    m_num["radius"] = 50.0;
}

std::vector<double> Frame2DGraphicCircle::outline() const
{
    const double cx = getNumber("originX");
    const double cy = getNumber("originY");
    const double r = std::max(1.0, getNumber("radius"));
    std::vector<double> pts;
    const int n = 48;
    for (int i = 0; i < n; ++i)
    {
        const double a = 2.0 * kPi * i / n;
        pushPt(pts, cx + r * std::cos(a), cy + r * std::sin(a));
    }
    return pts;
}

std::vector<double> Frame2DGraphicCircle::handles() const
{
    const double cx = getNumber("originX");
    const double cy = getNumber("originY");
    const double r = std::max(1.0, getNumber("radius"));
    return { cx + r, cy, cx, cy - r, cx - r, cy, cx, cy + r };
}

void Frame2DGraphicCircle::moveHandle(int index, double x, double y)
{
    if (index < 0 || index > 3)
        return;
    const double cx = getNumber("originX");
    const double cy = getNumber("originY");
    setNumber("radius", std::max(1.0, std::hypot(x - cx, y - cy)));
}

void Frame2DGraphicCircle::translate(double dx, double dy)
{
    setNumber("originX", getNumber("originX") + dx);
    setNumber("originY", getNumber("originY") + dy);
}

void Frame2DGraphicCircle::fitToImage(int imgW, int imgH)
{
    centerToImage(imgW, imgH);
    setNumber("radius", std::max(1.0, std::min(imgW, imgH) * 0.35));
}

void Frame2DGraphicCircle::centerToImage(int imgW, int imgH)
{
    setNumber("originX", imgW * 0.5);
    setNumber("originY", imgH * 0.5);
}

// =============================================================================
// Ellipse
// =============================================================================
Frame2DGraphicEllipse::Frame2DGraphicEllipse()
{
    addProp("originX", "原点 X", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    addProp("originY", "原点 Y", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    addProp("sizeX", "长轴", FrameGraphicPropType::Double, 1.0, 1e9, 1.0, "px");
    addProp("sizeY", "短轴", FrameGraphicPropType::Double, 1.0, 1e9, 1.0, "px");
    addProp("rotation", "旋转", FrameGraphicPropType::Double, -360.0, 360.0, 1.0, "deg");
    m_num["originX"] = 160.0;
    m_num["originY"] = 120.0;
    m_num["sizeX"] = 140.0;
    m_num["sizeY"] = 90.0;
    m_num["rotation"] = 0.0;
}

std::vector<double> Frame2DGraphicEllipse::outline() const
{
    const double cx = getNumber("originX");
    const double cy = getNumber("originY");
    const double rx = std::max(0.5, getNumber("sizeX") * 0.5);
    const double ry = std::max(0.5, getNumber("sizeY") * 0.5);
    const double a = getNumber("rotation");
    std::vector<double> pts;
    const int n = 48;
    for (int i = 0; i < n; ++i)
    {
        const double t = 2.0 * kPi * i / n;
        double x = 0, y = 0;
        rot(a, rx * std::cos(t), ry * std::sin(t), x, y);
        pushPt(pts, cx + x, cy + y);
    }
    return pts;
}

std::vector<double> Frame2DGraphicEllipse::handles() const
{
    const double cx = getNumber("originX");
    const double cy = getNumber("originY");
    const double rx = std::max(0.5, getNumber("sizeX") * 0.5);
    const double ry = std::max(0.5, getNumber("sizeY") * 0.5);
    const double a = getNumber("rotation");
    double x0 = 0, y0 = 0;
    rot(a, rx, 0, x0, y0);
    double x1 = 0, y1 = 0;
    rot(a, 0, ry, x1, y1);
    return { cx + x0, cy + y0, cx - x0, cy - y0, cx + x1, cy + y1, cx - x1, cy - y1 };
}

void Frame2DGraphicEllipse::moveHandle(int index, double x, double y)
{
    if (index < 0 || index > 3)
        return;
    const double cx = getNumber("originX");
    const double cy = getNumber("originY");
    double lx = 0, ly = 0;
    invRot(getNumber("rotation"), x - cx, y - cy, lx, ly);
    if (index <= 1)
        setNumber("sizeX", std::max(1.0, 2.0 * std::fabs(lx)));
    else
        setNumber("sizeY", std::max(1.0, 2.0 * std::fabs(ly)));
}

void Frame2DGraphicEllipse::translate(double dx, double dy)
{
    setNumber("originX", getNumber("originX") + dx);
    setNumber("originY", getNumber("originY") + dy);
}

void Frame2DGraphicEllipse::fitToImage(int imgW, int imgH)
{
    centerToImage(imgW, imgH);
    setNumber("sizeX", std::max(1.0, imgW * 0.7));
    setNumber("sizeY", std::max(1.0, imgH * 0.7));
}

void Frame2DGraphicEllipse::centerToImage(int imgW, int imgH)
{
    setNumber("originX", imgW * 0.5);
    setNumber("originY", imgH * 0.5);
}

// =============================================================================
// Line
// =============================================================================
Frame2DGraphicLine::Frame2DGraphicLine()
{
    addProp("x1", "起点 X", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    addProp("y1", "起点 Y", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    addProp("x2", "终点 X", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    addProp("y2", "终点 Y", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    m_num["x1"] = 40.0;
    m_num["y1"] = 40.0;
    m_num["x2"] = 200.0;
    m_num["y2"] = 120.0;
}

std::vector<double> Frame2DGraphicLine::outline() const
{
    return { getNumber("x1"), getNumber("y1"), getNumber("x2"), getNumber("y2") };
}

std::vector<double> Frame2DGraphicLine::handles() const
{
    return outline();
}

void Frame2DGraphicLine::moveHandle(int index, double x, double y)
{
    if (index == 0) { setNumber("x1", x); setNumber("y1", y); }
    else if (index == 1) { setNumber("x2", x); setNumber("y2", y); }
}

void Frame2DGraphicLine::translate(double dx, double dy)
{
    setNumber("x1", getNumber("x1") + dx);
    setNumber("y1", getNumber("y1") + dy);
    setNumber("x2", getNumber("x2") + dx);
    setNumber("y2", getNumber("y2") + dy);
}

// =============================================================================
// Polyline
// =============================================================================
Frame2DGraphicPolyline::Frame2DGraphicPolyline()
{
    addProp("closed", "闭合", FrameGraphicPropType::Bool);
    m_arr["points"] = { 40, 40, 160, 40, 160, 120, 40, 120 };
}

std::vector<double> Frame2DGraphicPolyline::outline() const
{
    return getDoubles("points");
}

std::vector<double> Frame2DGraphicPolyline::handles() const
{
    return getDoubles("points");
}

void Frame2DGraphicPolyline::moveHandle(int index, double x, double y)
{
    std::vector<double> pts = getDoubles("points");
    if (index < 0 || index * 2 + 1 >= static_cast<int>(pts.size()))
        return;
    pts[index * 2] = x;
    pts[index * 2 + 1] = y;
    setDoubles("points", pts);
}

void Frame2DGraphicPolyline::translate(double dx, double dy)
{
    std::vector<double> pts = getDoubles("points");
    for (size_t i = 0; i + 1 < pts.size(); i += 2)
    {
        pts[i] += dx;
        pts[i + 1] += dy;
    }
    setDoubles("points", pts);
}

// =============================================================================
// Point
// =============================================================================
Frame2DGraphicPoint::Frame2DGraphicPoint()
{
    addProp("originX", "原点 X", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    addProp("originY", "原点 Y", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    m_num["originX"] = 160.0;
    m_num["originY"] = 120.0;
}

std::vector<double> Frame2DGraphicPoint::outline() const
{
    return { getNumber("originX"), getNumber("originY") };
}

std::vector<double> Frame2DGraphicPoint::handles() const
{
    return { getNumber("originX"), getNumber("originY") };
}

void Frame2DGraphicPoint::moveHandle(int index, double x, double y)
{
    if (index == 0)
    {
        setNumber("originX", x);
        setNumber("originY", y);
    }
}

void Frame2DGraphicPoint::translate(double dx, double dy)
{
    setNumber("originX", getNumber("originX") + dx);
    setNumber("originY", getNumber("originY") + dy);
}

// =============================================================================
// Arc
// =============================================================================
Frame2DGraphicArc::Frame2DGraphicArc()
{
    addProp("originX", "中心 X", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    addProp("originY", "中心 Y", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    addProp("sizeX", "长轴", FrameGraphicPropType::Double, 1.0, 1e9, 1.0, "px");
    addProp("sizeY", "短轴", FrameGraphicPropType::Double, 1.0, 1e9, 1.0, "px");
    addProp("startAngle", "起始角", FrameGraphicPropType::Double, -360.0, 360.0, 1.0, "deg");
    addProp("sweepAngle", "扫掠角", FrameGraphicPropType::Double, -360.0, 360.0, 1.0, "deg");
    m_num["originX"] = 160.0;
    m_num["originY"] = 120.0;
    m_num["sizeX"] = 120.0;
    m_num["sizeY"] = 120.0;
    m_num["startAngle"] = 0.0;
    m_num["sweepAngle"] = 180.0;
}

std::vector<double> Frame2DGraphicArc::outline() const
{
    const double cx = getNumber("originX");
    const double cy = getNumber("originY");
    const double rx = std::max(0.5, getNumber("sizeX") * 0.5);
    const double ry = std::max(0.5, getNumber("sizeY") * 0.5);
    const double a0 = getNumber("startAngle");
    const double sw = getNumber("sweepAngle");
    const int n = 36;
    std::vector<double> pts;
    for (int i = 0; i <= n; ++i)
    {
        const double a = d2r(a0 + sw * i / n);
        pushPt(pts, cx + rx * std::cos(a), cy + ry * std::sin(a));
    }
    return pts;
}

std::vector<double> Frame2DGraphicArc::handles() const
{
    const double cx = getNumber("originX");
    const double cy = getNumber("originY");
    const double rx = std::max(0.5, getNumber("sizeX") * 0.5);
    const double ry = std::max(0.5, getNumber("sizeY") * 0.5);
    const double a0 = d2r(getNumber("startAngle"));
    const double a1 = d2r(getNumber("startAngle") + getNumber("sweepAngle"));
    return { cx, cy, cx + rx * std::cos(a0), cy + ry * std::sin(a0),
             cx + rx * std::cos(a1), cy + ry * std::sin(a1) };
}

void Frame2DGraphicArc::moveHandle(int index, double x, double y)
{
    const double cx = getNumber("originX");
    const double cy = getNumber("originY");
    if (index == 0)
    {
        translate(x - cx, y - cy);
        return;
    }
    const double rx = std::max(1.0, std::fabs(x - cx) * 2.0);
    const double ry = std::max(1.0, std::fabs(y - cy) * 2.0);
    setNumber("sizeX", rx);
    setNumber("sizeY", ry);
}

void Frame2DGraphicArc::translate(double dx, double dy)
{
    setNumber("originX", getNumber("originX") + dx);
    setNumber("originY", getNumber("originY") + dy);
}

// =============================================================================
// Label
// =============================================================================
Frame2DGraphicLabel::Frame2DGraphicLabel()
{
    addProp("originX", "原点 X", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    addProp("originY", "原点 Y", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    addProp("fontSize", "字号", FrameGraphicPropType::Int, 6.0, 200.0, 1.0, "px");
    addProp("background", "背景框", FrameGraphicPropType::Bool);
    addProp("text", "文本", FrameGraphicPropType::String);
    m_num["originX"] = 60.0;
    m_num["originY"] = 40.0;
    m_num["fontSize"] = 16.0;
    m_num["background"] = 0.0;
    m_text = "标签";
}

std::vector<double> Frame2DGraphicLabel::handles() const
{
    return { getNumber("originX"), getNumber("originY") };
}

void Frame2DGraphicLabel::moveHandle(int index, double x, double y)
{
    if (index == 0)
    {
        setNumber("originX", x);
        setNumber("originY", y);
    }
}

void Frame2DGraphicLabel::translate(double dx, double dy)
{
    setNumber("originX", getNumber("originX") + dx);
    setNumber("originY", getNumber("originY") + dy);
}

void Frame2DGraphicLabel::centerToImage(int imgW, int imgH)
{
    setNumber("originX", imgW * 0.5);
    setNumber("originY", imgH * 0.5);
}

// =============================================================================
// LineCaliper
// =============================================================================
Frame2DGraphicLineCaliper::Frame2DGraphicLineCaliper()
{
    addProp("originX", "中心 X", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    addProp("originY", "中心 Y", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    addProp("sizeX", "搜索长度", FrameGraphicPropType::Double, 4.0, 1e9, 1.0, "px");
    addProp("sizeY", "搜索深度", FrameGraphicPropType::Double, 2.0, 1e9, 1.0, "px");
    addProp("rotation", "方向角", FrameGraphicPropType::Double, -180.0, 180.0, 1.0, "deg");
    addProp("teeth", "卡齿数", FrameGraphicPropType::Int, 2.0, 200.0, 1.0);
    addEnumProp("polarity", "边缘极性", { "任意", "由暗到亮", "由亮到暗" });
    addProp("edgeThreshold", "边缘阈值", FrameGraphicPropType::Double, 0.0, 255.0, 1.0);
    addEnumProp("edgeSelect", "边缘选择", { "第一个", "最后一个", "最强" });

    addProp("edgeCount", "有效边点数", FrameGraphicPropType::ReadOnly, 0, 1e6, 1, "", true);
    addProp("fitAngle", "拟合角度", FrameGraphicPropType::ReadOnly, -180, 180, 0.01, "deg", true);
    addProp("fitOffset", "拟合偏移", FrameGraphicPropType::ReadOnly, -1e9, 1e9, 0.01, "px", true);

    m_num["originX"] = 160.0;
    m_num["originY"] = 140.0;
    m_num["sizeX"] = 140.0;
    m_num["sizeY"] = 40.0;
    m_num["rotation"] = 0.0;
    m_num["teeth"] = 12.0;
    m_num["polarity"] = 0.0;
    m_num["edgeThreshold"] = 20.0;
    m_num["edgeSelect"] = 0.0;
}

std::vector<double> Frame2DGraphicLineCaliper::outline() const
{
    const double cx = getNumber("originX");
    const double cy = getNumber("originY");
    const double sx = std::max(4.0, getNumber("sizeX"));
    const double sy = std::max(2.0, getNumber("sizeY"));
    const double a = getNumber("rotation");
    const double lc[4][2] = { { -sx / 2, -sy / 2 }, { sx / 2, -sy / 2 }, { sx / 2, sy / 2 }, { -sx / 2, sy / 2 } };
    std::vector<double> pts;
    for (int i = 0; i < 4; ++i)
    {
        double x = 0, y = 0;
        rot(a, lc[i][0], lc[i][1], x, y);
        pushPt(pts, cx + x, cy + y);
    }
    return pts;
}

std::vector<double> Frame2DGraphicLineCaliper::handles() const
{
    return outline();
}

void Frame2DGraphicLineCaliper::moveHandle(int index, double x, double y)
{
    if (index < 0 || index > 3)
        return;
    const double cx = getNumber("originX");
    const double cy = getNumber("originY");
    const double sx = std::max(4.0, getNumber("sizeX"));
    const double sy = std::max(2.0, getNumber("sizeY"));
    const double a = getNumber("rotation");

    double lx = 0, ly = 0;
    invRot(a, x - cx, y - cy, lx, ly);
    const double ox = (index == 0 || index == 3) ? sx / 2 : -sx / 2;
    const double oy = (index == 0 || index == 1) ? sy / 2 : -sy / 2;
    const double nx0 = std::min(lx, ox), nx1 = std::max(lx, ox);
    const double ny0 = std::min(ly, oy), ny1 = std::max(ly, oy);
    const double ncx = (nx0 + nx1) * 0.5, ncy = (ny0 + ny1) * 0.5;
    double wx = 0, wy = 0;
    rot(a, ncx, ncy, wx, wy);
    setNumber("originX", cx + wx);
    setNumber("originY", cy + wy);
    setNumber("sizeX", std::max(4.0, nx1 - nx0));
    setNumber("sizeY", std::max(2.0, ny1 - ny0));
}

void Frame2DGraphicLineCaliper::translate(double dx, double dy)
{
    setNumber("originX", getNumber("originX") + dx);
    setNumber("originY", getNumber("originY") + dy);
}

void Frame2DGraphicLineCaliper::fitToImage(int imgW, int imgH)
{
    centerToImage(imgW, imgH);
    setNumber("sizeX", std::max(4.0, imgW * 0.5));
    setNumber("sizeY", std::max(2.0, std::min(imgW, imgH) * 0.08));
}

void Frame2DGraphicLineCaliper::centerToImage(int imgW, int imgH)
{
    setNumber("originX", imgW * 0.5);
    setNumber("originY", imgH * 0.5);
}

std::vector<double> Frame2DGraphicLineCaliper::teethSegments() const
{
    const double cx = getNumber("originX");
    const double cy = getNumber("originY");
    const double sx = std::max(4.0, getNumber("sizeX"));
    const double sy = std::max(2.0, getNumber("sizeY"));
    const double a = getNumber("rotation");
    const int n = std::max(1, static_cast<int>(std::lround(getNumber("teeth"))));
    std::vector<double> segs;
    segs.reserve(static_cast<size_t>(n) * 4);
    for (int i = 0; i < n; ++i)
    {
        const double t = ((i + 0.5) / n - 0.5) * sx;
        double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        rot(a, t, -sy / 2, x0, y0);
        rot(a, t, sy / 2, x1, y1);
        segs.push_back(cx + x0); segs.push_back(cy + y0);
        segs.push_back(cx + x1); segs.push_back(cy + y1);
    }
    return segs;
}

// =============================================================================
// CircleCaliper
// =============================================================================
Frame2DGraphicCircleCaliper::Frame2DGraphicCircleCaliper()
{
    addProp("originX", "中心 X", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    addProp("originY", "中心 Y", FrameGraphicPropType::Double, -1e9, 1e9, 1.0, "px");
    addProp("innerRadius", "内半径", FrameGraphicPropType::Double, 0.0, 1e9, 1.0, "px");
    addProp("outerRadius", "外半径", FrameGraphicPropType::Double, 1.0, 1e9, 1.0, "px");
    addProp("startAngle", "起始角", FrameGraphicPropType::Double, -360.0, 360.0, 1.0, "deg");
    addProp("sweepAngle", "扫掠角", FrameGraphicPropType::Double, 1.0, 360.0, 1.0, "deg");
    addProp("teeth", "卡齿数", FrameGraphicPropType::Int, 2.0, 400.0, 1.0);
    addEnumProp("polarity", "边缘极性", { "任意", "由暗到亮", "由亮到暗" });
    addProp("edgeThreshold", "边缘阈值", FrameGraphicPropType::Double, 0.0, 255.0, 1.0);
    addEnumProp("edgeSelect", "边缘选择", { "第一个", "最后一个", "最强" });

    addProp("edgeCount", "有效边点数", FrameGraphicPropType::ReadOnly, 0, 1e6, 1, "", true);
    addProp("fitCenterX", "拟合中心 X", FrameGraphicPropType::ReadOnly, -1e9, 1e9, 0.01, "px", true);
    addProp("fitCenterY", "拟合中心 Y", FrameGraphicPropType::ReadOnly, -1e9, 1e9, 0.01, "px", true);
    addProp("fitRadius", "拟合半径", FrameGraphicPropType::ReadOnly, 0, 1e9, 0.01, "px", true);

    m_num["originX"] = 160.0;
    m_num["originY"] = 140.0;
    m_num["innerRadius"] = 55.0;
    m_num["outerRadius"] = 85.0;
    m_num["startAngle"] = 0.0;
    m_num["sweepAngle"] = 360.0;
    m_num["teeth"] = 24.0;
    m_num["polarity"] = 0.0;
    m_num["edgeThreshold"] = 20.0;
    m_num["edgeSelect"] = 0.0;
}

std::vector<double> Frame2DGraphicCircleCaliper::outline() const
{
    const double cx = getNumber("originX");
    const double cy = getNumber("originY");
    const double ri = std::max(0.0, getNumber("innerRadius"));
    const double ro = std::max(ri + 1.0, getNumber("outerRadius"));
    const double a0 = getNumber("startAngle");
    const double sw = clampd(getNumber("sweepAngle"), 1.0, 360.0);
    const int n = 48;
    std::vector<double> pts;
    for (int i = 0; i <= n; ++i)
    {
        const double a = d2r(a0 + sw * i / n);
        pushPt(pts, cx + ro * std::cos(a), cy + ro * std::sin(a));
    }
    for (int i = n; i >= 0; --i)
    {
        const double a = d2r(a0 + sw * i / n);
        pushPt(pts, cx + ri * std::cos(a), cy + ri * std::sin(a));
    }
    return pts;
}

std::vector<double> Frame2DGraphicCircleCaliper::handles() const
{
    const double cx = getNumber("originX");
    const double cy = getNumber("originY");
    const double ri = std::max(0.0, getNumber("innerRadius"));
    const double ro = std::max(ri + 1.0, getNumber("outerRadius"));
    const double mid = d2r(getNumber("startAngle") + getNumber("sweepAngle") * 0.5);
    return { cx, cy,
             cx + ro * std::cos(mid), cy + ro * std::sin(mid),
             cx + ri * std::cos(mid), cy + ri * std::sin(mid) };
}

void Frame2DGraphicCircleCaliper::moveHandle(int index, double x, double y)
{
    const double cx = getNumber("originX");
    const double cy = getNumber("originY");
    if (index == 0)
    {
        translate(x - cx, y - cy);
        return;
    }
    const double d = std::hypot(x - cx, y - cy);
    if (index == 1)
        setNumber("outerRadius", std::max(getNumber("innerRadius") + 1.0, d));
    else if (index == 2)
        setNumber("innerRadius", clampd(d, 0.0, getNumber("outerRadius") - 1.0));
}

void Frame2DGraphicCircleCaliper::translate(double dx, double dy)
{
    setNumber("originX", getNumber("originX") + dx);
    setNumber("originY", getNumber("originY") + dy);
}

void Frame2DGraphicCircleCaliper::fitToImage(int imgW, int imgH)
{
    centerToImage(imgW, imgH);
    const double ro = std::max(2.0, std::min(imgW, imgH) * 0.4);
    setNumber("outerRadius", ro);
    setNumber("innerRadius", ro * 0.75);
}

void Frame2DGraphicCircleCaliper::centerToImage(int imgW, int imgH)
{
    setNumber("originX", imgW * 0.5);
    setNumber("originY", imgH * 0.5);
}

std::vector<double> Frame2DGraphicCircleCaliper::teethSegments() const
{
    const double cx = getNumber("originX");
    const double cy = getNumber("originY");
    const double ri = std::max(0.0, getNumber("innerRadius"));
    const double ro = std::max(ri + 1.0, getNumber("outerRadius"));
    const double a0 = getNumber("startAngle");
    const double sw = clampd(getNumber("sweepAngle"), 1.0, 360.0);
    const int n = std::max(1, static_cast<int>(std::lround(getNumber("teeth"))));
    std::vector<double> segs;
    segs.reserve(static_cast<size_t>(n) * 4);
    for (int i = 0; i < n; ++i)
    {
        const double a = d2r(a0 + sw * (i + 0.5) / n);
        const double c = std::cos(a), s = std::sin(a);
        segs.push_back(cx + ri * c); segs.push_back(cy + ri * s);
        segs.push_back(cx + ro * c); segs.push_back(cy + ro * s);
    }
    return segs;
}

// =============================================================================
// 工厂
// =============================================================================
std::unique_ptr<Frame2DGraphicBase> Frame2DGraphicFactory::create(const std::string& typeName)
{
    if (typeName == "Rect") return std::make_unique<Frame2DGraphicRect>();
    if (typeName == "RotatedRect") return std::make_unique<Frame2DGraphicRotatedRect>();
    if (typeName == "Circle") return std::make_unique<Frame2DGraphicCircle>();
    if (typeName == "Ellipse") return std::make_unique<Frame2DGraphicEllipse>();
    if (typeName == "Line") return std::make_unique<Frame2DGraphicLine>();
    if (typeName == "Polyline") return std::make_unique<Frame2DGraphicPolyline>();
    if (typeName == "Point") return std::make_unique<Frame2DGraphicPoint>();
    if (typeName == "Arc") return std::make_unique<Frame2DGraphicArc>();
    if (typeName == "Label") return std::make_unique<Frame2DGraphicLabel>();
    if (typeName == "LineCaliper") return std::make_unique<Frame2DGraphicLineCaliper>();
    if (typeName == "CircleCaliper") return std::make_unique<Frame2DGraphicCircleCaliper>();
    return nullptr;
}

std::vector<std::string> Frame2DGraphicFactory::typeNames()
{
    return { "Rect", "RotatedRect", "Circle", "Ellipse", "Line", "Polyline", "Point", "Arc", "Label",
             "LineCaliper", "CircleCaliper" };
}

std::string Frame2DGraphicFactory::displayNameOf(const std::string& typeName)
{
    const auto g = create(typeName);
    return g ? g->displayName() : std::string();
}
