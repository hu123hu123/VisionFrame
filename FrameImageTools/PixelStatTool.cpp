#include "PixelStatTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

PixelStatTool::PixelStatTool() = default;
PixelStatTool::~PixelStatTool() = default;

std::string PixelStatTool::ToolName()
{
    return "PixelStatTool";
}

void PixelStatTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal in;
    in.name = "InputImage";
    in.type = PinType::Image;
    in.isInput = true;
    ports.push_back(in);

    FTerminal img;
    img.name = "OutputImage";
    img.type = PinType::Image;
    img.isInput = false;
    ports.push_back(img);

    const char* doubleNames[] = { "Mean", "StdDev", "Min", "Max" };
    for (const char* name : doubleNames)
    {
        FTerminal p;
        p.name = name;
        p.type = PinType::Double;
        p.isInput = false;
        ports.push_back(p);
    }

    FTerminal cnt;
    cnt.name = "PixelCount";
    cnt.type = PinType::Int;
    cnt.isInput = false;
    ports.push_back(cnt);
}

bool PixelStatTool::getRoiRect(FRect* out) const
{
    if (out)
        *out = m_roi;
    return true;
}

void PixelStatTool::setRoiRect(const FRect& r)
{
    m_roi = r;
}

ToolResult PixelStatTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PixelStatTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_mean = m_stdDev = m_min = m_max = 0.0;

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

    cv::Rect roi(0, 0, gray.cols, gray.rows);
    if (m_roi.valid())
    {
        const cv::Rect want(static_cast<int>(m_roi.x), static_cast<int>(m_roi.y),
                            static_cast<int>(m_roi.w), static_cast<int>(m_roi.h));
        roi = want & cv::Rect(0, 0, gray.cols, gray.rows);
        if (roi.width < 1 || roi.height < 1)
            return ToolResult::ToolError;
    }

    cv::Mat patch = gray(roi);
    cv::Scalar mean, stddev;
    cv::meanStdDev(patch, mean, stddev);

    double minVal = 0.0, maxVal = 0.0;
    cv::minMaxLoc(patch, &minVal, &maxVal);

    m_mean = mean[0];
    m_stdDev = stddev[0];
    m_min = minVal;
    m_max = maxVal;

    cv::Mat vis = src->clone();
    if (vis.channels() == 1)
        cv::cvtColor(vis, vis, cv::COLOR_GRAY2BGR);
    if (m_roi.valid())
    {
        cv::rectangle(vis, roi, cv::Scalar(0, 255, 255), 2, cv::LINE_AA);
        // ROI 外压暗，视线集中在统计区域
        cv::Mat shade = vis.clone();
        cv::rectangle(shade, roi, cv::Scalar(0, 0, 0), cv::FILLED);
        cv::addWeighted(shade, 0.45, vis, 0.55, 0, vis);
        cv::rectangle(vis, roi, cv::Scalar(0, 255, 255), 2, cv::LINE_AA);
    }

    const std::string text = cv::format("mean=%.2f  std=%.2f  min=%.0f  max=%.0f  n=%d",
                                        m_mean, m_stdDev, m_min, m_max, roi.width * roi.height);
    const int baseY = std::max(18, roi.y - 8);
    cv::putText(vis, text, cv::Point(std::max(4, roi.x), baseY),
                cv::FONT_HERSHEY_SIMPLEX, 0.5, cv::Scalar(0, 255, 0), 1, cv::LINE_AA);

    out["OutputImage"] = vis;
    out["Mean"] = m_mean;
    out["StdDev"] = m_stdDev;
    out["Min"] = m_min;
    out["Max"] = m_max;
    out["PixelCount"] = roi.width * roi.height;
    return ToolResult::ToolOk;
}

void PixelStatTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void PixelStatTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string PixelStatTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["x"] = m_roi.x;
    o["y"] = m_roi.y;
    o["width"] = m_roi.w;
    o["height"] = m_roi.h;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void PixelStatTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_roi.x = o["x"].toDouble(m_roi.x);
    m_roi.y = o["y"].toDouble(m_roi.y);
    m_roi.w = o["width"].toDouble(m_roi.w);
    m_roi.h = o["height"].toDouble(m_roi.h);
}

VF_REGISTER_TOOL_ICON(PixelStatTool, "PixelStatTool", "像素统计", "测量", "pixel-stat");
