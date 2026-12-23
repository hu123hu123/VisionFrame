#include "ColorConvertTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>
#include <QJsonDocument>
#include <QJsonObject>

ColorConvertTool::ColorConvertTool() = default;
ColorConvertTool::~ColorConvertTool() = default;

std::string ColorConvertTool::ToolName()
{
    return "ColorConvertTool";
}

void ColorConvertTool::GetTerminals(std::vector<FTerminal>& ports) const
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

ToolResult ColorConvertTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult ColorConvertTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    auto it = in.find("InputImage");
    if (it == in.end())
        return ToolResult::ToolError;
    const cv::Mat* src = std::any_cast<cv::Mat>(&it->second);
    if (!src || src->empty())
        return ToolResult::ToolError;

    cv::Mat work = *src;
    if (work.channels() == 4)
        cv::cvtColor(work, work, cv::COLOR_BGRA2BGR);

    cv::Mat dst;
    switch (m_target)
    {
    case ToHSV:
        if (work.channels() == 1)
            cv::cvtColor(work, work, cv::COLOR_GRAY2BGR);
        cv::cvtColor(work, dst, cv::COLOR_BGR2HSV);
        break;
    case ToLab:
        if (work.channels() == 1)
            cv::cvtColor(work, work, cv::COLOR_GRAY2BGR);
        cv::cvtColor(work, dst, cv::COLOR_BGR2Lab);
        break;
    case ToRGB:
        if (work.channels() == 1)
            cv::cvtColor(work, work, cv::COLOR_GRAY2BGR);
        cv::cvtColor(work, dst, cv::COLOR_BGR2RGB);
        break;
    case ToGray:
    default:
        if (work.channels() == 1)
            dst = work.clone();
        else
            cv::cvtColor(work, dst, cv::COLOR_BGR2GRAY);
        break;
    }

    // 只取某一路通道（例如 HSV 的 H 通道做颜色分离）
    if (m_channel >= 0 && dst.channels() > 1 && m_channel < dst.channels())
    {
        std::vector<cv::Mat> ch;
        cv::split(dst, ch);
        ch[m_channel].copyTo(dst);
    }

    if (dst.empty())
        return ToolResult::ToolError;

    out["OutputImage"] = dst;
    return ToolResult::ToolOk;
}

void ColorConvertTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void ColorConvertTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string ColorConvertTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["target"] = m_target;
    o["channel"] = m_channel;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void ColorConvertTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_target = o["target"].toInt(m_target);
    m_channel = o["channel"].toInt(m_channel);
}

VF_REGISTER_TOOL_ICON(ColorConvertTool, "ColorConvertTool", "色彩转换", "图像处理", "color-convert");
