#include "DelayTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>
#include <QJsonDocument>
#include <QJsonObject>
#include <chrono>
#include <thread>

DelayTool::DelayTool() = default;
DelayTool::~DelayTool() = default;

std::string DelayTool::ToolName()
{
    return "DelayTool";
}

void DelayTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();

    FTerminal in;
    in.name = "InputImage";
    in.type = PinType::Image;
    in.isInput = true;
    in.optional = true;
    ports.push_back(in);

    FTerminal out;
    out.name = "OutputImage";
    out.type = PinType::Image;
    out.isInput = false;
    ports.push_back(out);

    FTerminal elapsed;
    elapsed.name = "DelayMs";
    elapsed.type = PinType::Int;
    elapsed.isInput = false;
    elapsed.visibleByDefault = false; // 常量输出，平时不用看；需要时从终端树加回来
    ports.push_back(elapsed);
}

ToolResult DelayTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult DelayTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();

    const int ms = m_delayMs < 0 ? 0 : m_delayMs;
    if (ms > 0)
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));

    // 图像原样透传；没有输入就造一张占位图，保证下游拿得到东西
    cv::Mat canvas;
    auto it = in.find("InputImage");
    if (it != in.end())
        if (const cv::Mat* m = std::any_cast<cv::Mat>(&it->second); m && !m->empty())
            canvas = m->clone();

    if (canvas.empty())
    {
        canvas = cv::Mat(160, 400, CV_8UC3, cv::Scalar(40, 40, 40));
        cv::putText(canvas, cv::format("delay %d ms", ms), cv::Point(90, 90),
                    cv::FONT_HERSHEY_SIMPLEX, 0.6, cv::Scalar(200, 200, 200), 1, cv::LINE_AA);
    }

    out["OutputImage"] = canvas;
    out["DelayMs"] = ms;
    return ToolResult::ToolOk;
}

void DelayTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void DelayTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string DelayTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["delayMs"] = m_delayMs;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void DelayTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_delayMs = o["delayMs"].toInt(m_delayMs);
}

VF_REGISTER_TOOL_ICON(DelayTool, "DelayTool", "延时", "逻辑", "delay");
