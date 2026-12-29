#include "Frame3DGraphic.h"
#include "FJson.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr double kPi = 3.14159265358979323846;
inline double d2r(double d) { return d * kPi / 180.0; }
inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

// R = Rz * Ry * Rx（度）：与 PointCloudTransformTool 的 rx/ry/rz 约定一致
void eulerToMat(double rx, double ry, double rz, double R[9])
{
    const double ax = d2r(rx), ay = d2r(ry), az = d2r(rz);
    const double cx = std::cos(ax), sx = std::sin(ax);
    const double cy = std::cos(ay), sy = std::sin(ay);
    const double cz = std::cos(az), sz = std::sin(az);
    R[0] = cz * cy;
    R[1] = cz * sy * sx - sz * cx;
    R[2] = cz * sy * cx + sz * sx;
    R[3] = sz * cy;
    R[4] = sz * sy * sx + cz * cx;
    R[5] = sz * sy * cx - cz * sx;
    R[6] = -sy;
    R[7] = cy * sx;
    R[8] = cy * cx;
}

void matVec(const double R[9], double x, double y, double z, double& ox, double& oy, double& oz)
{
    ox = R[0] * x + R[1] * y + R[2] * z;
    oy = R[3] * x + R[4] * y + R[5] * z;
    oz = R[6] * x + R[7] * y + R[8] * z;
}

// R^T * v
void matTVec(const double R[9], double x, double y, double z, double& ox, double& oy, double& oz)
{
    ox = R[0] * x + R[3] * y + R[6] * z;
    oy = R[1] * x + R[4] * y + R[7] * z;
    oz = R[2] * x + R[5] * y + R[8] * z;
}

inline void matMul3(const double A[9], const double B[9], double C[9])
{
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            C[r * 3 + c] = A[r * 3] * B[c] + A[r * 3 + 1] * B[3 + c] + A[r * 3 + 2] * B[6 + c];
}

// 绕单位轴旋转（Rodrigues）
inline void rotateVecAround(const double v[3], const double axis[3], double angleRad, double out[3])
{
    const double c = std::cos(angleRad), s = std::sin(angleRad);
    const double k[3] = { axis[0], axis[1], axis[2] };
    const double dot = k[0] * v[0] + k[1] * v[1] + k[2] * v[2];
    const double cx = k[1] * v[2] - k[2] * v[1];
    const double cy = k[2] * v[0] - k[0] * v[2];
    const double cz = k[0] * v[1] - k[1] * v[0];
    out[0] = v[0] * c + cx * s + k[0] * dot * (1.0 - c);
    out[1] = v[1] * c + cy * s + k[1] * dot * (1.0 - c);
    out[2] = v[2] * c + cz * s + k[2] * dot * (1.0 - c);
}

// 从 R = Rz*Ry*Rx（与 eulerToMat 互逆）反解欧拉角（度）
void matToEuler(const double R[9], double& rxDeg, double& ryDeg, double& rzDeg)
{
    const double sy = clampd(-R[6], -1.0, 1.0);
    double rx = 0, ry = 0, rz = 0;
    if (std::fabs(std::fabs(sy) - 1.0) < 1e-7)
    {
        // 万向节锁：固定 rz = 0
        ry = sy > 0 ? 90.0 : -90.0;
        rx = sy > 0 ? -std::atan2(R[5], R[4]) : std::atan2(-R[5], R[4]);
        rz = 0.0;
    }
    else
    {
        ry = std::asin(sy);
        rx = std::atan2(R[7], R[8]);
        rz = std::atan2(R[3], R[0]);
    }
    rxDeg = rx * 180.0 / kPi;
    ryDeg = ry * 180.0 / kPi;
    rzDeg = rz * 180.0 / kPi;
}

} // namespace

// =============================================================================
// 基类
// =============================================================================
Frame3DGraphicBase::~Frame3DGraphicBase() = default;

