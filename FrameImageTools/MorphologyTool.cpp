#include "MorphologyTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>
#include <QJsonDocument>
#include <QJsonObject>

MorphologyTool::MorphologyTool() = default;
MorphologyTool::~MorphologyTool() = default;

std::string MorphologyTool::ToolName()
{
    return "MorphologyTool";
}

void MorphologyTool::GetTerminals(std::vector<FTerminal>& ports) const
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

ToolResult MorphologyTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult MorphologyTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    auto it = in.find("InputImage");
    if (it == in.end())
        return ToolResult::ToolError;
    const cv::Mat* src = std::any_cast<cv::Mat>(&it->second);
    if (!src || src->empty())
        return ToolResult::ToolError;

    int k = m_kernelSize < 1 ? 1 : m_kernelSize;
    if (k % 2 == 0)
        ++k;

    int shape = cv::MORPH_RECT;
    if (m_shape == Ellipse)
        shape = cv::MORPH_ELLIPSE;
    else if (m_shape == Cross)
        shape = cv::MORPH_CROSS;

    const cv::Mat kernel = cv::getStructuringElement(shape, cv::Size(k, k));
    const int iterations = m_iterations < 1 ? 1 : m_iterations;

    cv::Mat dst;
    switch (m_op)
    {
    case Dilate:
        cv::dilate(*src, dst, kernel, cv::Point(-1, -1), iterations);
        break;
    case Open:
        cv::morphologyEx(*src, dst, cv::MORPH_OPEN, kernel, cv::Point(-1, -1), iterations);
        break;
    case Close:
        cv::morphologyEx(*src, dst, cv::MORPH_CLOSE, kernel, cv::Point(-1, -1), iterations);
        break;
    case Gradient:
        cv::morphologyEx(*src, dst, cv::MORPH_GRADIENT, kernel, cv::Point(-1, -1), iterations);
        break;
    case Erode:
    default:
        cv::erode(*src, dst, kernel, cv::Point(-1, -1), iterations);
        break;
    }

    if (dst.empty())
        return ToolResult::ToolError;

    out["OutputImage"] = dst;
    return ToolResult::ToolOk;
}

void MorphologyTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void MorphologyTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string MorphologyTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["opType"] = m_op;
    o["kernelShape"] = m_shape;
    o["kernelSize"] = m_kernelSize;
    o["iterations"] = m_iterations;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void MorphologyTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_op = o["opType"].toInt(m_op);
    m_shape = o["kernelShape"].toInt(m_shape);
    m_kernelSize = o["kernelSize"].toInt(m_kernelSize);
    m_iterations = o["iterations"].toInt(m_iterations);
}

VF_REGISTER_TOOL_ICON(MorphologyTool, "MorphologyTool", "形态学", "图像处理", "morphology");
