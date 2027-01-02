#include "DepthImageSourceTool.h"
#include "RangeImage.h"
#include "FJson.h"
#include "FrameToolPlugin.h"

#include <cstdio>
#include <limits>
#include <utility>

#include <opencv2/imgcodecs.hpp>

DepthImageSourceTool::DepthImageSourceTool() = default;
DepthImageSourceTool::~DepthImageSourceTool() = default;

void DepthImageSourceTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal img;
    img.name = "OutputImage";
    img.type = PinType::RangeImage;
    img.isInput = false;
    ports.push_back(img);

    // 彩色图只有配置了路径才存在（GetTerminals 只依赖已加载参数，面板改路径后须重建终端）
    if (!m_colorPath.empty())
    {
        FTerminal c;
        c.name = "ColorImage";
        c.type = PinType::Image;
        c.isInput = false;
        c.visibleByDefault = false;
        ports.push_back(c);
    }

    FTerminal valid;
    valid.name = "ValidPixels";
    valid.type = PinType::Int;
    valid.isInput = false;
    valid.visibleByDefault = false;
    ports.push_back(valid);
}

ToolResult DepthImageSourceTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult DepthImageSourceTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    (void)in;
    out.clear();
    m_lastError.clear();

    if (m_depthPath.empty())
    {
        m_lastError = "未设置深度图路径 depthPath";
        return ToolResult::ToolError;
    }
    if (m_model != ModelScaleOffset && m_model != ModelPinhole)
    {
        m_lastError = "坐标模型无效（应为 0=ScaleOffset / 1=Pinhole）";
        return ToolResult::ToolError;
    }

    // 16 位深度必须走 IMREAD_UNCHANGED，否则 OpenCV 默认按 8 位截断
    const cv::Mat raw = cv::imread(m_depthPath, cv::IMREAD_UNCHANGED);
    if (raw.empty())
    {
        m_lastError = "深度图读取失败（路径不存在或格式不支持）：" + m_depthPath;
        return ToolResult::ToolError;
    }
    const int type = raw.type();
    if (raw.channels() != 1 || (type != CV_8UC1 && type != CV_16UC1 && type != CV_32FC1))
    {
        m_lastError = "深度图必须是单通道 8U / 16U / 32F（当前通道数 " +
                      std::to_string(raw.channels()) + "）";
        return ToolResult::ToolError;
    }
    // 整数深度要 zScale 才能换算成米；坐标换算要么 ScaleOffset 的 xScale/yScale，要么 Pinhole 的 fx/fy
    const bool lacksScale = (type != CV_32FC1 && m_zScale == 0.0);
    const bool lacksCoord = (m_model == ModelPinhole) ? (m_fx == 0.0 || m_fy == 0.0)
                                                      : (m_xScale == 0.0 || m_yScale == 0.0);
    if (lacksScale || lacksCoord)
    {
        m_lastError = "深度图未填写尺度/内参（本工具不做隐式推断）";
        return ToolResult::ToolError;
    }

    const float nan = std::numeric_limits<float>::quiet_NaN();
    FRangeImage img;
    img.width = raw.cols;
    img.height = raw.rows;
    img.depth.assign(static_cast<size_t>(raw.cols) * raw.rows, nan);
    img.model = (m_model == ModelPinhole) ? FRangeImage::Pinhole : FRangeImage::ScaleOffset;
    img.xScale = m_xScale;
    img.yScale = m_yScale;
    img.xOffset = m_xOffset;
    img.yOffset = m_yOffset;
    img.fx = m_fx;
    img.fy = m_fy;
    img.cx = m_cx;
    img.cy = m_cy;
    img.zScale = m_zScale;
    img.zOffset = m_zOffset;
    img.invalidRaw = m_invalidRaw;
    img.coordinateSpace = m_coordinateSpace;
    img.timestamp = 0.0; // sidecar 时间戳属 P1-06，本批恒 0

    int valid = 0;
    for (int v = 0; v < raw.rows; ++v)
    {
        for (int u = 0; u < raw.cols; ++u)
        {
            float z = nan;
            if (type == CV_32FC1)
            {
                z = raw.at<float>(v, u); // 32F 已是米，NaN 原样保留（也是无效像素）
            }
            else
            {
                const double r = static_cast<double>(type == CV_16UC1 ? raw.at<uint16_t>(v, u)
                                                                     : raw.at<uint8_t>(v, u));
                if (r != m_invalidRaw)
                    z = static_cast<float>(r * m_zScale + m_zOffset);
            }
            img.depth[static_cast<size_t>(v) * img.width + u] = z;
            if (z == z)
                ++valid;
        }
    }

    cv::Mat color;
    if (!m_colorPath.empty())
    {
        color = cv::imread(m_colorPath, cv::IMREAD_COLOR);
        if (color.empty())
        {
            m_lastError = "彩色图读取失败（路径不存在或格式不支持）：" + m_colorPath;
            return ToolResult::ToolError;
        }
        if (color.cols != img.width || color.rows != img.height)
        {
            char buf[160];
            std::snprintf(buf, sizeof(buf), "ColorImage 与深度图尺寸不一致（%d×%d ≠ %d×%d）",
                          color.cols, color.rows, img.width, img.height);
            m_lastError = buf;
            return ToolResult::ToolError;
        }
    }

    img.frameId = ++m_frameId; // 与对齐彩色图配对用的帧号，只在成功读取时自增

    auto outImg = std::make_shared<FRangeImage>(std::move(img));
    out["OutputImage"] = FRangeImagePtr(outImg);
    if (!color.empty())
        out["ColorImage"] = color;
    out["ValidPixels"] = valid;
    return ToolResult::ToolOk;
}

