#include "CircleFindTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

CircleFindTool::CircleFindTool() = default;
CircleFindTool::~CircleFindTool() = default;

std::string CircleFindTool::ToolName()
{
    return "CircleFindTool";
}

void CircleFindTool::GetTerminals(std::vector<FTerminal>& ports) const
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
    cnt.name = "CircleCount";
    cnt.type = PinType::Int;
    cnt.isInput = false;
    ports.push_back(cnt);

    FTerminal r;
    r.name = "Radius";
    r.type = PinType::Double;
    r.isInput = false;
    ports.push_back(r);

    FTerminal cx;
    cx.name = "CenterX";
    cx.type = PinType::Double;
    cx.isInput = false;
    ports.push_back(cx);

    FTerminal cy;
    cy.name = "CenterY";
    cy.type = PinType::Double;
    cy.isInput = false;
    ports.push_back(cy);
}

bool CircleFindTool::getRoiRect(FRect* out) const
{
    if (out)
        *out = m_roi;
    return true;
}

void CircleFindTool::setRoiRect(const FRect& r)
{
    m_roi = r;
}

ToolResult CircleFindTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult CircleFindTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_circles.clear();
    m_radius = 0.0;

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
    cv::Mat blurred;
    cv::medianBlur(roiGray, blurred, 5); // 霍夫圆对噪声敏感，先中值

    const int maxR = m_maxRadius > 0 ? m_maxRadius : std::max(roi.width, roi.height);
    cv::HoughCircles(blurred, m_circles, cv::HOUGH_GRADIENT, m_dp <= 0 ? 1.2 : m_dp,
                     std::max(1.0, m_minDist), std::max(1.0, m_param1), std::max(1.0, m_param2),
                     m_minRadius, maxR);

    // 半径降序，第一个就是主目标
    std::sort(m_circles.begin(), m_circles.end(), [](const cv::Vec3f& a, const cv::Vec3f& b) {
        return a[2] > b[2];
    });
    if (m_maxCircles > 0 && static_cast<int>(m_circles.size()) > m_maxCircles)
        m_circles.resize(m_maxCircles);

    cv::Mat vis = src->clone();
    if (vis.channels() == 1)
        cv::cvtColor(vis, vis, cv::COLOR_GRAY2BGR);

    if (m_roi.valid())
        cv::rectangle(vis, roi, cv::Scalar(0, 255, 255), 2, cv::LINE_AA);

    for (size_t i = 0; i < m_circles.size(); ++i)
    {
        const cv::Vec3f& c = m_circles[i];
        const cv::Point center(cvRound(c[0]) + roi.x, cvRound(c[1]) + roi.y);
        const int radius = cvRound(c[2]);
        const bool main = (i == 0);

        cv::circle(vis, center, radius, main ? cv::Scalar(0, 0, 255) : cv::Scalar(0, 200, 120),
                   main ? 2 : 1, cv::LINE_AA);
        cv::drawMarker(vis, center, main ? cv::Scalar(0, 0, 255) : cv::Scalar(0, 200, 120),
                       cv::MARKER_CROSS, main ? 10 : 6, 1, cv::LINE_AA);

        if (main)
        {
            m_radius = c[2];
            cv::putText(vis, cv::format("r=%.1f", c[2]),
                        cv::Point(center.x - radius, std::max(14, center.y - radius - 6)),
                        cv::FONT_HERSHEY_SIMPLEX, 0.5, cv::Scalar(0, 220, 255), 1, cv::LINE_AA);
        }
    }

    out["OutputImage"] = vis;
    out["CircleCount"] = static_cast<int>(m_circles.size());
    if (!m_circles.empty())
    {
        out["Radius"] = static_cast<double>(m_circles.front()[2]);
        out["CenterX"] = static_cast<double>(m_circles.front()[0]) + roi.x;
        out["CenterY"] = static_cast<double>(m_circles.front()[1]) + roi.y;
    }
    else
    {
        out["Radius"] = 0.0;
        out["CenterX"] = -1.0;
        out["CenterY"] = -1.0;
    }
    return ToolResult::ToolOk;
}

void CircleFindTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void CircleFindTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string CircleFindTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["dp"] = m_dp;
    o["minDist"] = m_minDist;
    o["param1"] = m_param1;
    o["param2"] = m_param2;
    o["minRadius"] = m_minRadius;
    o["maxRadius"] = m_maxRadius;
    o["maxCircles"] = m_maxCircles;
    o["x"] = m_roi.x;
    o["y"] = m_roi.y;
    o["width"] = m_roi.w;
    o["height"] = m_roi.h;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void CircleFindTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_dp = o["dp"].toDouble(m_dp);
    m_minDist = o["minDist"].toDouble(m_minDist);
    m_param1 = o["param1"].toDouble(m_param1);
    m_param2 = o["param2"].toDouble(m_param2);
    m_minRadius = o["minRadius"].toInt(m_minRadius);
    m_maxRadius = o["maxRadius"].toInt(m_maxRadius);
    m_maxCircles = o["maxCircles"].toInt(m_maxCircles);
    m_roi.x = o["x"].toDouble(m_roi.x);
    m_roi.y = o["y"].toDouble(m_roi.y);
    m_roi.w = o["width"].toDouble(m_roi.w);
    m_roi.h = o["height"].toDouble(m_roi.h);
}

VF_REGISTER_TOOL_ICON(CircleFindTool, "CircleFindTool", "圆查找", "定位", "circle-find");