void Frame3DGraphicBase::addProp(const std::string& id, const std::string& label,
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

void Frame3DGraphicBase::addEnumProp(const std::string& id, const std::string& label,
                                     const std::vector<std::string>& names)
{
    FrameGraphicProperty p;
    p.id = id;
    p.label = label;
    p.type = FrameGraphicPropType::Enum;
    p.enumNames = names;
    m_props.push_back(p);
}

double Frame3DGraphicBase::getNumber(const std::string& id) const
{
    const auto it = m_num.find(id);
    return it == m_num.end() ? 0.0 : it->second;
}

void Frame3DGraphicBase::setNumber(const std::string& id, double v) { m_num[id] = v; }
bool Frame3DGraphicBase::getBool(const std::string& id) const { return getNumber(id) != 0.0; }
void Frame3DGraphicBase::setBool(const std::string& id, bool v) { m_num[id] = v ? 1.0 : 0.0; }

std::string Frame3DGraphicBase::getString(const std::string& id) const
{
    return id == "text" ? m_text : std::string();
}

void Frame3DGraphicBase::setString(const std::string& id, const std::string& v)
{
    if (id == "text")
        m_text = v;
}

std::vector<double> Frame3DGraphicBase::getDoubles(const std::string& id) const
{
    const auto it = m_arr.find(id);
    return it == m_arr.end() ? std::vector<double>() : it->second;
}

void Frame3DGraphicBase::setDoubles(const std::string& id, const std::vector<double>& v) { m_arr[id] = v; }

std::string Frame3DGraphicBase::toJson() const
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

bool Frame3DGraphicBase::fromJson(const std::string& json)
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

void Frame3DGraphicBase::copyFrom(const Frame3DGraphicBase& other)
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

std::unique_ptr<Frame3DGraphicBase> Frame3DGraphicBase::clone() const
{
    std::unique_ptr<Frame3DGraphicBase> c = Frame3DGraphicFactory::create(typeName());
    if (c)
        c->copyFrom(*this);
    return c;
}

// =============================================================================
// Marker
// =============================================================================
Frame3DGraphicMarker::Frame3DGraphicMarker()
{
    addProp("centerX", "中心 X", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("centerY", "中心 Y", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("centerZ", "中心 Z", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
}

std::vector<double> Frame3DGraphicMarker::handles() const
{
    return { getNumber("centerX"), getNumber("centerY"), getNumber("centerZ") };
}

void Frame3DGraphicMarker::moveHandle(int index, double x, double y, double z)
{
    if (index != 0)
        return;
    setNumber("centerX", x);
    setNumber("centerY", y);
    setNumber("centerZ", z);
}

void Frame3DGraphicMarker::translate(double dx, double dy, double dz)
{
    setNumber("centerX", getNumber("centerX") + dx);
    setNumber("centerY", getNumber("centerY") + dy);
    setNumber("centerZ", getNumber("centerZ") + dz);
}

// =============================================================================
// Segment
// =============================================================================
Frame3DGraphicSegment::Frame3DGraphicSegment()
{
    addProp("x1", "起点 X", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("y1", "起点 Y", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("z1", "起点 Z", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("x2", "终点 X", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("y2", "终点 Y", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("z2", "终点 Z", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    m_num["x2"] = 0.05;
}

std::vector<double> Frame3DGraphicSegment::handles() const
{
    return { getNumber("x1"), getNumber("y1"), getNumber("z1"),
             getNumber("x2"), getNumber("y2"), getNumber("z2") };
}

void Frame3DGraphicSegment::moveHandle(int index, double x, double y, double z)
{
    if (index == 0) { setNumber("x1", x); setNumber("y1", y); setNumber("z1", z); }
    else if (index == 1) { setNumber("x2", x); setNumber("y2", y); setNumber("z2", z); }
}

void Frame3DGraphicSegment::translate(double dx, double dy, double dz)
{
    setNumber("x1", getNumber("x1") + dx);
    setNumber("y1", getNumber("y1") + dy);
    setNumber("z1", getNumber("z1") + dz);
    setNumber("x2", getNumber("x2") + dx);
    setNumber("y2", getNumber("y2") + dy);
    setNumber("z2", getNumber("z2") + dz);
}

// =============================================================================
// Polyline
// =============================================================================
Frame3DGraphicPolyline::Frame3DGraphicPolyline()
{
    m_arr["points"] = { 0, 0, 0, 0.05, 0, 0, 0.05, 0.05, 0 };
}

std::vector<double> Frame3DGraphicPolyline::handles() const { return getDoubles("points"); }

void Frame3DGraphicPolyline::moveHandle(int index, double x, double y, double z)
{
    std::vector<double> pts = getDoubles("points");
    if (index < 0 || index * 3 + 2 >= static_cast<int>(pts.size()))
        return;
    pts[index * 3] = x;
    pts[index * 3 + 1] = y;
    pts[index * 3 + 2] = z;
    setDoubles("points", pts);
}

void Frame3DGraphicPolyline::translate(double dx, double dy, double dz)
{
    std::vector<double> pts = getDoubles("points");
    for (size_t i = 0; i + 2 < pts.size(); i += 3)
    {
        pts[i] += dx;
        pts[i + 1] += dy;
        pts[i + 2] += dz;
    }
    setDoubles("points", pts);
}

// =============================================================================
// Label3D
// =============================================================================
Frame3DGraphicLabel::Frame3DGraphicLabel()
{
    addProp("centerX", "中心 X", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("centerY", "中心 Y", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("centerZ", "中心 Z", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("fontSize", "字号", FrameGraphicPropType::Int, 8.0, 72.0, 1.0, "px");
    addProp("text", "文本", FrameGraphicPropType::String);
    m_num["fontSize"] = 12.0;
    m_text = "标签";
}

std::vector<double> Frame3DGraphicLabel::handles() const
{
    return { getNumber("centerX"), getNumber("centerY"), getNumber("centerZ") };
}

void Frame3DGraphicLabel::moveHandle(int index, double x, double y, double z)
{
    if (index != 0)
        return;
    setNumber("centerX", x);
    setNumber("centerY", y);
    setNumber("centerZ", z);
}

void Frame3DGraphicLabel::translate(double dx, double dy, double dz)
{
    setNumber("centerX", getNumber("centerX") + dx);
    setNumber("centerY", getNumber("centerY") + dy);
    setNumber("centerZ", getNumber("centerZ") + dz);
}

// =============================================================================
// Box（OBB）
// =============================================================================
Frame3DGraphicBox::Frame3DGraphicBox()
{
    addProp("centerX", "中心 X", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("centerY", "中心 Y", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("centerZ", "中心 Z", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("sizeX", "边长 X", FrameGraphicPropType::Double, 0.001, 1e3, 0.001, "m");
    addProp("sizeY", "边长 Y", FrameGraphicPropType::Double, 0.001, 1e3, 0.001, "m");
    addProp("sizeZ", "边长 Z", FrameGraphicPropType::Double, 0.001, 1e3, 0.001, "m");
    addProp("rx", "绕 X 旋转", FrameGraphicPropType::Double, -180, 180, 0.1, "deg");
    addProp("ry", "绕 Y 旋转", FrameGraphicPropType::Double, -180, 180, 0.1, "deg");
    addProp("rz", "绕 Z 旋转", FrameGraphicPropType::Double, -180, 180, 0.1, "deg");
    m_num["sizeX"] = 0.1;
    m_num["sizeY"] = 0.1;
    m_num["sizeZ"] = 0.1;
    m_num["rx"] = 0.0;
    m_num["ry"] = 0.0;
    m_num["rz"] = 0.0;
}

void Frame3DGraphicBox::rotationMatrix(double R[9]) const
{
    eulerToMat(getNumber("rx"), getNumber("ry"), getNumber("rz"), R);
}

std::vector<double> Frame3DGraphicBox::corners() const
{
    const double cx = getNumber("centerX"), cy = getNumber("centerY"), cz = getNumber("centerZ");
    const double sx = std::max(0.001, getNumber("sizeX"));
    const double sy = std::max(0.001, getNumber("sizeY"));
    const double sz = std::max(0.001, getNumber("sizeZ"));
    double R[9];
    rotationMatrix(R);
    std::vector<double> out;
    out.reserve(24);
    for (int i = 0; i < 8; ++i)
    {
        const double lx = ((i & 1) ? 0.5 : -0.5) * sx;
        const double ly = ((i & 2) ? 0.5 : -0.5) * sy;
        const double lz = ((i & 4) ? 0.5 : -0.5) * sz;
        double wx = 0, wy = 0, wz = 0;
        matVec(R, lx, ly, lz, wx, wy, wz);
        out.push_back(cx + wx);
        out.push_back(cy + wy);
        out.push_back(cz + wz);
    }
    return out;
}

std::vector<double> Frame3DGraphicBox::handles() const
{
    return corners();
}

void Frame3DGraphicBox::moveHandle(int index, double x, double y, double z)
{
    if (index < 0 || index > 7)
        return;
    const double cx = getNumber("centerX"), cy = getNumber("centerY"), cz = getNumber("centerZ");
    double R[9];
    rotationMatrix(R);
    const double sx = std::max(0.001, getNumber("sizeX"));
    const double sy = std::max(0.001, getNumber("sizeY"));
    const double sz = std::max(0.001, getNumber("sizeZ"));
    const int i = index;

    // 锚点：对角点（bit 全取反），保持不动
    const double alx = ((i & 1) ? -0.5 : 0.5) * sx;
    const double aly = ((i & 2) ? -0.5 : 0.5) * sy;
    const double alz = ((i & 4) ? -0.5 : 0.5) * sz;
    double awx = 0, awy = 0, awz = 0;
    matVec(R, alx, aly, alz, awx, awy, awz);
    const double ax = cx + awx, ay = cy + awy, az = cz + awz;

    // 拖动点到盒局部系（相对锚点）
    double lx = 0, ly = 0, lz = 0;
    matTVec(R, x - ax, y - ay, z - az, lx, ly, lz);
    const double sgnX = (i & 1) ? 1.0 : -1.0;
    const double sgnY = (i & 2) ? 1.0 : -1.0;
    const double sgnZ = (i & 4) ? 1.0 : -1.0;
    const double nsx = std::max(0.001, std::fabs(lx));
    const double nsy = std::max(0.001, std::fabs(ly));
    const double nsz = std::max(0.001, std::fabs(lz));

    // 新中心 = 锚点 + R * (sign * size / 2)
    double ox = 0, oy = 0, oz = 0;
    matVec(R, sgnX * nsx * 0.5, sgnY * nsy * 0.5, sgnZ * nsz * 0.5, ox, oy, oz);
    setNumber("centerX", ax + ox);
    setNumber("centerY", ay + oy);
    setNumber("centerZ", az + oz);
    setNumber("sizeX", nsx);
    setNumber("sizeY", nsy);
    setNumber("sizeZ", nsz);
}

void Frame3DGraphicBox::translate(double dx, double dy, double dz)
{
    setNumber("centerX", getNumber("centerX") + dx);
    setNumber("centerY", getNumber("centerY") + dy);
    setNumber("centerZ", getNumber("centerZ") + dz);
}

bool Frame3DGraphicBox::containsPoint(double x, double y, double z) const
{
    double R[9];
    rotationMatrix(R);
    double lx = 0, ly = 0, lz = 0;
    matTVec(R, x - getNumber("centerX"), y - getNumber("centerY"), z - getNumber("centerZ"), lx, ly, lz);
    return std::fabs(lx) <= getNumber("sizeX") * 0.5
        && std::fabs(ly) <= getNumber("sizeY") * 0.5
        && std::fabs(lz) <= getNumber("sizeZ") * 0.5;
}

bool Frame3DGraphicBox::rotationFrame(double center[3], double axes[9]) const
{
    center[0] = getNumber("centerX");
    center[1] = getNumber("centerY");
    center[2] = getNumber("centerZ");
    double R[9];
    rotationMatrix(R);
    // 局部轴在世界的方向 = R 的列（R 行主序）
    for (int k = 0; k < 3; ++k)
    {
        axes[k * 3 + 0] = R[0 + k];
        axes[k * 3 + 1] = R[3 + k];
        axes[k * 3 + 2] = R[6 + k];
    }
    return true;
}

bool Frame3DGraphicBox::rotateAboutAxis(int axis, double angleDeg)
{
    if (axis < 0 || axis > 2)
        return false;
    double R[9];
    rotationMatrix(R);
    const double a = d2r(angleDeg);
    const double c = std::cos(a), s = std::sin(a);
    double D[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    if (axis == 0)
    {
        D[4] = c; D[5] = -s; D[7] = s; D[8] = c;
    }
    else if (axis == 1)
    {
        D[0] = c; D[2] = s; D[6] = -s; D[8] = c;
    }
    else
    {
        D[0] = c; D[1] = -s; D[3] = s; D[4] = c;
    }
    // 绕自身局部轴旋转：R' = R * D
    double Rp[9];
    matMul3(R, D, Rp);
    double rx = 0, ry = 0, rz = 0;
    matToEuler(Rp, rx, ry, rz);
    setNumber("rx", rx);
    setNumber("ry", ry);
    setNumber("rz", rz);
    return true;
}

// =============================================================================
// Rect（XY 平面上的 2D 区域矩形，对应 CogRectangleAffine）
// =============================================================================
namespace {

// Rect 局部轴：U = 旋转后的 X 轴，V = 旋转后的 Y 轴
void rectFrame(double rotDeg, double U[3], double V[3])
{
    const double a = d2r(rotDeg);
    const double c = std::cos(a), s = std::sin(a);
    U[0] = c; U[1] = s; U[2] = 0.0;
    V[0] = -s; V[1] = c; V[2] = 0.0;
}

} // namespace

Frame3DGraphicRect::Frame3DGraphicRect()
{
    addProp("centerX", "中心 X", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("centerY", "中心 Y", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("centerZ", "中心 Z", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("sideXLength", "边长 X", FrameGraphicPropType::Double, 0.001, 1e3, 0.001, "m");
    addProp("sideYLength", "边长 Y", FrameGraphicPropType::Double, 0.001, 1e3, 0.001, "m");
    addProp("rotation", "旋转", FrameGraphicPropType::Double, -180, 180, 0.1, "deg");
    m_num["sideXLength"] = 0.05;
    m_num["sideYLength"] = 0.05;
    m_num["rotation"] = 0.0;
}

std::vector<double> Frame3DGraphicRect::corners() const
{
    const double cx = getNumber("centerX"), cy = getNumber("centerY"), cz = getNumber("centerZ");
    const double hx = std::max(0.001, getNumber("sideXLength")) * 0.5;
    const double hy = std::max(0.001, getNumber("sideYLength")) * 0.5;
    double U[3], V[3];
    rectFrame(getNumber("rotation"), U, V);
    static const double sgn[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
    std::vector<double> out;
    out.reserve(12);
    for (int i = 0; i < 4; ++i)
    {
        const double a = sgn[i][0] * hx, b = sgn[i][1] * hy;
        out.push_back(cx + U[0] * a + V[0] * b);
        out.push_back(cy + U[1] * a + V[1] * b);
        out.push_back(cz);
    }
    return out;
}

std::vector<double> Frame3DGraphicRect::handles() const { return corners(); }

void Frame3DGraphicRect::moveHandle(int index, double x, double y, double z)
{
    (void)z;
    if (index < 0 || index > 3)
        return;
    const double cx = getNumber("centerX"), cy = getNumber("centerY");
    double U[3], V[3];
    rectFrame(getNumber("rotation"), U, V);
    static const double sgn[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
    const double hx = std::max(0.001, getNumber("sideXLength")) * 0.5;
    const double hy = std::max(0.001, getNumber("sideYLength")) * 0.5;
    // 对角点保持不动
    const int opp = (index + 2) % 4;
    const double ax = cx + U[0] * sgn[opp][0] * hx + V[0] * sgn[opp][1] * hy;
    const double ay = cy + U[1] * sgn[opp][0] * hx + V[1] * sgn[opp][1] * hy;
    const double rx = x - ax, ry = y - ay;
    const double du = rx * U[0] + ry * U[1];
    const double dv = rx * V[0] + ry * V[1];
    const double nsx = std::max(0.001, std::fabs(du));
    const double nsy = std::max(0.001, std::fabs(dv));
    // 新中心 = 锚点 + U*sx*nsx/2 + V*sy*nsy/2（符号与拖拽角点一致）
    setNumber("centerX", ax + U[0] * sgn[index][0] * nsx * 0.5 + V[0] * sgn[index][1] * nsy * 0.5);
    setNumber("centerY", ay + U[1] * sgn[index][0] * nsx * 0.5 + V[1] * sgn[index][1] * nsy * 0.5);
    setNumber("sideXLength", nsx);
    setNumber("sideYLength", nsy);
}

void Frame3DGraphicRect::translate(double dx, double dy, double dz)
{
    setNumber("centerX", getNumber("centerX") + dx);
    setNumber("centerY", getNumber("centerY") + dy);
    setNumber("centerZ", getNumber("centerZ") + dz);
}

bool Frame3DGraphicRect::containsPoint(double x, double y, double z) const
{
    (void)z;
    double U[3], V[3];
    rectFrame(getNumber("rotation"), U, V);
    const double rx = x - getNumber("centerX"), ry = y - getNumber("centerY");
    const double du = rx * U[0] + ry * U[1];
    const double dv = rx * V[0] + ry * V[1];
    return std::fabs(du) <= getNumber("sideXLength") * 0.5
        && std::fabs(dv) <= getNumber("sideYLength") * 0.5;
}

bool Frame3DGraphicRect::rotationFrame(double center[3], double axes[9]) const
{
    center[0] = getNumber("centerX");
    center[1] = getNumber("centerY");
    center[2] = getNumber("centerZ");
    double U[3], V[3];
    rectFrame(getNumber("rotation"), U, V);
    for (int k = 0; k < 3; ++k)
    {
        axes[k * 3 + 0] = k == 0 ? U[0] : (k == 1 ? V[0] : 0.0);
        axes[k * 3 + 1] = k == 0 ? U[1] : (k == 1 ? V[1] : 0.0);
        axes[k * 3 + 2] = k == 0 ? U[2] : (k == 1 ? V[2] : 1.0);
    }
    return true;
}

bool Frame3DGraphicRect::rotateAboutAxis(int axis, double angleDeg)
{
    if (axis != 2)
        return false;
    double r = getNumber("rotation") + angleDeg;
    while (r > 180.0) r -= 360.0;
    while (r < -180.0) r += 360.0;
    setNumber("rotation", r);
    return true;
}

// =============================================================================
// Plane / Sphere / Cylinder
// =============================================================================
Frame3DGraphicPlane::Frame3DGraphicPlane()
{
    addProp("nx", "法向 X", FrameGraphicPropType::Double, -1, 1, 0.001);
    addProp("ny", "法向 Y", FrameGraphicPropType::Double, -1, 1, 0.001);
    addProp("nz", "法向 Z", FrameGraphicPropType::Double, -1, 1, 0.001);
    addProp("d", "平面常数 d", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    m_num["nz"] = 1.0;
}

std::vector<double> Frame3DGraphicPlane::handles() const
{
    const double d = getNumber("d");
    return { getNumber("nx") * d, getNumber("ny") * d, getNumber("nz") * d };
}

void Frame3DGraphicPlane::moveHandle(int index, double x, double y, double z)
{
    if (index != 0)
        return;
    setNumber("d", x * getNumber("nx") + y * getNumber("ny") + z * getNumber("nz"));
}

void Frame3DGraphicPlane::translate(double dx, double dy, double dz)
{
    setNumber("d", getNumber("d") + dx * getNumber("nx") + dy * getNumber("ny") + dz * getNumber("nz"));
}

Frame3DGraphicSphere::Frame3DGraphicSphere()
{
    addProp("centerX", "中心 X", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("centerY", "中心 Y", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("centerZ", "中心 Z", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("radius", "半径", FrameGraphicPropType::Double, 0.001, 1e3, 0.001, "m");
    m_num["radius"] = 0.05;
}

std::vector<double> Frame3DGraphicSphere::handles() const
{
    const double cx = getNumber("centerX"), cy = getNumber("centerY"), cz = getNumber("centerZ");
    const double r = getNumber("radius");
    return { cx, cy, cz, cx + r, cy, cz };
}

void Frame3DGraphicSphere::moveHandle(int index, double x, double y, double z)
{
    if (index == 0)
    {
        setNumber("centerX", x);
        setNumber("centerY", y);
        setNumber("centerZ", z);
    }
    else if (index == 1)
    {
        const double cx = getNumber("centerX"), cy = getNumber("centerY"), cz = getNumber("centerZ");
        setNumber("radius", std::max(0.001, std::sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy) + (z - cz) * (z - cz))));
    }
}

void Frame3DGraphicSphere::translate(double dx, double dy, double dz)
{
    setNumber("centerX", getNumber("centerX") + dx);
    setNumber("centerY", getNumber("centerY") + dy);
    setNumber("centerZ", getNumber("centerZ") + dz);
}

Frame3DGraphicCylinder::Frame3DGraphicCylinder()
{
    addProp("centerX", "轴点 X", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("centerY", "轴点 Y", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("centerZ", "轴点 Z", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("dx", "轴向 X", FrameGraphicPropType::Double, -1, 1, 0.001);
    addProp("dy", "轴向 Y", FrameGraphicPropType::Double, -1, 1, 0.001);
    addProp("dz", "轴向 Z", FrameGraphicPropType::Double, -1, 1, 0.001);
    addProp("radius", "半径", FrameGraphicPropType::Double, 0.001, 1e3, 0.001, "m");
    addProp("halfLength", "半长", FrameGraphicPropType::Double, 0.001, 1e3, 0.001, "m");
    m_num["dz"] = 1.0;
    m_num["radius"] = 0.02;
    m_num["halfLength"] = 0.05;
}

std::vector<double> Frame3DGraphicCylinder::handles() const
{
    double dx = getNumber("dx"), dy = getNumber("dy"), dz = getNumber("dz");
    const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (len > 1e-12) { dx /= len; dy /= len; dz /= len; }
    const double h = getNumber("halfLength");
    const double cx = getNumber("centerX"), cy = getNumber("centerY"), cz = getNumber("centerZ");
    return { cx - dx * h, cy - dy * h, cz - dz * h, cx + dx * h, cy + dy * h, cz + dz * h };
}

void Frame3DGraphicCylinder::moveHandle(int index, double x, double y, double z)
{
    if (index == 0)
    {
        const std::vector<double> h = handles();
        const double ex = h[3], ey = h[4], ez = h[5];
        setNumber("centerX", (x + ex) * 0.5);
        setNumber("centerY", (y + ey) * 0.5);
        setNumber("centerZ", (z + ez) * 0.5);
        const double dx = ex - x, dy = ey - y, dz = ez - z;
        const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (len > 1e-9)
        {
            setNumber("dx", dx / len);
            setNumber("dy", dy / len);
            setNumber("dz", dz / len);
            setNumber("halfLength", std::max(0.001, len * 0.5));
        }
    }
    else if (index == 1)
    {
        const std::vector<double> h = handles();
        const double sx = h[0], sy = h[1], sz = h[2];
        setNumber("centerX", (x + sx) * 0.5);
        setNumber("centerY", (y + sy) * 0.5);
        setNumber("centerZ", (z + sz) * 0.5);
        const double dx = x - sx, dy = y - sy, dz = z - sz;
        const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (len > 1e-9)
        {
            setNumber("dx", dx / len);
            setNumber("dy", dy / len);
            setNumber("dz", dz / len);
            setNumber("halfLength", std::max(0.001, len * 0.5));
        }
    }
}

void Frame3DGraphicCylinder::translate(double dx, double dy, double dz)
{
    setNumber("centerX", getNumber("centerX") + dx);
    setNumber("centerY", getNumber("centerY") + dy);
    setNumber("centerZ", getNumber("centerZ") + dz);
}

// =============================================================================
// LineCaliper3D
// =============================================================================
Frame3DGraphicLineCaliper::Frame3DGraphicLineCaliper()
{
    addProp("centerX", "中心 X", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("centerY", "中心 Y", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("centerZ", "中心 Z", FrameGraphicPropType::Double, -1e6, 1e6, 0.001, "m");
    addProp("dirX", "搜索方向 X", FrameGraphicPropType::Double, -1, 1, 0.01);
    addProp("dirY", "搜索方向 Y", FrameGraphicPropType::Double, -1, 1, 0.01);
    addProp("dirZ", "搜索方向 Z", FrameGraphicPropType::Double, -1, 1, 0.01);
    addProp("normalX", "平面法向 X", FrameGraphicPropType::Double, -1, 1, 0.01);
    addProp("normalY", "平面法向 Y", FrameGraphicPropType::Double, -1, 1, 0.01);
    addProp("normalZ", "平面法向 Z", FrameGraphicPropType::Double, -1, 1, 0.01);
    addProp("length", "搜索长度", FrameGraphicPropType::Double, 0.005, 1e3, 0.005, "m");
    addProp("depth", "搜索深度", FrameGraphicPropType::Double, 0.005, 1e3, 0.005, "m");
    addProp("band", "厚度容差", FrameGraphicPropType::Double, 0.0001, 1.0, 0.001, "m");
    addProp("teeth", "卡齿数", FrameGraphicPropType::Int, 2.0, 200.0, 1.0);
    addEnumProp("polarity", "边缘极性", { "任意", "靠近 -V 端", "靠近 +V 端" });

    addProp("edgeCount", "有效边点数", FrameGraphicPropType::ReadOnly, 0, 1e6, 1, "", true);
    addProp("fitDirX", "拟合方向 X", FrameGraphicPropType::ReadOnly, -1, 1, 0.001, "", true);
    addProp("fitDirY", "拟合方向 Y", FrameGraphicPropType::ReadOnly, -1, 1, 0.001, "", true);
    addProp("fitDirZ", "拟合方向 Z", FrameGraphicPropType::ReadOnly, -1, 1, 0.001, "", true);

    m_num["centerX"] = 0.0;
    m_num["centerY"] = 0.0;
    m_num["centerZ"] = 0.0;
    m_num["dirX"] = 1.0;
    m_num["dirY"] = 0.0;
    m_num["dirZ"] = 0.0;
    m_num["normalX"] = 0.0;
    m_num["normalY"] = 0.0;
    m_num["normalZ"] = 1.0;
    m_num["length"] = 0.1;
    m_num["depth"] = 0.03;
    m_num["band"] = 0.01;
    m_num["teeth"] = 12.0;
    m_num["polarity"] = 2.0;
}

void Frame3DGraphicLineCaliper::frame(double U[3], double V[3], double N[3]) const
{
    double ux = getNumber("dirX"), uy = getNumber("dirY"), uz = getNumber("dirZ");
    double lu = std::sqrt(ux * ux + uy * uy + uz * uz);
    if (lu < 1e-12) { ux = 1; uy = 0; uz = 0; lu = 1; }
    U[0] = ux / lu; U[1] = uy / lu; U[2] = uz / lu;

    double nx = getNumber("normalX"), ny = getNumber("normalY"), nz = getNumber("normalZ");
    double ln = std::sqrt(nx * nx + ny * ny + nz * nz);
    if (ln < 1e-12) { nx = 0; ny = 0; nz = 1; ln = 1; }
    nx /= ln; ny /= ln; nz /= ln;

    // 法向与搜索方向平行时退化：取任意垂直方向兜底
    double dot = nx * U[0] + ny * U[1] + nz * U[2];
    if (std::fabs(dot) > 0.999)
    {
        if (std::fabs(U[2]) < 0.9) { nx = 0; ny = 0; nz = 1; }
        else { nx = 0; ny = 1; nz = 0; }
        dot = nx * U[0] + ny * U[1] + nz * U[2];
    }
    // V = normalize(N x U)
    double vx = ny * U[2] - nz * U[1];
    double vy = nz * U[0] - nx * U[2];
    double vz = nx * U[1] - ny * U[0];
    const double lv = std::sqrt(vx * vx + vy * vy + vz * vz);
    if (lv < 1e-12) { vx = 0; vy = 1; vz = 0; }
    else { vx /= lv; vy /= lv; vz /= lv; }

    // 重新正交化 N = U x V（保证三轴右手正交）
    const double onx = U[1] * vz - U[2] * vy;
    const double ony = U[2] * vx - U[0] * vz;
    const double onz = U[0] * vy - U[1] * vx;
    V[0] = vx; V[1] = vy; V[2] = vz;
    N[0] = onx; N[1] = ony; N[2] = onz;
}

std::vector<double> Frame3DGraphicLineCaliper::corners() const
{
    const double cx = getNumber("centerX"), cy = getNumber("centerY"), cz = getNumber("centerZ");
    const double len = std::max(0.001, getNumber("length"));
    const double dep = std::max(0.001, getNumber("depth"));
    double U[3], V[3], N[3];
    frame(U, V, N);
    const double la[4] = { -len * 0.5, len * 0.5, len * 0.5, -len * 0.5 };
    const double lb[4] = { -dep * 0.5, -dep * 0.5, dep * 0.5, dep * 0.5 };
    std::vector<double> out;
    out.reserve(12);
    for (int i = 0; i < 4; ++i)
    {
        out.push_back(cx + U[0] * la[i] + V[0] * lb[i]);
        out.push_back(cy + U[1] * la[i] + V[1] * lb[i]);
        out.push_back(cz + U[2] * la[i] + V[2] * lb[i]);
    }
    return out;
}

std::vector<double> Frame3DGraphicLineCaliper::teethSegments() const
{
    const double cx = getNumber("centerX"), cy = getNumber("centerY"), cz = getNumber("centerZ");
    const double len = std::max(0.001, getNumber("length"));
    const double dep = std::max(0.001, getNumber("depth"));
    const int n = std::max(1, static_cast<int>(std::lround(getNumber("teeth"))));
    double U[3], V[3], N[3];
    frame(U, V, N);
    std::vector<double> out;
    out.reserve(static_cast<size_t>(n) * 6);
    for (int i = 0; i < n; ++i)
    {
        const double t = ((i + 0.5) / n - 0.5) * len;
        for (int e = 0; e < 2; ++e)
        {
            const double s = (e == 0) ? -dep * 0.5 : dep * 0.5;
            out.push_back(cx + U[0] * t + V[0] * s);
            out.push_back(cy + U[1] * t + V[1] * s);
            out.push_back(cz + U[2] * t + V[2] * s);
        }
    }
    return out;
}

std::vector<double> Frame3DGraphicLineCaliper::handles() const
{
    return corners();
}

void Frame3DGraphicLineCaliper::moveHandle(int index, double x, double y, double z)
{
    if (index < 0 || index > 3)
        return;
    const double cx = getNumber("centerX"), cy = getNumber("centerY"), cz = getNumber("centerZ");
    const double len = std::max(0.001, getNumber("length"));
    const double dep = std::max(0.001, getNumber("depth"));
    double U[3], V[3], N[3];
    frame(U, V, N);
    // 拖动点到平面局部坐标 (a,b)
    const double dx = x - cx, dy = y - cy, dz = z - cz;
    const double a = dx * U[0] + dy * U[1] + dz * U[2];
    const double b = dx * V[0] + dy * V[1] + dz * V[2];

    const double oa[4] = { -len * 0.5, len * 0.5, len * 0.5, -len * 0.5 };
    const double ob[4] = { -dep * 0.5, -dep * 0.5, dep * 0.5, dep * 0.5 };
    const int opp = (index + 2) % 4;
    const double a0 = std::min(a, oa[opp]), a1 = std::max(a, oa[opp]);
    const double b0 = std::min(b, ob[opp]), b1 = std::max(b, ob[opp]);
    const double na = (a0 + a1) * 0.5, nb = (b0 + b1) * 0.5;
    setNumber("centerX", cx + U[0] * na + V[0] * nb);
    setNumber("centerY", cy + U[1] * na + V[1] * nb);
    setNumber("centerZ", cz + U[2] * na + V[2] * nb);
    setNumber("length", std::max(0.005, a1 - a0));
    setNumber("depth", std::max(0.005, b1 - b0));
}

void Frame3DGraphicLineCaliper::translate(double dx, double dy, double dz)
{
    setNumber("centerX", getNumber("centerX") + dx);
    setNumber("centerY", getNumber("centerY") + dy);
    setNumber("centerZ", getNumber("centerZ") + dz);
}

bool Frame3DGraphicLineCaliper::rotationFrame(double center[3], double axes[9]) const
{
    center[0] = getNumber("centerX");
    center[1] = getNumber("centerY");
    center[2] = getNumber("centerZ");
    double U[3], V[3], N[3];
    frame(U, V, N);
    // 三轴：U（搜索方向）、V（深度方向）、N（平面法向）
    for (int k = 0; k < 3; ++k)
    {
        axes[k * 3 + 0] = k == 0 ? U[0] : (k == 1 ? V[0] : N[0]);
        axes[k * 3 + 1] = k == 0 ? U[1] : (k == 1 ? V[1] : N[1]);
        axes[k * 3 + 2] = k == 0 ? U[2] : (k == 1 ? V[2] : N[2]);
    }
    return true;
}

bool Frame3DGraphicLineCaliper::rotateAboutAxis(int axis, double angleDeg)
{
    if (axis < 0 || axis > 2)
        return false;
    double U[3], V[3], N[3];
    frame(U, V, N);
    const double* k = axis == 0 ? U : (axis == 1 ? V : N);
    const double rad = d2r(angleDeg);
    double U2[3], N2[3];
    rotateVecAround(U, k, rad, U2);
    rotateVecAround(N, k, rad, N2);
    setNumber("dirX", U2[0]);
    setNumber("dirY", U2[1]);
    setNumber("dirZ", U2[2]);
    setNumber("normalX", N2[0]);
    setNumber("normalY", N2[1]);
    setNumber("normalZ", N2[2]);
    return true;
}

// =============================================================================
// 工厂
// =============================================================================
std::unique_ptr<Frame3DGraphicBase> Frame3DGraphicFactory::create(const std::string& typeName)
{
    if (typeName == "Marker") return std::make_unique<Frame3DGraphicMarker>();
    if (typeName == "Segment") return std::make_unique<Frame3DGraphicSegment>();
    if (typeName == "Polyline") return std::make_unique<Frame3DGraphicPolyline>();
    if (typeName == "Label") return std::make_unique<Frame3DGraphicLabel>();
    if (typeName == "Box") return std::make_unique<Frame3DGraphicBox>();
    if (typeName == "Rect") return std::make_unique<Frame3DGraphicRect>();
    if (typeName == "Plane") return std::make_unique<Frame3DGraphicPlane>();
    if (typeName == "Sphere") return std::make_unique<Frame3DGraphicSphere>();
    if (typeName == "Cylinder") return std::make_unique<Frame3DGraphicCylinder>();
    if (typeName == "LineCaliper3D") return std::make_unique<Frame3DGraphicLineCaliper>();
    return nullptr;
}

std::vector<std::string> Frame3DGraphicFactory::typeNames()
{
    return { "Box", "Rect", "LineCaliper3D", "Marker", "Segment", "Polyline", "Label", "Plane", "Sphere", "Cylinder" };
}

std::string Frame3DGraphicFactory::displayNameOf(const std::string& typeName)
{
    const auto g = create(typeName);
    return g ? g->displayName() : std::string();
}
