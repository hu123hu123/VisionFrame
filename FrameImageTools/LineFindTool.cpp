#include "LineFindTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>

LineFindTool::LineFindTool() = default;
LineFindTool::~LineFindTool() = default;

std::string LineFindTool::ToolName()
{
    return "LineFindTool";
}

void LineFindTool::GetTerminals(std::vector<FTerminal>& ports) const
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

    FTerminal cnt;
    cnt.name = "LineCount";
    cnt.type = PinType::Int;
    cnt.isInput = false;
    ports.push_back(cnt);

    FTerminal ang;
    ang.name = "Angle";
    ang.type = PinType::Double;
    ang.isInput = false;
    ports.push_back(ang);
}

bool LineFindTool::getRoiRect(FRect* out) const
{
    if (out)
        *out = m_roi;
    return true;
}

void LineFindTool::setRoiRect(const FRect& r)
{
    m_roi = r;
}

ToolResult LineFindTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult LineFindTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_lines.clear();
    m_angle = 0.0;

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

    cv::Rect roi(0, 0, gray.cols, gray.rows);
    if (m_roi.valid())
    {
        const cv::Rect want(static_cast<int>(m_roi.x), static_cast<int>(m_roi.y),
                            static_cast<int>(m_roi.w), static_cast<int>(m_roi.h));
        roi = want & cv::Rect(0, 0, gray.cols, gray.rows);
        if (roi.width < 8 || roi.height < 8)
            return ToolResult::ToolError;
    }

    cv::Mat roiGray = gray(roi);
    cv::Mat edges;
    const double lo = std::min(m_cannyLow, m_cannyHigh);
    const double hi = std::max(m_cannyLow, m_cannyHigh);
    cv::Canny(roiGray, edges, lo, hi);

    cv::HoughLinesP(edges, m_lines, 1.0, CV_PI / 180.0,
                    std::max(1, m_houghThreshold), m_minLength, m_maxGap);

    // 按长度降序，只留前 N 条，输出图的标注才干净
    std::sort(m_lines.begin(), m_lines.end(), [](const cv::Vec4i& a, const cv::Vec4i& b) {
        return cv::norm(cv::Point(a[2] - a[0], a[3] - a[1])) >
               cv::norm(cv::Point(b[2] - b[0], b[3] - b[1]));
    });
    if (m_maxLines > 0 && static_cast<int>(m_lines.size()) > m_maxLines)
        m_lines.resize(m_maxLines);

    cv::Mat vis = src->clone();
    if (vis.channels() == 1)
        cv::cvtColor(vis, vis, cv::COLOR_GRAY2BGR);

    if (m_roi.valid())
        cv::rectangle(vis, roi, cv::Scalar(0, 255, 255), 2, cv::LINE_AA);

    for (size_t i = 0; i < m_lines.size(); ++i)
    {
        const cv::Vec4i& l = m_lines[i];
        // Hough 坐标是 ROI 内的，画的时候要加回 ROI 原点
        const cv::Point p1(l[0] + roi.x, l[1] + roi.y);
        const cv::Point p2(l[2] + roi.x, l[3] + roi.y);
        const bool longest = (i == 0);
        cv::line(vis, p1, p2, longest ? cv::Scalar(0, 160, 255) : cv::Scalar(0, 220, 120),
                 longest ? 2 : 1, cv::LINE_AA);
        cv::circle(vis, p1, 2, cv::Scalar(0, 0, 255), -1, cv::LINE_AA);
        cv::circle(vis, p2, 2, cv::Scalar(0, 0, 255), -1, cv::LINE_AA);

        if (longest)
        {
            m_angle = std::atan2(static_cast<double>(p2.y - p1.y),
                                 static_cast<double>(p2.x - p1.x)) * 180.0 / CV_PI;
            cv::putText(vis, cv::format("%.1fdeg", m_angle),
                        cv::Point(std::min(p1.x, p2.x), std::max(14, std::min(p1.y, p2.y) - 6)),
                        cv::FONT_HERSHEY_SIMPLEX, 0.5, cv::Scalar(0, 220, 255), 1, cv::LINE_AA);
        }
    }

    out["OutputImage"] = vis;
    out["LineCount"] = static_cast<int>(m_lines.size());
    out["Angle"] = m_angle;
    return ToolResult::ToolOk;
}

void LineFindTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void LineFindTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string LineFindTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["cannyLow"] = m_cannyLow;
    o["cannyHigh"] = m_cannyHigh;
    o["houghThreshold"] = m_houghThreshold;
    o["minLineLength"] = m_minLength;
    o["maxLineGap"] = m_maxGap;
    o["maxLines"] = m_maxLines;
    o["x"] = m_roi.x;
    o["y"] = m_roi.y;
    o["width"] = m_roi.w;
    o["height"] = m_roi.h;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void LineFindTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_cannyLow = o["cannyLow"].toDouble(m_cannyLow);
    m_cannyHigh = o["cannyHigh"].toDouble(m_cannyHigh);
    m_houghThreshold = o["houghThreshold"].toInt(m_houghThreshold);
    m_minLength = o["minLineLength"].toDouble(m_minLength);
    m_maxGap = o["maxLineGap"].toDouble(m_maxGap);
    m_maxLines = o["maxLines"].toInt(m_maxLines);
    m_roi.x = o["x"].toDouble(m_roi.x);
    m_roi.y = o["y"].toDouble(m_roi.y);
    m_roi.w = o["width"].toDouble(m_roi.w);
    m_roi.h = o["height"].toDouble(m_roi.h);
}

VF_REGISTER_TOOL_ICON(LineFindTool, "LineFindTool", "直线查找", "定位", "line-find");
