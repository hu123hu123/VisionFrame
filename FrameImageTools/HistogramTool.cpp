#include "HistogramTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>
#include <QJsonDocument>
#include <QJsonObject>

HistogramTool::HistogramTool() = default;
HistogramTool::~HistogramTool() = default;

std::string HistogramTool::ToolName()
{
    return "HistogramTool";
}

void HistogramTool::GetTerminals(std::vector<FTerminal>& ports) const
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

ToolResult HistogramTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult HistogramTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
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
    if (work.depth() != CV_8U)
    {
        cv::Mat converted;
        work.convertTo(converted, CV_8U);
        work = converted;
    }

    const int tile = m_tileSize < 1 ? 8 : m_tileSize;
    const auto applyTo = [this, tile](cv::Mat& plane) {
        if (m_mode == Clahi)
        {
            cv::Ptr<cv::CLAHE> clahe = cv::createCLAHE(m_clipLimit <= 0 ? 2.0 : m_clipLimit,
                                                       cv::Size(tile, tile));
            clahe->apply(plane, plane);
        }
        else
        {
            cv::equalizeHist(plane, plane);
        }
    };

    cv::Mat dst;
    if (work.channels() == 1)
    {
        dst = work.clone();
        applyTo(dst);
    }
    else
    {
        // 彩色：只均衡亮度通道，避免偏色
        cv::Mat ycrcb;
        cv::cvtColor(work, ycrcb, cv::COLOR_BGR2YCrCb);
        std::vector<cv::Mat> planes;
        cv::split(ycrcb, planes);
        applyTo(planes[0]);
        cv::merge(planes, ycrcb);
        cv::cvtColor(ycrcb, dst, cv::COLOR_YCrCb2BGR);
    }

    if (dst.empty())
        return ToolResult::ToolError;

    out["OutputImage"] = dst;
    return ToolResult::ToolOk;
}

void HistogramTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void HistogramTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string HistogramTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["mode"] = m_mode;
    o["clipLimit"] = m_clipLimit;
    o["tileSize"] = m_tileSize;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void HistogramTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_mode = o["mode"].toInt(m_mode);
    m_clipLimit = o["clipLimit"].toDouble(m_clipLimit);
    m_tileSize = o["tileSize"].toInt(m_tileSize);
}

VF_REGISTER_TOOL_ICON(HistogramTool, "HistogramTool", "直方图均衡", "图像处理", "histogram");
