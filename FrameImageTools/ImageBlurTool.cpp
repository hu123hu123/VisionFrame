#include "ImageBlurTool.h"
#include "FrameToolPlugin.h"
#include <opencv2/opencv.hpp>
#include <QJsonDocument>
#include <QJsonObject>

ImageBlurTool::ImageBlurTool() = default;
ImageBlurTool::~ImageBlurTool() = default;

std::string ImageBlurTool::ToolName()
{
    return "ImageBlurTool";
}

void ImageBlurTool::GetTerminals(std::vector<FTerminal>& ports) const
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

ToolResult ImageBlurTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult ImageBlurTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    auto it = in.find("InputImage");
    if (it == in.end())
        return ToolResult::ToolError;
    const cv::Mat* src = std::any_cast<cv::Mat>(&it->second);
    if (!src || src->empty())
        return ToolResult::ToolError;

    // 核大小必须是正奇数
    int k = m_kernelSize < 1 ? 1 : m_kernelSize;
    if (k % 2 == 0)
        ++k;

    cv::Mat dst;
    switch (m_filterType)
    {
    case Mean:
        cv::blur(*src, dst, cv::Size(k, k));
        break;
    case Median:
        if (src->depth() != CV_8U)
            src->convertTo(dst, CV_8U);
        else
            dst = *src;
        cv::medianBlur(dst, dst, k);
        break;
    case Bilateral:
    {
        const int d = m_diameter < 1 ? 1 : m_diameter;
        cv::Mat bgr;
        if (src->channels() == 1)
            cv::cvtColor(*src, bgr, cv::COLOR_GRAY2BGR);
        else
            bgr = *src;

        // sigma <= 0 时用 OpenCV 的默认推荐值
        const double sigmaColor = m_sigma > 0.0 ? m_sigma : 75.0;
        const double sigmaSpace = m_sigma > 0.0 ? m_sigma : 75.0;
        cv::bilateralFilter(bgr, dst, d, sigmaColor, sigmaSpace);
        break;
    }
    case Gaussian:
    default:
        cv::GaussianBlur(*src, dst, cv::Size(k, k), m_sigma);
        break;
    }

    if (dst.empty())
        return ToolResult::ToolError;

    out["OutputImage"] = dst;
    return ToolResult::ToolOk;
}

void ImageBlurTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void ImageBlurTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string ImageBlurTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["filterType"] = m_filterType;
    o["kernelSize"] = m_kernelSize;
    o["sigma"] = m_sigma;
    o["diameter"] = m_diameter;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void ImageBlurTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_filterType = o["filterType"].toInt(m_filterType);
    m_kernelSize = o["kernelSize"].toInt(m_kernelSize);
    m_sigma = o["sigma"].toDouble(m_sigma);
    m_diameter = o["diameter"].toInt(m_diameter);
}

// 参数界面由界面程序集（FrameImageToolsUI）按 typeId 注册，工具侧不含任何 UI 代码。
VF_REGISTER_TOOL_ICON(ImageBlurTool, "ImageBlurTool", "图像滤波", "图像处理", "filter");
