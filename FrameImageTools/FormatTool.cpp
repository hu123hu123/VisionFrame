#include "FormatTool.h"
#include "FrameToolPlugin.h"
#include "PointCloud.h"

#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include "FJson.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

FormatTool::FormatTool() = default;
FormatTool::~FormatTool() = default;

std::string FormatTool::ToolName()
{
    return "FormatTool";
}

void FormatTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();

    // 输入终端数量自动跟随格式模板（{0}..{n} → n+1 个）
    for (int i = 0; i < requiredInputCount(); ++i)
    {
        FTerminal p;
        p.name = "V" + std::to_string(i);
        p.type = PinType::Double;
        p.isInput = true;
        p.optional = true;
        ports.push_back(p);
    }

    FTerminal img;
    img.name = "InputImage";
    img.type = PinType::Image;
    img.isInput = true;
    img.optional = true;
    ports.push_back(img);

    // 3D 图像汇入：点云渲染图（优先于 InputImage）
    FTerminal cloud;
    cloud.name = "InputCloud";
    cloud.type = PinType::PointCloud;
    cloud.isInput = true;
    cloud.optional = true;
    ports.push_back(cloud);

    FTerminal text;
    text.name = "Text";
    text.type = PinType::String;
    text.isInput = false;
    ports.push_back(text);

    FTerminal outImg;
    outImg.name = "OutputImage";
    outImg.type = PinType::Image;
    outImg.isInput = false;
    ports.push_back(outImg);
}

