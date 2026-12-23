#include "BlobTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

BlobTool::BlobTool() = default;
BlobTool::~BlobTool() = default;

std::string BlobTool::ToolName()
{
    return "BlobTool";
}

void BlobTool::GetTerminals(std::vector<FTerminal>& ports) const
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

    FTerminal count;
    count.name = "Count";
    count.type = PinType::Int;
    count.isInput = false;
    ports.push_back(count);
}

ToolResult BlobTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult BlobTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_lastBlobs.clear();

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

    cv::Mat binary;
    const int type = m_inverse ? cv::THRESH_BINARY_INV : cv::THRESH_BINARY;
    if (m_otsu)
        cv::threshold(gray, binary, 0, 255, type | cv::THRESH_OTSU);
    else
        cv::threshold(gray, binary, m_threshold, 255, type);

    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(binary, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);

    for (const auto& contour : contours)
    {
        const double area = cv::contourArea(contour);
        if (area < m_minArea || area > m_maxArea)
            continue;

        const cv::Rect box = cv::boundingRect(contour);
        const cv::Moments m = cv::moments(contour);
        cv::Point2f center(box.x + box.width / 2.f, box.y + box.height / 2.f);
        if (m.m00 > 1e-6)
            center = cv::Point2f(static_cast<float>(m.m10 / m.m00), static_cast<float>(m.m01 / m.m00));

        BlobItem item;
        item.box = box;
        item.center = center;
        item.area = area;
        m_lastBlobs.push_back(item);
    }

    // 面积从大到小，保证输出图上的序号和表格一致
    std::sort(m_lastBlobs.begin(), m_lastBlobs.end(),
              [](const BlobItem& a, const BlobItem& b) { return a.area > b.area; });
    if (m_maxCount > 0 && static_cast<int>(m_lastBlobs.size()) > m_maxCount)
        m_lastBlobs.resize(m_maxCount);

    cv::Mat vis = src->clone();
    if (vis.channels() == 1)
        cv::cvtColor(vis, vis, cv::COLOR_GRAY2BGR);
    if (binary.channels() == 1 && vis.channels() == 3)
    {
        // 把二值结果淡淡地垫一层，方便判断阈值是否合适
        cv::Mat tinted;
        cv::cvtColor(binary, tinted, cv::COLOR_GRAY2BGR);
        cv::addWeighted(vis, 0.75, tinted, 0.25, 0, vis);
    }

    for (size_t i = 0; i < m_lastBlobs.size(); ++i)
    {
        const BlobItem& b = m_lastBlobs[i];
        cv::rectangle(vis, b.box, cv::Scalar(0, 0, 255), 1, cv::LINE_AA);
        cv::drawMarker(vis, cv::Point(cvRound(b.center.x), cvRound(b.center.y)),
                       cv::Scalar(0, 255, 0), cv::MARKER_CROSS, 6, 1);
        cv::putText(vis, std::to_string(i + 1), cv::Point(b.box.x, std::max(10, b.box.y - 3)),
                    cv::FONT_HERSHEY_SIMPLEX, 0.4, cv::Scalar(0, 0, 255), 1, cv::LINE_AA);
    }

    out["OutputImage"] = vis;
    out["Count"] = static_cast<int>(m_lastBlobs.size());
    return ToolResult::ToolOk;
}

void BlobTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void BlobTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string BlobTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["otsu"] = m_otsu;
    o["threshold"] = m_threshold;
    o["inverse"] = m_inverse;
    o["minArea"] = m_minArea;
    o["maxArea"] = m_maxArea;
    o["maxCount"] = m_maxCount;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void BlobTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_otsu = o["otsu"].toBool(m_otsu);
    m_threshold = o["threshold"].toDouble(m_threshold);
    m_inverse = o["inverse"].toBool(m_inverse);
    m_minArea = o["minArea"].toDouble(m_minArea);
    m_maxArea = o["maxArea"].toDouble(m_maxArea);
    m_maxCount = o["maxCount"].toInt(m_maxCount);
}

VF_REGISTER_TOOL_ICON(BlobTool, "BlobTool", "斑点分析", "定位", "blob");
