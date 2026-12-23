#include "FeatureMatchTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/features2d.hpp>
#include <opencv2/calib3d.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

FeatureMatchTool::FeatureMatchTool() = default;
FeatureMatchTool::~FeatureMatchTool() = default;

std::string FeatureMatchTool::ToolName()
{
    return "FeatureMatchTool";
}

void FeatureMatchTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal in;
    in.name = "InputImage";
    in.type = PinType::Image;
    in.isInput = true;
    ports.push_back(in);

    const char* outs[] = { "OutputImage", "Score", "CenterX", "CenterY", "Angle" };
    for (const char* name : outs)
    {
        FTerminal p;
        p.name = name;
        p.type = std::string(name) == "OutputImage" ? PinType::Image : PinType::Double;
        p.isInput = false;
        ports.push_back(p);
    }

    FTerminal cnt;
    cnt.name = "MatchCount";
    cnt.type = PinType::Int;
    cnt.isInput = false;
    ports.push_back(cnt);
}

void FeatureMatchTool::ensureTemplateFeatures()
{
    if (!m_templateDesc.empty() || m_template.empty())
        return;

    cv::Ptr<cv::ORB> orb = cv::ORB::create(std::max(50, m_numFeatures));
    cv::Mat gray;
    if (m_template.channels() == 3)
        cv::cvtColor(m_template, gray, cv::COLOR_BGR2GRAY);
    else
        gray = m_template;

    orb->detectAndCompute(gray, cv::noArray(), m_templateKp, m_templateDesc);
}