namespace {
double takeNumber(const std::map<std::string, NodeData>& in, const std::string& name)
{
    auto it = in.find(name);
    if (it == in.end())
        return 0.0;
    if (const double* d = std::any_cast<double>(&it->second))
        return *d;
    if (const int* i = std::any_cast<int>(&it->second))
        return static_cast<double>(*i);
    if (const bool* b = std::any_cast<bool>(&it->second))
        return *b ? 1.0 : 0.0;
    return 0.0;
}

// 与点云视窗/高度图一致的 Jet 色带（t∈[0,1] → RGB）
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

// 把点云正交投影渲染成 BGR 图像（与点云视窗相同的 Z 轴朝上轨道相机约定：
// 方位角 0°=从 +X 看向原点，仰角 0°=水平；默认 45°/30° 与视窗默认视角一致）。
// 带原始颜色用原始颜色，否则按高度 Z 用 Jet 色带着色；用深度缓冲处理遮挡。
bool renderCloud(const FPointCloud& cloud, double azDeg, double elDeg, int pointSize,
                 int width, int height, int topInset, cv::Mat& out)
{
    const size_t n = cloud.size();
    if (n == 0 || width <= 0 || height <= 0)
        return false;

    const double pi = 3.14159265358979323846;
    const double az = azDeg * pi / 180.0;
    const double el = elDeg * pi / 180.0;

    // 相机位置方向（从场景中心指向相机，与 PointCloudCanvas 的 eye 公式一致）
    const double dx = std::cos(el) * std::cos(az);
    const double dy = std::cos(el) * std::sin(az);
    const double dz = std::sin(el);
    // forward = 从相机指向场景
    const double fx = -dx, fy = -dy, fz = -dz;
    // right = normalize(cross(forward, worldUp(0,0,1)))
    double rx = fy, ry = -fx, rz = 0.0;
    double rl = std::sqrt(rx * rx + ry * ry + rz * rz);
    if (rl < 1e-9)
    {
        rx = 1.0; ry = 0.0; rz = 0.0; rl = 1.0;
    }
    rx /= rl; ry /= rl; rz /= rl;
    // up = cross(right, forward)
    const double ux = ry * fz - rz * fy;
    const double uy = rz * fx - rx * fz;
    const double uz = rx * fy - ry * fx;

    // 点云包围盒中心与 Z 范围（用于着色）
    double cx = 0.0, cy = 0.0, cz = 0.0, zmin = 0.0, zmax = 0.0;
    {
        double xmin = std::numeric_limits<double>::max(), xmax = -xmin;
        double ymin = xmin, ymax = -xmin;
        double zlo = xmin, zhi = -xmin;
        for (size_t i = 0; i < n; ++i)
        {
            const double x = cloud.x(i), y = cloud.y(i), z = cloud.z(i);
            xmin = std::min(xmin, x); xmax = std::max(xmax, x);
            ymin = std::min(ymin, y); ymax = std::max(ymax, y);
            zlo = std::min(zlo, z); zhi = std::max(zhi, z);
        }
        cx = 0.5 * (xmin + xmax);
        cy = 0.5 * (ymin + ymax);
        cz = 0.5 * (zlo + zhi);
        zmin = zlo; zmax = zhi;
    }
    const double zspan = zmax - zmin;
    const bool hasRgb = cloud.hasRgb();

    struct Proj { double sx, sy, depth; uint8_t r, g, b; };
    std::vector<Proj> proj(n);
    double minSx = std::numeric_limits<double>::max(), maxSx = -minSx;
    double minSy = minSx, maxSy = -minSx;
    for (size_t i = 0; i < n; ++i)
    {
        const double px = cloud.x(i) - cx;
        const double py = cloud.y(i) - cy;
        const double pz = cloud.z(i) - cz;
        Proj& p = proj[i];
        p.sx = px * rx + py * ry + pz * rz;
        p.sy = px * ux + py * uy + pz * uz;
        p.depth = px * fx + py * fy + pz * fz; // 越小越靠近相机
        if (hasRgb)
        {
            p.r = cloud.rgb[i * 3 + 0];
            p.g = cloud.rgb[i * 3 + 1];
            p.b = cloud.rgb[i * 3 + 2];
        }
        else
        {
            const double t = zspan > 1e-12 ? (static_cast<double>(cloud.z(i)) - zmin) / zspan : 0.5;
            jetColor(t, p.r, p.g, p.b);
        }
        minSx = std::min(minSx, p.sx); maxSx = std::max(maxSx, p.sx);
        minSy = std::min(minSy, p.sy); maxSy = std::max(maxSy, p.sy);
    }

    const int margin = 16;
    const int areaTop = std::min(topInset, height - 1);
    const int areaH = height - areaTop;
    const double spanX = std::max(maxSx - minSx, 1e-12);
    const double spanY = std::max(maxSy - minSy, 1e-12);
    const double availW = std::max(1, width - 2 * margin);
    const double availH = std::max(1, areaH - 2 * margin);
    const double scale = std::min(availW / spanX, availH / spanY);
    const double cSx = 0.5 * (minSx + maxSx);
    const double cSy = 0.5 * (minSy + maxSy);
    const double imgCx = 0.5 * width;
    const double imgCy = areaTop + 0.5 * areaH;

    out = cv::Mat(height, width, CV_8UC3, cv::Scalar(32, 32, 32));
    std::vector<float> zbuf(static_cast<size_t>(width) * height, std::numeric_limits<float>::max());

    const int ps = std::max(1, std::min(8, pointSize));
    const int half = ps / 2;
    for (size_t i = 0; i < n; ++i)
    {
        const Proj& p = proj[i];
        const double ix = imgCx + (p.sx - cSx) * scale;
        const double iy = imgCy - (p.sy - cSy) * scale;
        const int cx0 = static_cast<int>(std::lround(ix));
        const int cy0 = static_cast<int>(std::lround(iy));
        for (int oy = -half; oy < ps - half; ++oy)
        {
            const int y = cy0 + oy;
            if (y < areaTop || y >= height)
                continue;
            for (int ox = -half; ox < ps - half; ++ox)
            {
                const int x = cx0 + ox;
                if (x < 0 || x >= width)
                    continue;
                const size_t idx = static_cast<size_t>(y) * width + x;
                const float d = static_cast<float>(p.depth);
                if (d < zbuf[idx])
                {
                    zbuf[idx] = d;
                    out.at<cv::Vec3b>(y, x) = cv::Vec3b(p.b, p.g, p.r);
                }
            }
        }
    }
    return true;
}
} // namespace

