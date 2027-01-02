#include "PointCloudToRangeTool.h"
#include "CloudUtil.h"
#include "FJson.h"
#include "FrameToolPlugin.h"

#include <utility>

PointCloudToRangeTool::PointCloudToRangeTool() = default;
PointCloudToRangeTool::~PointCloudToRangeTool() = default;

void PointCloudToRangeTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal in;
    in.name = "Input";
    in.type = PinType::PointCloud;
    in.isInput = true;
    ports.push_back(in);

    FTerminal img;
    img.name = "OutputImage";
    img.type = PinType::RangeImage;
    img.isInput = false;
    ports.push_back(img);

    for (const char* name : { "Width", "Height", "ValidPixels" })
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Int;
        t.isInput = false;
        t.visibleByDefault = false;
        ports.push_back(t);
    }
}

ToolResult PointCloudToRangeTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudToRangeTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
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
    // 不做隐式尺度推断：像素尺度为 0 就没法把 XY 落到像素上，直接报错（负值合法，表示轴翻转）
    if (m_xScale == 0.0 || m_yScale == 0.0)
    {
        m_lastError = "深度图未填写栅格尺度 xScale/yScale（本工具不做隐式尺度推断）";
        return ToolResult::ToolError;
    }

    FRangeImage::Options o;
    o.width = m_width;
    o.height = m_height;
    o.xScale = m_xScale;
    o.yScale = m_yScale;
    o.xOffset = m_xOffset;
    o.yOffset = m_yOffset;
    o.invalidRaw = m_invalidRaw;
    o.coordinateSpace = m_coordinateSpace;

    // 同像素多点取最小 Z（相机视线上的最近可见面），与 VP 的 visible pixel 语义一致；
    // 遮挡/重叠点只能靠调用方用更细的栅格规避（FarthestZ/MeanZ 留 P1-02）。
    FRangeImage img;
    img.fromPointCloud(*src, o);
    // fromPointCloud 开头会 *this = FRangeImage() 整体复位，量化信息必须在这之后写，否则被清成 0
    img.zScale = m_zScale;
    img.zOffset = m_zOffset;

    if (img.empty())
    {
        m_lastError = "点云投影后深度图为空（检查 xScale/yScale 与点云坐标范围）";
        return ToolResult::ToolError;
    }

    auto outImg = std::make_shared<FRangeImage>(std::move(img));
    int valid = 0;
    for (float v : outImg->depth)
    {
        if (v == v)     // NaN 自比较为假 = 无效像素
            ++valid;
    }

    out["OutputImage"] = FRangeImagePtr(outImg);
    out["Width"] = outImg->width;
    out["Height"] = outImg->height;
    out["ValidPixels"] = valid;
    return ToolResult::ToolOk;
}

void PointCloudToRangeTool::LoadParam(std::string) {}
void PointCloudToRangeTool::SaveParam(std::string) {}

std::string PointCloudToRangeTool::SaveParamsToJson() const
{
    FJsonObject o;
    o["xScale"] = m_xScale;
    o["yScale"] = m_yScale;
    o["xOffset"] = m_xOffset;
    o["yOffset"] = m_yOffset;
    o["zScale"] = m_zScale;
    o["zOffset"] = m_zOffset;
    o["invalidRaw"] = m_invalidRaw;
    o["coordinateSpace"] = FString::fromStdString(m_coordinateSpace);
    o["width"] = m_width;
    o["height"] = m_height;
    return FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
}

void PointCloudToRangeTool::LoadParamsFromJson(const std::string& json)
{
    const FJsonObject o = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();
    m_xScale = o["xScale"].toDouble(m_xScale);
    m_yScale = o["yScale"].toDouble(m_yScale);
    m_xOffset = o["xOffset"].toDouble(m_xOffset);
    m_yOffset = o["yOffset"].toDouble(m_yOffset);
    m_zScale = o["zScale"].toDouble(m_zScale);
    m_zOffset = o["zOffset"].toDouble(m_zOffset);
    m_invalidRaw = o["invalidRaw"].toDouble(m_invalidRaw);
    m_coordinateSpace = o["coordinateSpace"].toString(FString::fromStdString(m_coordinateSpace)).toStdString();
    m_width = o["width"].toInt(m_width);
    m_height = o["height"].toInt(m_height);
}

VF_REGISTER_TOOL_ICON(PointCloudToRangeTool, "PointCloudToRangeTool", "点云转深度图", "3D", "cloud-height");
