#include "ImageThresholdTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

ImageThresholdTool::ImageThresholdTool() = default;
ImageThresholdTool::~ImageThresholdTool() = default;

std::string ImageThresholdTool::ToolName()
{
    return "ImageThresholdTool";
}

void ImageThresholdTool::GetTerminals(std::vector<FTerminal>& ports) const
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

ToolResult ImageThresholdTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult ImageThresholdTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    auto it = in.find("InputImage");
    if (it == in.end())
        return ToolResult::ToolError;
    const cv::Mat* src = std::any_cast<cv::Mat>(&it->second);
    if (!src || src->empty())
        return ToolResult::ToolError;

    cv::Mat gray;
    if (src->channels() == 3)
        cv::cvtColor(*src, gray, cv::COLOR_BGR2GRAY);
    else if (src->channels() == 4)
        cv::cvtColor(*src, gray, cv::COLOR_BGRA2GRAY);
    else
        gray = *src;

    if (gray.depth() != CV_8U)
    {
        cv::Mat converted;
        gray.convertTo(converted, CV_8U);
        gray = converted;
    }

    const int type = m_inverse ? cv::THRESH_BINARY_INV : cv::THRESH_BINARY;
    cv::Mat dst;

    if (m_mode == Adaptive)
    {
        int block = m_blockSize < 3 ? 3 : m_blockSize;
        if (block % 2 == 0)
            ++block;
        if (block > std::min(gray.cols, gray.rows) && std::min(gray.cols, gray.rows) >= 3)
            block = std::min(gray.cols, gray.rows) | 1;

        cv::adaptiveThreshold(gray, dst, m_maxValue, cv::ADAPTIVE_THRESH_MEAN_C, type, block, m_c);
    }
    else if (m_mode == Otsu)
    {
        cv::threshold(gray, dst, 0, m_maxValue, type | cv::THRESH_OTSU);
    }
    else
    {
        cv::threshold(gray, dst, m_threshold, m_maxValue, type);
    }

    if (dst.empty())
        return ToolResult::ToolError;

    out["OutputImage"] = dst;
    return ToolResult::ToolOk;
}

void ImageThresholdTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void ImageThresholdTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string ImageThresholdTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["mode"] = m_mode;
    o["threshold"] = m_threshold;
    o["maxValue"] = m_maxValue;
    o["inverse"] = m_inverse;
    o["blockSize"] = m_blockSize;
    o["c"] = m_c;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void ImageThresholdTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_mode = o["mode"].toInt(m_mode);
    m_threshold = o["threshold"].toDouble(m_threshold);
    m_maxValue = o["maxValue"].toInt(m_maxValue);
    m_inverse = o["inverse"].toBool(m_inverse);
    m_blockSize = o["blockSize"].toInt(m_blockSize);
    m_c = o["c"].toDouble(m_c);
}

VF_REGISTER_TOOL_ICON(ImageThresholdTool, "ImageThresholdTool", "二值化", "图像处理", "threshold");
