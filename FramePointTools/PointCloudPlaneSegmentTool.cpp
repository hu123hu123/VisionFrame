#include "PointCloudPlaneSegmentTool.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <pcl/filters/extract_indices.h>
#include <pcl/sample_consensus/method_types.h>
#include <pcl/sample_consensus/model_types.h>
#include <pcl/segmentation/sac_segmentation.h>

PointCloudPlaneSegmentTool::PointCloudPlaneSegmentTool() = default;
PointCloudPlaneSegmentTool::~PointCloudPlaneSegmentTool() = default;

void PointCloudPlaneSegmentTool::GetTerminals(std::vector<FTerminal>& ports) const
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

    FTerminal cnt;
    cnt.name = "PointCount";
    cnt.type = PinType::Int;
    cnt.isInput = false;
    ports.push_back(cnt);

    FTerminal rcnt;
    rcnt.name = "RemainingCount";
    rcnt.type = PinType::Int;
    rcnt.isInput = false;
    ports.push_back(rcnt);

    for (const char* name : { "NormalX", "NormalY", "NormalZ", "OffsetD" })
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Double;
        t.isInput = false;
        t.visibleByDefault = false;
        ports.push_back(t);
    }
    cloudutil::addColorImagePort(ports);
}

ToolResult PointCloudPlaneSegmentTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudPlaneSegmentTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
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
    if (!(m_threshold > 0.0))
    {
        m_lastError = "距离阈值必须大于 0";
        return ToolResult::ToolError;
    }
    if (m_maxIter < 1)
    {
        m_lastError = "最大迭代次数至少为 1";
        return ToolResult::ToolError;
    }

    try
    {
        const auto pclIn = cloudutil::toPcl(src);
        pcl::ModelCoefficients::Ptr coeffs(new pcl::ModelCoefficients);
        pcl::PointIndices::Ptr inliers(new pcl::PointIndices);
        pcl::SACSegmentation<pcl::PointXYZ> seg;
        seg.setOptimizeCoefficients(true);
        seg.setModelType(pcl::SACMODEL_PLANE);
        seg.setMethodType(pcl::SAC_RANSAC);
        seg.setDistanceThreshold(static_cast<float>(m_threshold));
        seg.setMaxIterations(m_maxIter);
        seg.setInputCloud(pclIn);
        seg.segment(*inliers, *coeffs);

        if (inliers->indices.empty() || coeffs->values.size() < 4)
        {
            m_lastError = "未找到满足阈值的平面（点云太小或阈值过小？）";
            return ToolResult::ToolError;
        }

        pcl::PointCloud<pcl::PointXYZ>::Ptr plane(new pcl::PointCloud<pcl::PointXYZ>);
        pcl::PointCloud<pcl::PointXYZ>::Ptr rest(new pcl::PointCloud<pcl::PointXYZ>);
        pcl::ExtractIndices<pcl::PointXYZ> ext;
        ext.setInputCloud(pclIn);
        ext.setIndices(inliers);
        ext.setNegative(false);
        ext.filter(*plane);
        ext.setNegative(true);
        ext.filter(*rest);

        const FPointCloudPtr planePtr = cloudutil::fromPcl(*plane);
        out["Output"] = planePtr;
        out["Remaining"] = FPointCloudPtr(cloudutil::fromPcl(*rest));
        out["PointCount"] = static_cast<int>(plane->size());
        out["RemainingCount"] = static_cast<int>(rest->size());
        out["ColorImage"] = cloudutil::renderColorImage(*planePtr);
        out["NormalX"] = static_cast<double>(coeffs->values[0]);
        out["NormalY"] = static_cast<double>(coeffs->values[1]);
        out["NormalZ"] = static_cast<double>(coeffs->values[2]);
        out["OffsetD"] = static_cast<double>(coeffs->values[3]);
        return ToolResult::ToolOk;
    }
    catch (const std::exception& e)
    {
        m_lastError = std::string("平面分割失败：") + cloudutil::trimError(e.what());
        return ToolResult::ToolError;
    }
}

void PointCloudPlaneSegmentTool::LoadParam(std::string) {}
void PointCloudPlaneSegmentTool::SaveParam(std::string) {}

std::string PointCloudPlaneSegmentTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["distanceThreshold"] = m_threshold;
    o["maxIterations"] = m_maxIter;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void PointCloudPlaneSegmentTool::LoadParamsFromJson(const std::string& json)
{
    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_threshold = o["distanceThreshold"].toDouble(m_threshold);
    m_maxIter = o["maxIterations"].toInt(m_maxIter);
}

VF_REGISTER_TOOL_ICON(PointCloudPlaneSegmentTool, "PointCloudPlaneSegmentTool", "平面分割", "3D", "cloud-plane");
