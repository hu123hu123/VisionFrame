#include "DistanceMeasureTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>

DistanceMeasureTool::DistanceMeasureTool() = default;
DistanceMeasureTool::~DistanceMeasureTool() = default;

std::string DistanceMeasureTool::ToolName()
{
    return "DistanceMeasureTool";
}

void DistanceMeasureTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();

    FTerminal img;
    img.name = "InputImage";
    img.type = PinType::Image;
    img.isInput = true;
    img.optional = true;
    ports.push_back(img);

    for (const char* name : { "P1X", "P1Y", "P2X", "P2Y" })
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

    FTerminal dist;
    dist.name = "Distance";
    dist.type = PinType::Double;
    dist.isInput = false;
    ports.push_back(dist);

    FTerminal angle;
    angle.name = "Angle";
    angle.type = PinType::Double;
    angle.isInput = false;
    ports.push_back(angle);
}

namespace {

// 取终端上的 double；没连线或类型不对就用回退值
double inputDouble(const std::map<std::string, NodeData>& in, const char* name, double fallback)
{
    auto it = in.find(name);
    if (it == in.end())
        return fallback;
    if (const double* v = std::any_cast<double>(&it->second))
        return *v;
    if (const int* v = std::any_cast<int>(&it->second))
        return static_cast<double>(*v);
    return fallback;
}

} // namespace

ToolResult DistanceMeasureTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult DistanceMeasureTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();

    const double x1 = inputDouble(in, "P1X", m_p1x);
    const double y1 = inputDouble(in, "P1Y", m_p1y);
    const double x2 = inputDouble(in, "P2X", m_p2x);
    const double y2 = inputDouble(in, "P2Y", m_p2y);

    const double dx = x2 - x1;
    const double dy = y2 - y1;
    const double distance = std::sqrt(dx * dx + dy * dy);
    const double angle = std::atan2(dy, dx) * 180.0 / CV_PI;

    // 有输入图就画在图上，没有就自己起一张画布（面板里也能看到结果）
    cv::Mat canvas;
    auto it = in.find("InputImage");
    if (it != in.end())
        if (const cv::Mat* m = std::any_cast<cv::Mat>(&it->second); m && !m->empty())
            canvas = m->clone();

    if (canvas.empty())
        canvas = cv::Mat(480, 640, CV_8UC3, cv::Scalar(32, 32, 32));

    if (canvas.channels() == 1)
        cv::cvtColor(canvas, canvas, cv::COLOR_GRAY2BGR);

    const cv::Point p1(cvRound(x1), cvRound(y1));
    const cv::Point p2(cvRound(x2), cvRound(y2));
    cv::line(canvas, p1, p2, cv::Scalar(0, 200, 255), 1, cv::LINE_AA);
    cv::drawMarker(canvas, p1, cv::Scalar(0, 0, 255), cv::MARKER_CROSS, 12, 1);
    cv::drawMarker(canvas, p2, cv::Scalar(0, 0, 255), cv::MARKER_CROSS, 12, 1);

    const cv::Point mid((p1.x + p2.x) / 2, (p1.y + p2.y) / 2);
    cv::putText(canvas, cv::format("%.2f px", distance), cv::Point(mid.x + 6, mid.y - 6),
                cv::FONT_HERSHEY_SIMPLEX, 0.5, cv::Scalar(0, 255, 0), 1, cv::LINE_AA);

    out["OutputImage"] = canvas;
    out["Distance"] = distance;
    out["Angle"] = angle;
    return ToolResult::ToolOk;
}

void DistanceMeasureTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void DistanceMeasureTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string DistanceMeasureTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["p1x"] = m_p1x;
    o["p1y"] = m_p1y;
    o["p2x"] = m_p2x;
    o["p2y"] = m_p2y;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void DistanceMeasureTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_p1x = o["p1x"].toDouble(m_p1x);
    m_p1y = o["p1y"].toDouble(m_p1y);
    m_p2x = o["p2x"].toDouble(m_p2x);
    m_p2y = o["p2y"].toDouble(m_p2y);
}

VF_REGISTER_TOOL_ICON(DistanceMeasureTool, "DistanceMeasureTool", "距离测量", "测量", "distance");
