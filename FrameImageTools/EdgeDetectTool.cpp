#include "EdgeDetectTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

EdgeDetectTool::EdgeDetectTool() = default;
EdgeDetectTool::~EdgeDetectTool() = default;

std::string EdgeDetectTool::ToolName()
{
    return "EdgeDetectTool";
}

void EdgeDetectTool::GetTerminals(std::vector<FTerminal>& ports) const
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

ToolResult EdgeDetectTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult EdgeDetectTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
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

    cv::Mat dst;
    switch (m_method)
    {
    case Sobel:
    {
        int ksize = m_aperture;
        if (ksize != 1 && ksize != 3 && ksize != 5 && ksize != 7)
            ksize = 3;
        cv::Mat gx, gy;
        cv::Sobel(gray, gx, CV_16S, 1, 0, ksize);
        cv::Sobel(gray, gy, CV_16S, 0, 1, ksize);
        cv::Mat mag;
        cv::magnitude(gx, gy, mag); // 梯度幅值，比单独 dx/dy 更适合当边缘图
        cv::convertScaleAbs(mag, dst);
        break;
    }
    case Laplacian:
    {
        int ksize = m_aperture;
        if (ksize != 1 && ksize != 3 && ksize != 5 && ksize != 7)
            ksize = 3;
        cv::Mat lap;
        cv::Laplacian(gray, lap, CV_16S, ksize);
        cv::convertScaleAbs(lap, dst);
        break;
    }
    case Canny:
    default:
    {
        int ap = m_aperture;
        if (ap != 3 && ap != 5 && ap != 7)
            ap = 3;
        // 高低阈值传反了也能用，这里兜一下
        const double lo = std::min(m_low, m_high);
        const double hi = std::max(m_low, m_high);
        cv::Canny(gray, dst, lo, hi, ap);
        break;
    }
    }

    if (dst.empty())
        return ToolResult::ToolError;

    if (dst.channels() == 1)
    {
        cv::Mat bgr;
        cv::cvtColor(dst, bgr, cv::COLOR_GRAY2BGR);
        out["OutputImage"] = bgr;
    }
    else
    {
        out["OutputImage"] = dst;
    }
    return ToolResult::ToolOk;
}

void EdgeDetectTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void EdgeDetectTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string EdgeDetectTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["method"] = m_method;
    o["lowThreshold"] = m_low;
    o["highThreshold"] = m_high;
    o["aperture"] = m_aperture;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void EdgeDetectTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_method = o["method"].toInt(m_method);
    m_low = o["lowThreshold"].toDouble(m_low);
    m_high = o["highThreshold"].toDouble(m_high);
    m_aperture = o["aperture"].toInt(m_aperture);
}

VF_REGISTER_TOOL_ICON(EdgeDetectTool, "EdgeDetectTool", "边缘检测", "图像处理", "edge-detect");