ToolResult FeatureMatchTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult FeatureMatchTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_lastCount = 0;
    m_lastScore = 0.0;

    if (m_template.empty())
        return ToolResult::ToolError;

    auto it = in.find("InputImage");
    if (it == in.end())
        return ToolResult::ToolError;
    const cv::Mat* src = std::any_cast<cv::Mat>(&it->second);
    if (!src || src->empty())
        return ToolResult::ToolError;

    ensureTemplateFeatures();

    cv::Mat vis = src->clone();
    if (vis.channels() == 1)
        cv::cvtColor(vis, vis, cv::COLOR_GRAY2BGR);

    if (m_templateKp.size() < 4 || m_templateDesc.empty())
    {
        // 模板特征太少，直接返回未命中（面板会提示换张纹理更丰富的模板）
        out["OutputImage"] = vis;
        out["Score"] = 0.0;
        out["MatchCount"] = 0;
        out["CenterX"] = -1.0;
        out["CenterY"] = -1.0;
        out["Angle"] = 0.0;
        return ToolResult::ToolOk;
    }

    cv::Mat gray;
    if (src->channels() == 3)
        cv::cvtColor(*src, gray, cv::COLOR_BGR2GRAY);
    else
        gray = *src;

    cv::Ptr<cv::ORB> orb = cv::ORB::create(std::max(50, m_numFeatures));
    std::vector<cv::KeyPoint> kp;
    cv::Mat desc;
    orb->detectAndCompute(gray, cv::noArray(), kp, desc);

    std::vector<cv::Point2f> sceneCorners;
    int inliers = 0;
    double angle = 0.0;
    cv::Point2f center(-1.f, -1.f);

    if (desc.rows >= 2 && !m_templateDesc.empty())
    {
        cv::BFMatcher matcher(cv::NORM_HAMMING);
        std::vector<std::vector<cv::DMatch>> knn;
        matcher.knnMatch(m_templateDesc, desc, knn, 2);

        // Lowe 比值检验：只留明显优于次优的匹配
        std::vector<cv::Point2f> srcPts, dstPts;
        for (const auto& pair : knn)
        {
            if (pair.size() < 2)
                continue;
            if (pair[0].distance < m_ratio * pair[1].distance)
            {
                srcPts.push_back(m_templateKp[pair[0].queryIdx].pt);
                dstPts.push_back(kp[pair[0].trainIdx].pt);
            }
        }

        if (static_cast<int>(srcPts.size()) >= std::max(4, m_minInliers))
        {
            const cv::Mat h = cv::findHomography(srcPts, dstPts, cv::RANSAC, 3.0);
            if (!h.empty())
            {
                const int w = m_template.cols;
                const int hh = m_template.rows;
                const std::vector<cv::Point2f> corners = {
                    cv::Point2f(0.f, 0.f), cv::Point2f(static_cast<float>(w), 0.f),
                    cv::Point2f(static_cast<float>(w), static_cast<float>(hh)),
                    cv::Point2f(0.f, static_cast<float>(hh))
                };
                cv::perspectiveTransform(corners, sceneCorners, h);

                // 内点数：把源点投影后统计落在 3px 内的匹配
                for (size_t i = 0; i < srcPts.size(); ++i)
                {
                    const cv::Point2f p = cv::Point2f(
                        static_cast<float>(h.at<double>(0, 0) * srcPts[i].x + h.at<double>(0, 1) * srcPts[i].y + h.at<double>(0, 2)),
                        static_cast<float>(h.at<double>(1, 0) * srcPts[i].x + h.at<double>(1, 1) * srcPts[i].y + h.at<double>(1, 2)));
                    if (cv::norm(p - dstPts[i]) < 3.0)
                        ++inliers;
                }

                center = (sceneCorners[0] + sceneCorners[1] + sceneCorners[2] + sceneCorners[3]) * 0.25f;
                angle = std::atan2(h.at<double>(1, 0), h.at<double>(0, 0)) * 180.0 / CV_PI;

                for (int i = 0; i < 4; ++i)
                    cv::line(vis, sceneCorners[i], sceneCorners[(i + 1) % 4],
                             cv::Scalar(0, 160, 255), 2, cv::LINE_AA);
                cv::drawMarker(vis, cv::Point(cvRound(center.x), cvRound(center.y)),
                               cv::Scalar(0, 0, 255), cv::MARKER_CROSS, 12, 2, cv::LINE_AA);
                cv::putText(vis, cv::format("inliers=%d  %.1fdeg", inliers, angle),
                            cv::Point(cvRound(sceneCorners[0].x), std::max(16, cvRound(sceneCorners[0].y) - 8)),
                            cv::FONT_HERSHEY_SIMPLEX, 0.5, cv::Scalar(0, 220, 255), 1, cv::LINE_AA);
            }
        }
        else
        {
            // 匹配点不足：把剩下的匹配画成连线，方便判断是不是纹理不够
            for (size_t i = 0; i < srcPts.size(); ++i)
                cv::circle(vis, dstPts[i], 2, cv::Scalar(0, 220, 120), -1, cv::LINE_AA);
        }
    }

    m_lastCount = inliers;
    m_lastScore = m_templateKp.empty()
                      ? 0.0
                      : std::min(1.0, static_cast<double>(inliers) / std::min<double>(50.0, static_cast<double>(m_templateKp.size())));

    out["OutputImage"] = vis;
    out["Score"] = m_lastScore;
    out["MatchCount"] = inliers;
    out["CenterX"] = static_cast<double>(center.x);
    out["CenterY"] = static_cast<double>(center.y);
    out["Angle"] = angle;
    return ToolResult::ToolOk;
}

void FeatureMatchTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void FeatureMatchTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string FeatureMatchTool::SaveParamsToJson() const
{
    QJsonObject o;
    if (!m_template.empty())
    {
        std::vector<uchar> buf;
        if (cv::imencode(".png", m_template, buf))
        {
            const QByteArray data(reinterpret_cast<const char*>(buf.data()), static_cast<int>(buf.size()));
            o["template"] = QString::fromLatin1(data.toBase64());
        }
    }
    o["numFeatures"] = m_numFeatures;
    o["ratio"] = m_ratio;
    o["minInliers"] = m_minInliers;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void FeatureMatchTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_numFeatures = o["numFeatures"].toInt(m_numFeatures);
    m_ratio = o["ratio"].toDouble(m_ratio);
    m_minInliers = o["minInliers"].toInt(m_minInliers);

    const QByteArray b64 = o["template"].toString().toLatin1();
    if (!b64.isEmpty())
    {
        const QByteArray raw = QByteArray::fromBase64(b64);
        std::vector<uchar> buf(raw.begin(), raw.end());
        m_template = cv::imdecode(buf, cv::IMREAD_COLOR);
        m_templateKp.clear();
        m_templateDesc = cv::Mat();
    }
    else
    {
        m_template = cv::Mat();
    }
}

VF_REGISTER_TOOL_ICON(FeatureMatchTool, "FeatureMatchTool", "特征匹配", "定位", "feature-match");