void DepthImageSourceTool::LoadParam(std::string) {}
void DepthImageSourceTool::SaveParam(std::string) {}

std::string DepthImageSourceTool::SaveParamsToJson() const
{
    FJsonObject o;
    o["depthPath"] = FString::fromStdString(m_depthPath);
    o["colorPath"] = FString::fromStdString(m_colorPath);
    o["model"] = m_model;
    o["xScale"] = m_xScale;
    o["yScale"] = m_yScale;
    o["xOffset"] = m_xOffset;
    o["yOffset"] = m_yOffset;
    o["fx"] = m_fx;
    o["fy"] = m_fy;
    o["cx"] = m_cx;
    o["cy"] = m_cy;
    o["zScale"] = m_zScale;
    o["zOffset"] = m_zOffset;
    o["invalidRaw"] = m_invalidRaw;
    o["coordinateSpace"] = FString::fromStdString(m_coordinateSpace);
    return FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
}

void DepthImageSourceTool::LoadParamsFromJson(const std::string& json)
{
    const FJsonObject o = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();
    m_depthPath = o["depthPath"].toString(FString::fromStdString(m_depthPath)).toStdString();
    m_colorPath = o["colorPath"].toString(FString::fromStdString(m_colorPath)).toStdString();
    m_model = o["model"].toInt(m_model);
    m_xScale = o["xScale"].toDouble(m_xScale);
    m_yScale = o["yScale"].toDouble(m_yScale);
    m_xOffset = o["xOffset"].toDouble(m_xOffset);
    m_yOffset = o["yOffset"].toDouble(m_yOffset);
    m_fx = o["fx"].toDouble(m_fx);
    m_fy = o["fy"].toDouble(m_fy);
    m_cx = o["cx"].toDouble(m_cx);
    m_cy = o["cy"].toDouble(m_cy);
    m_zScale = o["zScale"].toDouble(m_zScale);
    m_zOffset = o["zOffset"].toDouble(m_zOffset);
    m_invalidRaw = o["invalidRaw"].toDouble(m_invalidRaw);
    m_coordinateSpace = o["coordinateSpace"].toString(FString::fromStdString(m_coordinateSpace)).toStdString();
}

VF_REGISTER_TOOL_ICON(DepthImageSourceTool, "DepthImageSourceTool", "深度图读取", "3D", "cloud-depth");
