#include "ImageEnhanceTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>

ImageEnhanceTool::ImageEnhanceTool() = default;
ImageEnhanceTool::~ImageEnhanceTool() = default;

std::string ImageEnhanceTool::ToolName()
{
    return "ImageEnhanceTool";
}

void ImageEnhanceTool::GetTerminals(std::vector<FTerminal>& ports) const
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

ToolResult ImageEnhanceTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult ImageEnhanceTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    auto it = in.find("InputImage");
    if (it == in.end())
        return ToolResult::ToolError;
    const cv::Mat* src = std::any_cast<cv::Mat>(&it->second);
    if (!src || src->empty())
        return ToolResult::ToolError;

    cv::Mat work = *src;
    if (work.depth() != CV_8U)
    {
        cv::Mat converted;
        work.convertTo(converted, CV_8U);
        work = converted;
    }

    // 亮度/对比度：像素线性变换 dst = src * contrast + brightness
    cv::Mat dst;
    work.convertTo(dst, -1, m_contrast, m_brightness);

    // Gamma：查表（只对 8 位有效）
    if (std::abs(m_gamma - 1.0) > 1e-3)
    {
        const double g = m_gamma < 0.01 ? 0.01 : m_gamma;
        unsigned char lut[256];
        for (int i = 0; i < 256; ++i)
            lut[i] = cv::saturate_cast<unsigned char>(std::pow(i / 255.0, g) * 255.0);

        cv::Mat lutMat(1, 256, CV_8U, lut);
        cv::LUT(dst, lutMat, dst);
    }

    if (dst.empty())
        return ToolResult::ToolError;

    out["OutputImage"] = dst;
    return ToolResult::ToolOk;
}

void ImageEnhanceTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void ImageEnhanceTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string ImageEnhanceTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["brightness"] = m_brightness;
    o["contrast"] = m_contrast;
    o["gamma"] = m_gamma;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void ImageEnhanceTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_brightness = o["brightness"].toDouble(m_brightness);
    m_contrast = o["contrast"].toDouble(m_contrast);
    m_gamma = o["gamma"].toDouble(m_gamma);
}

VF_REGISTER_TOOL_ICON(ImageEnhanceTool, "ImageEnhanceTool", "图像增强", "图像处理", "enhance");
