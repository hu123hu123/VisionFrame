#include "ResizeTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

ResizeTool::ResizeTool() = default;
ResizeTool::~ResizeTool() = default;

std::string ResizeTool::ToolName()
{
    return "ResizeTool";
}

void ResizeTool::GetTerminals(std::vector<FTerminal>& ports) const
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

ToolResult ResizeTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult ResizeTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    auto it = in.find("InputImage");
    if (it == in.end())
        return ToolResult::ToolError;
    const cv::Mat* src = std::any_cast<cv::Mat>(&it->second);
    if (!src || src->empty())
        return ToolResult::ToolError;

    cv::Size target;
    if (m_mode == BySize)
    {
        target = cv::Size(std::max(1, m_width), std::max(1, m_height));
    }
    else
    {
        const double s = m_scale <= 0.0 ? 1.0 : m_scale;
        target = cv::Size(std::max(1, cvRound(src->cols * s)), std::max(1, cvRound(src->rows * s)));
    }

    cv::Mat dst;
    cv::resize(*src, dst, target, 0, 0, m_interp);
    if (dst.empty())
        return ToolResult::ToolError;

    out["OutputImage"] = dst;
    return ToolResult::ToolOk;
}

void ResizeTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void ResizeTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string ResizeTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["mode"] = m_mode;
    o["scale"] = m_scale;
    o["width"] = m_width;
    o["height"] = m_height;
    o["interpolation"] = m_interp;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void ResizeTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_mode = o["mode"].toInt(m_mode);
    m_scale = o["scale"].toDouble(m_scale);
    m_width = o["width"].toInt(m_width);
    m_height = o["height"].toInt(m_height);
    m_interp = o["interpolation"].toInt(m_interp);
}

VF_REGISTER_TOOL_ICON(ResizeTool, "ResizeTool", "图像缩放", "图像处理", "resize");
