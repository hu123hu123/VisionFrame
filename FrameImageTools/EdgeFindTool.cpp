#include "EdgeFindTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>

EdgeFindTool::EdgeFindTool() = default;
EdgeFindTool::~EdgeFindTool() = default;

std::string EdgeFindTool::ToolName()
{
    return "EdgeFindTool";
}

void EdgeFindTool::GetTerminals(std::vector<FTerminal>& ports) const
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

    FTerminal count;
    count.name = "PointCount";
    count.type = PinType::Int;
    count.isInput = false;
    ports.push_back(count);

    FTerminal angle;
    angle.name = "Angle";
    angle.type = PinType::Double;
    angle.isInput = false;
    ports.push_back(angle);
}

bool EdgeFindTool::getRoiRect(FRect* out) const
{
    if (out)
        *out = m_roi;
    return true;
}

void EdgeFindTool::setRoiRect(const FRect& r)
{
    m_roi = r;
}

ToolResult EdgeFindTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult EdgeFindTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_edgePoints.clear();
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

    int k = m_blurSize < 1 ? 1 : m_blurSize;
    if (k % 2 == 0)
        ++k;
    if (k > 1)
        cv::blur(gray, gray, cv::Size(k, k));

    cv::Rect roi = cv::Rect(0, 0, gray.cols, gray.rows);
    if (m_roi.valid())
    {
        const cv::Rect want(static_cast<int>(m_roi.x), static_cast<int>(m_roi.y),
                            static_cast<int>(m_roi.w), static_cast<int>(m_roi.h));
        roi = want & cv::Rect(0, 0, gray.cols, gray.rows);
        if (roi.width < 3 || roi.height < 3)
            return ToolResult::ToolError;
    }

    const auto accept = [this](double grad) {
        if (std::abs(grad) < m_threshold)
            return false;
        if (m_polarity == DarkToBright)
            return grad > 0;
        if (m_polarity == BrightToDark)
            return grad < 0;
        return true;
    };

    // 卡尺扫描：每条扫描线只取第一个满足条件的边点
    if (m_direction == Horizontal)
    {
        for (int r = roi.y; r < roi.y + roi.height; ++r)
        {
            const uchar* row = gray.ptr<uchar>(r);
            for (int c = roi.x; c < roi.x + roi.width - 1; ++c)
            {
                const double grad = static_cast<double>(row[c + 1]) - static_cast<double>(row[c]);
                if (accept(grad))
                {
                    m_edgePoints.emplace_back(static_cast<float>(c), static_cast<float>(r));
                    break;
                }
            }
        }
    }
    else
    {
        for (int c = roi.x; c < roi.x + roi.width; ++c)
        {
            for (int r = roi.y; r < roi.y + roi.height - 1; ++r)
            {
                const double grad = static_cast<double>(gray.at<uchar>(r + 1, c)) -
                                    static_cast<double>(gray.at<uchar>(r, c));
                if (accept(grad))
                {
                    m_edgePoints.emplace_back(static_cast<float>(c), static_cast<float>(r));
                    break;
                }
            }
        }
    }

    // 拟合直线（点太少就只显示点）
    cv::Vec4f line;
    bool hasLine = false;
    if (m_edgePoints.size() >= 2)
    {
        cv::fitLine(m_edgePoints, line, cv::DIST_L2, 0, 0.01, 0.01);
        m_angle = std::atan2(line[1], line[0]) * 180.0 / CV_PI;
        hasLine = true;
    }

    cv::Mat vis = src->clone();
    if (vis.channels() == 1)
        cv::cvtColor(vis, vis, cv::COLOR_GRAY2BGR);

    if (m_roi.valid())
        cv::rectangle(vis, roi, cv::Scalar(0, 255, 255), 2, cv::LINE_AA);

    for (const cv::Point2f& p : m_edgePoints)
        cv::circle(vis, cv::Point(cvRound(p.x), cvRound(p.y)), 2, cv::Scalar(0, 255, 0), -1, cv::LINE_AA);

    if (hasLine)
    {
        const cv::Point2f dir(line[0], line[1]);
        const cv::Point2f pt(line[2], line[3]);
        const cv::Point2f p1 = pt - dir * 2000.f;
        const cv::Point2f p2 = pt + dir * 2000.f;
        cv::line(vis, p1, p2, cv::Scalar(255, 160, 0), 2, cv::LINE_AA);
        cv::putText(vis, cv::format("%.1fdeg  %zu pts", m_angle, m_edgePoints.size()),
                    cv::Point(roi.x + 2, std::max(16, roi.y - 6)),
                    cv::FONT_HERSHEY_SIMPLEX, 0.5, cv::Scalar(0, 220, 255), 1, cv::LINE_AA);
    }

    out["OutputImage"] = vis;
    out["PointCount"] = static_cast<int>(m_edgePoints.size());
    out["Angle"] = m_angle;
    return ToolResult::ToolOk;
}

void EdgeFindTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void EdgeFindTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string EdgeFindTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["direction"] = m_direction;
    o["polarity"] = m_polarity;
    o["threshold"] = m_threshold;
    o["blurSize"] = m_blurSize;
    o["x"] = m_roi.x;
    o["y"] = m_roi.y;
    o["width"] = m_roi.w;
    o["height"] = m_roi.h;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void EdgeFindTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_direction = o["direction"].toInt(m_direction);
    m_polarity = o["polarity"].toInt(m_polarity);
    m_threshold = o["threshold"].toDouble(m_threshold);
    m_blurSize = o["blurSize"].toInt(m_blurSize);
    m_roi.x = o["x"].toDouble(m_roi.x);
    m_roi.y = o["y"].toDouble(m_roi.y);
    m_roi.w = o["width"].toDouble(m_roi.w);
    m_roi.h = o["height"].toDouble(m_roi.h);
}

VF_REGISTER_TOOL_ICON(EdgeFindTool, "EdgeFindTool", "边缘查找", "定位", "edge-find");
