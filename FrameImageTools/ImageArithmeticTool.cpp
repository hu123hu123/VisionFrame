#include "ImageArithmeticTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>

ImageArithmeticTool::ImageArithmeticTool() = default;
ImageArithmeticTool::~ImageArithmeticTool() = default;

std::string ImageArithmeticTool::ToolName()
{
    return "ImageArithmeticTool";
}

void ImageArithmeticTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();

    FTerminal a;
    a.name = "InputImage";
    a.type = PinType::Image;
    a.isInput = true;
    ports.push_back(a);

    FTerminal b;
    b.name = "InputImage2";
    b.type = PinType::Image;
    b.isInput = true;
    b.optional = true; // 不接第二路时与常数运算
    ports.push_back(b);

    FTerminal out;
    out.name = "OutputImage";
    out.type = PinType::Image;
    out.isInput = false;
    ports.push_back(out);
}

ToolResult ImageArithmeticTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult ImageArithmeticTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    auto itA = in.find("InputImage");
    if (itA == in.end())
        return ToolResult::ToolError;
    const cv::Mat* a = std::any_cast<cv::Mat>(&itA->second);
    if (!a || a->empty())
        return ToolResult::ToolError;

    // 第二输入可选：尺寸不一致时缩放到与第一路一致
    cv::Mat b;
    auto itB = in.find("InputImage2");
    if (itB != in.end())
    {
        if (const cv::Mat* mb = std::any_cast<cv::Mat>(&itB->second); mb && !mb->empty())
        {
            if (mb->size() != a->size())
                cv::resize(*mb, b, a->size(), 0, 0, cv::INTER_LINEAR);
            else
                b = *mb;
        }
    }

    const bool useSecond = !b.empty();
    if (useSecond && b.channels() != a->channels())
    {
        if (b.channels() == 1)
            cv::cvtColor(b, b, cv::COLOR_GRAY2BGR);
        else if (b.channels() == 3 && a->channels() == 1)
            cv::cvtColor(b, b, cv::COLOR_BGR2GRAY);
    }

    cv::Mat dst;
    if (useSecond)
    {
        switch (m_op)
        {
        case Subtract: cv::subtract(*a, b, dst); break;
        case AbsDiff:  cv::absdiff(*a, b, dst); break;
        case Multiply: cv::multiply(*a, b, dst); break;
        case BitAnd:   cv::bitwise_and(*a, b, dst); break;
        case BitOr:    cv::bitwise_or(*a, b, dst); break;
        case BitXor:   cv::bitwise_xor(*a, b, dst); break;
        case Add:
        default:       cv::add(*a, b, dst); break;
        }
    }
    else
    {
        // 与常数运算：先按 8 位饱和截断，避免溢出
        cv::Mat ones(a->size(), a->type(), cv::Scalar::all(m_constant));
        switch (m_op)
        {
        case Subtract: cv::subtract(*a, ones, dst); break;
        case AbsDiff:  cv::absdiff(*a, ones, dst); break;
        case Multiply: cv::multiply(*a, ones, dst); break;
        case BitAnd:   cv::bitwise_and(*a, ones, dst); break;
        case BitOr:    cv::bitwise_or(*a, ones, dst); break;
        case BitXor:   cv::bitwise_xor(*a, ones, dst); break;
        case Add:
        default:       cv::add(*a, ones, dst); break;
        }
    }

    if (dst.empty())
        return ToolResult::ToolError;

    if (std::abs(m_gain - 1.0) > 1e-6)
        dst.convertTo(dst, -1, m_gain, 0.0);

    out["OutputImage"] = dst;
    return ToolResult::ToolOk;
}

void ImageArithmeticTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void ImageArithmeticTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string ImageArithmeticTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["opType"] = m_op;
    o["constant"] = m_constant;
    o["gain"] = m_gain;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void ImageArithmeticTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_op = o["opType"].toInt(m_op);
    m_constant = o["constant"].toDouble(m_constant);
    m_gain = o["gain"].toDouble(m_gain);
}

VF_REGISTER_TOOL_ICON(ImageArithmeticTool, "ImageArithmeticTool", "图像运算", "图像处理", "arithmetic");