ToolResult FormatTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult FormatTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();

    // 占位符 {0} {1} ... 逐个替换为对应输入值（固定小数位，纯 std::string 实现）
    std::string text = m_format;
    for (int i = 0; i < requiredInputCount(); ++i)
    {
        const double v = takeNumber(in, "V" + std::to_string(i));
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.*f", m_decimals < 0 ? 0 : m_decimals, v);
        const std::string ph = "{" + std::to_string(i) + "}";
        size_t pos = 0;
        while ((pos = text.find(ph, pos)) != std::string::npos)
        {
            text.replace(pos, ph.size(), buf);
            pos += std::char_traits<char>::length(buf);
        }
    }

    m_lastText = text;

    // 文字条高度（先算，供点云渲染避开顶部文字区）
    const cv::Size ts = cv::getTextSize(m_lastText, cv::FONT_HERSHEY_SIMPLEX, 0.55, 1, nullptr);
    const int barH = ts.height + 14;

    // 3D 图像汇入：InputCloud 有点云时渲染成图（640×480，优先于 InputImage）
    cv::Mat canvas;
    auto itc = in.find("InputCloud");
    if (itc != in.end())
    {
        if (const FPointCloudPtr* cp = std::any_cast<FPointCloudPtr>(&itc->second); cp && *cp && !(*cp)->empty())
            renderCloud(**cp, m_cloudAzimuthDeg, m_cloudElevationDeg, m_cloudPointSize,
                        640, 480, barH, canvas);
    }
    if (canvas.empty())
    {
        auto it = in.find("InputImage");
        if (it != in.end())
            if (const cv::Mat* m = std::any_cast<cv::Mat>(&it->second); m && !m->empty())
                canvas = m->clone();
    }
    if (canvas.empty())
        canvas = cv::Mat(120, 520, CV_8UC3, cv::Scalar(40, 40, 40));
    else if (canvas.channels() == 1)
        cv::cvtColor(canvas, canvas, cv::COLOR_GRAY2BGR);

    // 文字压一条半透明底色，保证在亮/暗图上都清楚
    cv::Mat overlay = canvas.clone();
    cv::rectangle(overlay, cv::Rect(0, 0, canvas.cols, barH), cv::Scalar(0, 0, 0), cv::FILLED);
    cv::addWeighted(overlay, 0.55, canvas, 0.45, 0, canvas);
    cv::putText(canvas, m_lastText, cv::Point(8, ts.height + 5),
                cv::FONT_HERSHEY_SIMPLEX, 0.55, cv::Scalar(0, 255, 120), 1, cv::LINE_AA);

    out["Text"] = m_lastText;
    out["OutputImage"] = canvas;
    return ToolResult::ToolOk;
}

void FormatTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void FormatTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string FormatTool::SaveParamsToJson() const
{
    FJsonObject o;
    o["format"] = FString(m_format);
    o["decimals"] = m_decimals;
    o["cloudAzimuthDeg"] = m_cloudAzimuthDeg;
    o["cloudElevationDeg"] = m_cloudElevationDeg;
    o["cloudPointSize"] = m_cloudPointSize;
    return FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
}

void FormatTool::LoadParamsFromJson(const std::string& json)
{
    FJsonObject o = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();
    m_format = o["format"].toString(FString(m_format)).toStdString();
    m_decimals = o["decimals"].toInt(m_decimals);
    m_cloudAzimuthDeg = o["cloudAzimuthDeg"].toDouble(m_cloudAzimuthDeg);
    m_cloudElevationDeg = o["cloudElevationDeg"].toDouble(m_cloudElevationDeg);
    m_cloudPointSize = o["cloudPointSize"].toInt(m_cloudPointSize);
    // 终端数量不再存参数，由 format 自动推导（旧工程里的 inputCount 字段直接忽略）
}

VF_REGISTER_TOOL_CUSTOM_PORTS(FormatTool, "FormatTool", "格式化", "逻辑", "format");
