#include "ImageSaveTool.h"
#include "FJson.h"
#include "FrameToolPlugin.h"
#include <opencv2/opencv.hpp>

ImageSaveTool::ImageSaveTool()
{
}

ImageSaveTool::~ImageSaveTool()
{
}

std::string ImageSaveTool::ToolName()
{
    return "ImageSaveTool";
}

ToolResult ImageSaveTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult ImageSaveTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    (void)out;
    out.clear();
    if (m_savePath.empty())
        return ToolResult::ToolError;
    auto it = in.find("InputImage");
    if (it == in.end() || it->second.type() != typeid(cv::Mat))
        return ToolResult::ToolError;
    const auto& img = std::any_cast<const cv::Mat&>(it->second);
    if (img.empty())
        return ToolResult::ToolError;
    FrameToolBase::ensureParentDir(m_savePath);
    if (!cv::imwrite(m_savePath, img))
        return ToolResult::ToolError;
    return ToolResult::ToolOk;
}

void ImageSaveTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath; // 参数由 JSON 序列化承载
}

void ImageSaveTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}
std::string ImageSaveTool::SaveParamsToJson() const
{
    FJsonObject o;
    o["savePath"] = FString::fromStdString(m_savePath);
    return FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
}

void ImageSaveTool::LoadParamsFromJson(const std::string& json)
{
    FJsonObject o = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();
    m_savePath = o["savePath"].toString().toStdString();
}
void ImageSaveTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    // Implementation for getting the ports of the image save tool
        ports.clear();
    FTerminal in;
    in.name = "InputImage";
    in.type = PinType::Image;
    in.isInput = true;
    ports.push_back(in);
}

// 参数界面由界面程序集（FrameImageToolsUI）按 typeId 注册，工具侧不含任何 UI 代码。
VF_REGISTER_TOOL_ICON(ImageSaveTool, "ImageSaveTool", "图像保存", "图像处理", "save");