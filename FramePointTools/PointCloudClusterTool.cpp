#include "PointCloudClusterTool.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <pcl/segmentation/extract_clusters.h>

PointCloudClusterTool::PointCloudClusterTool() = default;
PointCloudClusterTool::~PointCloudClusterTool() = default;

void PointCloudClusterTool::GetTerminals(std::vector<FTerminal>& ports) const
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

    FTerminal rem;
    rem.name = "Remaining";
    rem.type = PinType::PointCloud;
    rem.isInput = false;
    ports.push_back(rem);

    FTerminal cc;
    cc.name = "ClusterCount";
    cc.type = PinType::Int;
    cc.isInput = false;
    ports.push_back(cc);

    FTerminal cnt;
    cnt.name = "PointCount";
    cnt.type = PinType::Int;
    cnt.isInput = false;
    ports.push_back(cnt);
    cloudutil::addColorImagePort(ports);
}

ToolResult PointCloudClusterTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudClusterTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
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
    if (!(m_tolerance > 0.0))
    {
        m_lastError = "聚类容差必须大于 0";
        return ToolResult::ToolError;
    }
    if (m_minSize < 1 || m_maxSize < m_minSize)
    {
        m_lastError = "簇点数范围无效（需 1 ≤ 最小 ≤ 最大）";
        return ToolResult::ToolError;
    }

    try
    {
        const auto pclIn = cloudutil::toPcl(src);
        pcl::search::KdTree<pcl::PointXYZ>::Ptr tree(new pcl::search::KdTree<pcl::PointXYZ>);
        tree->setInputCloud(pclIn);

        std::vector<pcl::PointIndices> clusters;
        pcl::EuclideanClusterExtraction<pcl::PointXYZ> ec;
        ec.setClusterTolerance(m_tolerance);
        ec.setMinClusterSize(m_minSize);
        ec.setMaxClusterSize(m_maxSize);
        ec.setSearchMethod(tree);
        ec.setInputCloud(pclIn);
        ec.extract(clusters);

        if (clusters.empty())
        {
            m_lastError = "未找到满足点数范围的聚类（容差/点数范围过严？）";
            return ToolResult::ToolError;
        }

        int largest = 0;
        for (int i = 1; i < static_cast<int>(clusters.size()); ++i)
            if (clusters[i].indices.size() > clusters[largest].indices.size())
                largest = i;

        auto dst = std::make_shared<FPointCloud>();
        auto rest = std::make_shared<FPointCloud>();
        dst->xyz.reserve(clusters[largest].indices.size() * 3);
        for (int ci = 0; ci < static_cast<int>(clusters.size()); ++ci)
        {
            FPointCloud& target = (ci == largest) ? *dst : *rest;
            for (int idx : clusters[ci].indices)
            {
                const pcl::PointXYZ& p = pclIn->points[idx];
                target.xyz.push_back(p.x);
                target.xyz.push_back(p.y);
                target.xyz.push_back(p.z);
            }
        }

        out["Output"] = FPointCloudPtr(dst);
        out["Remaining"] = FPointCloudPtr(rest);
        out["ClusterCount"] = static_cast<int>(clusters.size());
        out["PointCount"] = static_cast<int>(dst->size());
        out["ColorImage"] = cloudutil::renderColorImage(*dst);
        return ToolResult::ToolOk;
    }
    catch (const std::exception& e)
    {
        m_lastError = std::string("欧氏聚类失败：") + cloudutil::trimError(e.what());
        return ToolResult::ToolError;
    }
}

void PointCloudClusterTool::LoadParam(std::string) {}
void PointCloudClusterTool::SaveParam(std::string) {}

std::string PointCloudClusterTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["clusterTolerance"] = m_tolerance;
    o["minClusterSize"] = m_minSize;
    o["maxClusterSize"] = m_maxSize;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void PointCloudClusterTool::LoadParamsFromJson(const std::string& json)
{
    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_tolerance = o["clusterTolerance"].toDouble(m_tolerance);
    m_minSize = o["minClusterSize"].toInt(m_minSize);
    m_maxSize = o["maxClusterSize"].toInt(m_maxSize);
}

VF_REGISTER_TOOL_ICON(PointCloudClusterTool, "PointCloudClusterTool", "欧氏聚类", "3D", "cloud-cluster");
