#include "PointCloudOutlierTool.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <pcl/filters/radius_outlier_removal.h>
#include <pcl/filters/statistical_outlier_removal.h>

PointCloudOutlierTool::PointCloudOutlierTool() = default;
PointCloudOutlierTool::~PointCloudOutlierTool() = default;

void PointCloudOutlierTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal in;
    in.name = "Input";
    in.type = PinType::PointCloud;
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

    FTerminal removed;
    removed.name = "RemovedCount";
    removed.type = PinType::Int;
    removed.isInput = false;
    ports.push_back(removed);
    cloudutil::addColorImagePort(ports);
}

ToolResult PointCloudOutlierTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudOutlierTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_lastError.clear();

    FPointCloudPtr src;
    const auto it = in.find("Input");
    if (it == in.end() || !cloudutil::fetchCloud(it->second, &src))
    {
        m_lastError = "输入终端没有点云数据";
        return ToolResult::ToolError;
    }

    try
    {
        const auto pclIn = cloudutil::toPcl(src);
        pcl::PointCloud<pcl::PointXYZ> pclOut;
        if (m_mode == Statistical)
        {
            if (m_meanK < 2)
            {
                m_lastError = "统计滤波邻域点数至少为 2";
                return ToolResult::ToolError;
            }
            if (!(m_stddev > 0.0))
            {
                m_lastError = "标准差倍数必须大于 0";
                return ToolResult::ToolError;
            }
            pcl::StatisticalOutlierRemoval<pcl::PointXYZ> sor;
            sor.setInputCloud(pclIn);
            sor.setMeanK(m_meanK);
            sor.setStddevMulThresh(m_stddev);
            sor.setNegative(false);
            sor.filter(pclOut);
        }
        else if (m_mode == Radius)
        {
            if (!(m_radius > 0.0))
            {
                m_lastError = "搜索半径必须大于 0";
                return ToolResult::ToolError;
            }
            if (m_minNeighbors < 1)
            {
                m_lastError = "最小邻域点数至少为 1";
                return ToolResult::ToolError;
            }
            pcl::RadiusOutlierRemoval<pcl::PointXYZ> ror;
            ror.setInputCloud(pclIn);
            ror.setRadiusSearch(m_radius);
            ror.setMinNeighborsInRadius(m_minNeighbors);
            ror.setNegative(false);
            ror.filter(pclOut);
        }
        else
        {
            m_lastError = "未知的滤波模式";
            return ToolResult::ToolError;
        }

        FPointCloudPtr dst = cloudutil::fromPcl(pclOut);
        if (dst->empty())
        {
            m_lastError = "离群点去除后没有剩余点（阈值过严？）";
            return ToolResult::ToolError;
        }
        out["Output"] = dst;
        out["PointCount"] = static_cast<int>(dst->size());
        out["RemovedCount"] = static_cast<int>(src->size() - dst->size());
        out["ColorImage"] = cloudutil::renderColorImage(*dst);
        return ToolResult::ToolOk;
    }
    catch (const std::exception& e)
    {
        m_lastError = std::string("离群点去除失败：") + cloudutil::trimError(e.what());
        return ToolResult::ToolError;
    }
}

void PointCloudOutlierTool::LoadParam(std::string) {}
void PointCloudOutlierTool::SaveParam(std::string) {}

std::string PointCloudOutlierTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["mode"] = m_mode;
    o["meanK"] = m_meanK;
    o["stddev"] = m_stddev;
    o["radius"] = m_radius;
    o["minNeighbors"] = m_minNeighbors;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void PointCloudOutlierTool::LoadParamsFromJson(const std::string& json)
{
    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_mode = o["mode"].toInt(m_mode);
    m_meanK = o["meanK"].toInt(m_meanK);
    m_stddev = o["stddev"].toDouble(m_stddev);
    m_radius = o["radius"].toDouble(m_radius);
    m_minNeighbors = o["minNeighbors"].toInt(m_minNeighbors);
}

VF_REGISTER_TOOL_ICON(PointCloudOutlierTool, "PointCloudOutlierTool", "离群点去除", "3D", "cloud-outlier");
