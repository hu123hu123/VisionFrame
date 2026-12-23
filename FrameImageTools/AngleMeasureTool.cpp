#include "AngleMeasureTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>

AngleMeasureTool::AngleMeasureTool() = default;
AngleMeasureTool::~AngleMeasureTool() = default;

std::string AngleMeasureTool::ToolName()
{
    return "AngleMeasureTool";
}

void AngleMeasureTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();

    FTerminal img;
    img.name = "InputImage";
    img.type = PinType::Image;
    img.isInput = true;
    img.optional = true;
    ports.push_back(img);

    for (const char* name : { "P1X", "P1Y", "P2X", "P2Y", "P3X", "P3Y" })
    {
        FTerminal p;
        p.name = name;
        p.type = PinType::Double;
        p.isInput = true;
        p.optional = true;
        ports.push_back(p);
    }

    FTerminal outImg;
    outImg.name = "OutputImage";
    outImg.type = PinType::Image;
    outImg.isInput = false;
    ports.push_back(outImg);

    FTerminal angle;
    angle.name = "Angle";
    angle.type = PinType::Double;
    angle.isInput = false;
    ports.push_back(angle);

    FTerminal angleRad;
    angleRad.name = "AngleRad";
    angleRad.type = PinType::Double;
    angleRad.isInput = false;
    ports.push_back(angleRad);
}

namespace {
double takeDouble(const std::map<std::string, NodeData>& in, const char* name, double fallback)
{
    auto it = in.find(name);
    if (it == in.end())
        return fallback;
    if (const double* d = std::any_cast<double>(&it->second))
        return *d;
    if (const int* i = std::any_cast<int>(&it->second))
        return static_cast<double>(*i);
    return fallback;
}
} // namespace

ToolResult AngleMeasureTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult AngleMeasureTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();

    const double x1 = takeDouble(in, "P1X", m_p1x);
    const double y1 = takeDouble(in, "P1Y", m_p1y);
    const double x2 = takeDouble(in, "P2X", m_p2x);
    const double y2 = takeDouble(in, "P2Y", m_p2y);
    const double x3 = takeDouble(in, "P3X", m_p3x);
    const double y3 = takeDouble(in, "P3Y", m_p3y);

    const double v1x = x2 - x1, v1y = y2 - y1;
    const double v2x = x3 - x1, v2y = y3 - y1;
    const double n1 = std::sqrt(v1x * v1x + v1y * v1y);
    const double n2 = std::sqrt(v2x * v2x + v2y * v2y);

    double deg = 0.0;
    if (n1 > 1e-9 && n2 > 1e-9)
    {
        double cosv = (v1x * v2x + v1y * v2y) / (n1 * n2);
        cosv = std::clamp(cosv, -1.0, 1.0);
        deg = std::acos(cosv) * 180.0 / CV_PI;
    }
    m_lastAngle = deg;

    cv::Mat canvas;
    auto it = in.find("InputImage");
    if (it != in.end())
        if (const cv::Mat* m = std::any_cast<cv::Mat>(&it->second); m && !m->empty())
            canvas = m->clone();
    if (canvas.empty())
        canvas = cv::Mat(360, 480, CV_8UC3, cv::Scalar(32, 32, 32));
    else if (canvas.channels() == 1)
        cv::cvtColor(canvas, canvas, cv::COLOR_GRAY2BGR);

    const cv::Point p1(cvRound(x1), cvRound(y1));
    const cv::Point p2(cvRound(x2), cvRound(y2));
    const cv::Point p3(cvRound(x3), cvRound(y3));

    cv::line(canvas, p1, p2, cv::Scalar(0, 200, 255), 2, cv::LINE_AA);
    cv::line(canvas, p1, p3, cv::Scalar(0, 200, 255), 2, cv::LINE_AA);
    for (const cv::Point& p : { p1, p2, p3 })
        cv::drawMarker(canvas, p, cv::Scalar(0, 0, 255), cv::MARKER_CROSS, 12, 1);

    // 顶点处画一段圆弧把角标出来
    const int radius = static_cast<int>(std::min({ n1, n2, 60.0 }));
    if (radius > 6)
    {
        double a1 = std::atan2(v1y, v1x) * 180.0 / CV_PI;
        double a2 = std::atan2(v2y, v2x) * 180.0 / CV_PI;
        if (a2 < a1)
            std::swap(a1, a2);
        if (a2 - a1 > 180.0)
            std::swap(a1, a2);
        cv::ellipse(canvas, p1, cv::Size(radius, radius), 0, a1, a2,
                    cv::Scalar(0, 255, 0), 1, cv::LINE_AA);
        cv::putText(canvas, cv::format("%.2fdeg", deg),
                    cv::Point(p1.x + radius + 4, p1.y + 4),
                    cv::FONT_HERSHEY_SIMPLEX, 0.5, cv::Scalar(0, 255, 0), 1, cv::LINE_AA);
    }

    out["OutputImage"] = canvas;
    out["Angle"] = deg;
    out["AngleRad"] = deg * CV_PI / 180.0;
    return ToolResult::ToolOk;
}

void AngleMeasureTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void AngleMeasureTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string AngleMeasureTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["p1x"] = m_p1x;
    o["p1y"] = m_p1y;
    o["p2x"] = m_p2x;
    o["p2y"] = m_p2y;
    o["p3x"] = m_p3x;
    o["p3y"] = m_p3y;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void AngleMeasureTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_p1x = o["p1x"].toDouble(m_p1x);
    m_p1y = o["p1y"].toDouble(m_p1y);
    m_p2x = o["p2x"].toDouble(m_p2x);
    m_p2y = o["p2y"].toDouble(m_p2y);
    m_p3x = o["p3x"].toDouble(m_p3x);
    m_p3y = o["p3y"].toDouble(m_p3y);
}

VF_REGISTER_TOOL_ICON(AngleMeasureTool, "AngleMeasureTool", "角度测量", "测量", "angle-measure");
