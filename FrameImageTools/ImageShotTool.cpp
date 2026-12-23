#include "ImageShotTool.h"
#include "FrameToolPlugin.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <opencv2/opencv.hpp>

ImageShotTool::ImageShotTool() = default;
ImageShotTool::~ImageShotTool() = default;
std::string ImageShotTool::ToolName()
{
    return "ImageShotTool";
}
void ImageShotTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath; // 参数由 JSON 序列化承载
}
void ImageShotTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}
void ImageShotTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal in;
    in.name = "InputImage";
    in.type = PinType::Image;
    in.isInput = true;
    ports.push_back(in);

    FTerminal out;
    out.name = "OutputImage";
    out.type = PinType::Image;
    out.isInput = false;
    ports.push_back(out);
}
bool ImageShotTool::getRoiRect(FRect* out) const
{
    if (out)
        *out = m_roiRect;
    return true; // 支持 ROI 编辑
}
void ImageShotTool::setRoiRect(const FRect& r)
{
    m_roiRect = r;
}
void ImageShotTool::LoadParamsFromJson(const std::string& json)
{ // 从 json 加载 ROI 参数
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    if (o.contains("x") || o.contains("y") || o.contains("width") || o.contains("height"))
    {
        m_roiRect.x = o["x"].toDouble();
        m_roiRect.y = o["y"].toDouble();
        m_roiRect.w = o["width"].toDouble();
        m_roiRect.h = o["height"].toDouble();
    }
}
std::string ImageShotTool::SaveParamsToJson() const
{ // 将 ROI 参数保存为 json
    if (!m_roiRect.valid())
        return std::string();
    QJsonObject o;
    o["x"] = m_roiRect.x;
    o["y"] = m_roiRect.y;
    o["width"] = m_roiRect.w;
    o["height"] = m_roiRect.h;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}
ToolResult ImageShotTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}
ToolResult ImageShotTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    auto it = in.find("InputImage");
    if (it == in.end() || it->second.type() != typeid(cv::Mat))
        return ToolResult::ToolError;
    const auto& img = std::any_cast<const cv::Mat&>(it->second);
    if (img.empty())
        return ToolResult::ToolError;

    if (!m_roiRect.valid())
        return ToolResult::ToolError;

    // 将 FRect 转换为 cv::Rect
    cv::Rect roi(static_cast<int>(m_roiRect.x), static_cast<int>(m_roiRect.y),
                 static_cast<int>(m_roiRect.w), static_cast<int>(m_roiRect.h));

    // 检查 ROI 是否在图像范围内
    if (roi.x < 0 || roi.y < 0 || roi.x + roi.width > img.cols || roi.y + roi.height > img.rows)
        return ToolResult::ToolError;

    cv::Mat croppedImg = img(roi).clone(); // 裁剪图像并复制数据
    out["OutputImage"] = croppedImg;
    return ToolResult::ToolOk;
}

// ROI 由宿主显示视图直接交互（双击节点进入 ROI 编辑，见 getRoiRect/setRoiRect 契约），
// 因此界面程序集不为其注册参数界面。
VF_REGISTER_TOOL_ICON(ImageShotTool, "ImageShotTool", "图像截取", "图像处理", "crop");
