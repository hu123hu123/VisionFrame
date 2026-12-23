#include "MirrorTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/core.hpp>
#include <QJsonDocument>
#include <QJsonObject>

MirrorTool::MirrorTool() = default;
MirrorTool::~MirrorTool() = default;

std::string MirrorTool::ToolName()
{
    return "MirrorTool";
}

void MirrorTool::GetTerminals(std::vector<FTerminal>& ports) const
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

ToolResult MirrorTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult MirrorTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    auto it = in.find("InputImage");
    if (it == in.end())
        return ToolResult::ToolError;
    const cv::Mat* src = std::any_cast<cv::Mat>(&it->second);
    if (!src || src->empty())
        return ToolResult::ToolError;

    // cv::flip: 0=绕 x 轴（上下），1=绕 y 轴（左右），-1=两者
    int code = 1;
    if (m_direction == Vertical)
        code = 0;
    else if (m_direction == Both)
        code = -1;

    cv::Mat dst;
    cv::flip(*src, dst, code);
    if (dst.empty())
        return ToolResult::ToolError;

    out["OutputImage"] = dst;
    return ToolResult::ToolOk;
}

void MirrorTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void MirrorTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string MirrorTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["direction"] = m_direction;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void MirrorTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_direction = o["direction"].toInt(m_direction);
}

VF_REGISTER_TOOL_ICON(MirrorTool, "MirrorTool", "镜像翻转", "图像处理", "mirror");
