#include "DepthToCloudTool.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"
#include "PointCloud.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <opencv2/core.hpp>

#include <cmath>

DepthToCloudTool::DepthToCloudTool() = default;
DepthToCloudTool::~DepthToCloudTool() = default;

void DepthToCloudTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal in;
    in.name = "DepthImage";
    in.type = PinType::Image;
    in.isInput = true;
    ports.push_back(in);

    FTerminal out;
    out.name = "Output";
    out.type = PinType::PointCloud;
    out.isInput = false;
    ports.push_back(out);

    FTerminal cnt;
    cnt.name = "PointCount";
    cnt.type = PinType::Int;
    cnt.isInput = false;
    ports.push_back(cnt);
    cloudutil::addColorImagePort(ports);
}

ToolResult DepthToCloudTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult DepthToCloudTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_lastError.clear();

    const auto it = in.find("DepthImage");
    const cv::Mat* depth = it != in.end() ? std::any_cast<cv::Mat>(&it->second) : nullptr;
    if (!depth || depth->empty())
    {
        m_lastError = "输入终端没有深度图";
        return ToolResult::ToolError;
    }
    if (depth->channels() != 1 ||
        (depth->type() != CV_16UC1 && depth->type() != CV_32FC1 && depth->type() != CV_8UC1))
    {
        m_lastError = "深度图必须是单通道 16U / 32F / 8U";
        return ToolResult::ToolError;
    }
    if (!(m_fx > 0.0) || !(m_fy > 0.0))
    {
        m_lastError = "焦距 fx / fy 必须大于 0";
        return ToolResult::ToolError;
    }
    if (!(m_depthScale > 0.0))
    {
        m_lastError = "深度系数必须大于 0";
        return ToolResult::ToolError;
    }
    if (m_step < 1)
    {
        m_lastError = "抽样步长至少为 1";
        return ToolResult::ToolError;
    }
    if (m_maxDepth > 0.0 && m_minDepth > m_maxDepth)
    {
        m_lastError = "最小深度大于最大深度";
        return ToolResult::ToolError;
    }

    const int w = depth->cols, h = depth->rows;
    const double cx = m_cx > 0.0 ? m_cx : (w - 1) * 0.5;
    const double cy = m_cy > 0.0 ? m_cy : (h - 1) * 0.5;

    auto cloud = std::make_shared<FPointCloud>();
    cloud->xyz.reserve(static_cast<size_t>((w / m_step + 1)) * (h / m_step + 1) * 3);

    for (int v = 0; v < h; v += m_step)
    {
        for (int u = 0; u < w; u += m_step)
        {
            double raw = 0.0;
            if (depth->type() == CV_16UC1)
                raw = static_cast<double>(depth->at<uint16_t>(v, u));
            else if (depth->type() == CV_32FC1)
                raw = static_cast<double>(depth->at<float>(v, u));
            else
                raw = static_cast<double>(depth->at<uint8_t>(v, u));
            if (!(raw > 0.0) || !std::isfinite(raw))
                continue;

            const double depthMm = raw * m_depthScale;
            if (m_minDepth > 0.0 && depthMm < m_minDepth)
                continue;
            if (m_maxDepth > 0.0 && depthMm > m_maxDepth)
                continue;

            const double z = depthMm / 1000.0;
            const double x = (u - cx) * z / m_fx;
            const double y = (v - cy) * z / m_fy;
            cloud->xyz.push_back(static_cast<float>(x));
            cloud->xyz.push_back(static_cast<float>(y));
            cloud->xyz.push_back(static_cast<float>(z));
        }
    }

    if (cloud->empty())
    {
        m_lastError = "深度图里没有有效深度（全部为 0 或被深度范围过滤）";
        return ToolResult::ToolError;
    }

    out["Output"] = FPointCloudPtr(cloud);
    out["PointCount"] = static_cast<int>(cloud->size());
    out["ColorImage"] = cloudutil::renderColorImage(*cloud);
    return ToolResult::ToolOk;
}

void DepthToCloudTool::LoadParam(std::string) {}
void DepthToCloudTool::SaveParam(std::string) {}

std::string DepthToCloudTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["fx"] = m_fx; o["fy"] = m_fy; o["cx"] = m_cx; o["cy"] = m_cy;
    o["depthScale"] = m_depthScale;
    o["minDepth"] = m_minDepth;
    o["maxDepth"] = m_maxDepth;
    o["step"] = m_step;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void DepthToCloudTool::LoadParamsFromJson(const std::string& json)
{
    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_fx = o["fx"].toDouble(m_fx);
    m_fy = o["fy"].toDouble(m_fy);
    m_cx = o["cx"].toDouble(m_cx);
    m_cy = o["cy"].toDouble(m_cy);
    m_depthScale = o["depthScale"].toDouble(m_depthScale);
    m_minDepth = o["minDepth"].toDouble(m_minDepth);
    m_maxDepth = o["maxDepth"].toDouble(m_maxDepth);
    m_step = o["step"].toInt(m_step);
}

VF_REGISTER_TOOL_ICON(DepthToCloudTool, "DepthToCloudTool", "深度图转点云", "3D", "cloud-depth");
