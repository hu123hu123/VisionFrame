#include "PointCloudRegistrationTool.h"
#include "CloudIO.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <pcl/features/fpfh.h>
#include <pcl/features/normal_3d.h>
#include <pcl/filters/voxel_grid.h>
#include <pcl/registration/icp.h>
#include <pcl/registration/sample_consensus_prerejective.h>
#include <pcl/search/kdtree.h>
#include <pcl/common/transforms.h>

#include <Eigen/Core>
#include <algorithm>
#include <cmath>

namespace
{
using PclXYZ = pcl::PointCloud<pcl::PointXYZ>;

PclXYZ::Ptr voxelDown(const PclXYZ::Ptr& in, float leaf)
{
    PclXYZ::Ptr out(new PclXYZ);
    pcl::VoxelGrid<pcl::PointXYZ> vg;
    vg.setInputCloud(in);
    vg.setLeafSize(leaf, leaf, leaf);
    vg.filter(*out);
    return out;
}

bool computeNormals(const PclXYZ::Ptr& in, double radius,
                    pcl::PointCloud<pcl::Normal>::Ptr& normals,
                    pcl::search::KdTree<pcl::PointXYZ>::Ptr& tree)
{
    normals.reset(new pcl::PointCloud<pcl::Normal>);
    tree.reset(new pcl::search::KdTree<pcl::PointXYZ>);
    pcl::NormalEstimation<pcl::PointXYZ, pcl::Normal> ne;
    ne.setInputCloud(in);
    ne.setSearchMethod(tree);
    ne.setRadiusSearch(radius);
    ne.compute(*normals);
    return normals->size() == in->size();
}

bool computeFpfh(const PclXYZ::Ptr& in, const pcl::PointCloud<pcl::Normal>::Ptr& normals,
                 double radius, pcl::search::KdTree<pcl::PointXYZ>::Ptr& tree,
                 pcl::PointCloud<pcl::FPFHSignature33>::Ptr& fpfh)
{
    fpfh.reset(new pcl::PointCloud<pcl::FPFHSignature33>);
    pcl::FPFHEstimation<pcl::PointXYZ, pcl::Normal, pcl::FPFHSignature33> fe;
    fe.setInputCloud(in);
    fe.setInputNormals(normals);
    fe.setSearchMethod(tree);
    fe.setRadiusSearch(radius);
    fe.compute(*fpfh);
    return fpfh->size() == in->size();
}
} // namespace

PointCloudRegistrationTool::PointCloudRegistrationTool() = default;
PointCloudRegistrationTool::~PointCloudRegistrationTool() = default;

void PointCloudRegistrationTool::GetTerminals(std::vector<FTerminal>& ports) const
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

    for (const char* name : { "PoseX", "PoseY", "PoseZ", "Roll", "Pitch", "Yaw", "FitnessScore" })
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Double;
        t.isInput = false;
        ports.push_back(t);
    }
    FTerminal conv;
    conv.name = "Converged";
    conv.type = PinType::Bool;
    conv.isInput = false;
    ports.push_back(conv);
    cloudutil::addColorImagePort(ports);
}

ToolResult PointCloudRegistrationTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudRegistrationTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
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
    if (m_templatePath.empty())
    {
        m_lastError = "未设置模板点云文件路径";
        return ToolResult::ToolError;
    }
    if (!(m_leafSize > 0.0) || !(m_normalRadius > 0.0) || !(m_fpfhRadius > 0.0) || !(m_maxCorrDist > 0.0))
    {
        m_lastError = "体素/法线/特征半径与对应距离必须大于 0";
        return ToolResult::ToolError;
    }

    try
    {
        auto tplCloud = std::make_shared<FPointCloud>();
        std::string err;
        if (!cloudio::load(m_templatePath, *tplCloud, err))
        {
            m_lastError = "模板加载失败：" + err;
            return ToolResult::ToolError;
        }

        const PclXYZ::Ptr srcFull = cloudutil::toPcl(src);
        const PclXYZ::Ptr tgtFull = cloudutil::toPcl(FPointCloudPtr(tplCloud));
        if (srcFull->size() < 10 || tgtFull->size() < 10)
        {
            m_lastError = "实测点云或模板点数太少（至少 10 点）";
            return ToolResult::ToolError;
        }

        const float leaf = static_cast<float>(m_leafSize);
        const PclXYZ::Ptr srcDS = voxelDown(srcFull, leaf);
        const PclXYZ::Ptr tgtDS = voxelDown(tgtFull, leaf);
        if (srcDS->size() < 10 || tgtDS->size() < 10)
        {
            m_lastError = "降采样后点数太少，请减小体素边长";
            return ToolResult::ToolError;
        }

        pcl::PointCloud<pcl::Normal>::Ptr srcNormals, tgtNormals;
        pcl::search::KdTree<pcl::PointXYZ>::Ptr srcTree, tgtTree;
        if (!computeNormals(srcDS, m_normalRadius, srcNormals, srcTree) ||
            !computeNormals(tgtDS, m_normalRadius, tgtNormals, tgtTree))
        {
            m_lastError = "法线估计失败，请增大法线半径";
            return ToolResult::ToolError;
        }

        pcl::PointCloud<pcl::FPFHSignature33>::Ptr srcFpfh, tgtFpfh;
        if (!computeFpfh(srcDS, srcNormals, m_fpfhRadius, srcTree, srcFpfh) ||
            !computeFpfh(tgtDS, tgtNormals, m_fpfhRadius, tgtTree, tgtFpfh))
        {
            m_lastError = "FPFH 特征计算失败，请增大特征半径";
            return ToolResult::ToolError;
        }

        // 粗配准：FPFH 特征对应 + 采样一致性预拒绝
        Eigen::Matrix4f init = Eigen::Matrix4f::Identity();
        bool coarseOk = false;
        {
            pcl::SampleConsensusPrerejective<pcl::PointXYZ, pcl::PointXYZ, pcl::FPFHSignature33> align;
            align.setInputSource(srcDS);
            align.setSourceFeatures(srcFpfh);
            align.setInputTarget(tgtDS);
            align.setTargetFeatures(tgtFpfh);
            align.setMaximumIterations(m_maxIter);
            align.setNumberOfSamples(3);
            align.setCorrespondenceRandomness(5);
            align.setSimilarityThreshold(0.9f);
            align.setMaxCorrespondenceDistance(static_cast<float>(m_maxCorrDist));
            align.setInlierFraction(0.25f);
            pcl::PointCloud<pcl::PointXYZ> aligned;
            align.align(aligned);
            coarseOk = align.hasConverged();
            if (coarseOk)
                init = align.getFinalTransformation();
        }

        // 精配准：ICP（以粗配准结果为初值；粗配准失败时从单位阵开始碰碰运气）
        Eigen::Matrix4f T = init;
        double fitness = -1.0;
        bool icpOk = false;
        {
            pcl::IterativeClosestPoint<pcl::PointXYZ, pcl::PointXYZ> icp;
            icp.setInputSource(srcDS);
            icp.setInputTarget(tgtDS);
            icp.setMaxCorrespondenceDistance(static_cast<float>(m_maxCorrDist));
            icp.setMaximumIterations(m_icpMaxIter);
            icp.setTransformationEpsilon(1e-8);
            icp.setEuclideanFitnessEpsilon(1e-6);
            pcl::PointCloud<pcl::PointXYZ> finalDS;
            icp.align(finalDS, init);
            icpOk = icp.hasConverged();
            if (icpOk)
            {
                T = icp.getFinalTransformation();
                fitness = icp.getFitnessScore();
            }
        }

        PclXYZ::Ptr alignedFull(new PclXYZ);
        pcl::transformPointCloud(*srcFull, *alignedFull, T);

        // PCL 对齐方向是 实测(source) → 模板(target)。对使用方来说要的是
        // 「模板在实测坐标系中的位姿」= T 的逆；Output 仍保留 实测→模板 的对齐点云，
        // 便于与模板点云叠合做比对。
        const Eigen::Matrix4f Tinv = T.inverse();
        const Eigen::Matrix3f R = Tinv.block<3, 3>(0, 0);
        const double pitch = std::asin(static_cast<double>(std::clamp(-R(2, 0), -1.0f, 1.0f)));
        const double roll = std::atan2(static_cast<double>(R(2, 1)), static_cast<double>(R(2, 2)));
        const double yaw = std::atan2(static_cast<double>(R(1, 0)), static_cast<double>(R(0, 0)));
        const double kRad2Deg = 180.0 / 3.14159265358979323846;

        const FPointCloudPtr outCloud = cloudutil::fromPcl(*alignedFull);
        out["Output"] = outCloud;
        out["ColorImage"] = cloudutil::renderColorImage(*outCloud);
        out["PoseX"] = static_cast<double>(Tinv(0, 3));
        out["PoseY"] = static_cast<double>(Tinv(1, 3));
        out["PoseZ"] = static_cast<double>(Tinv(2, 3));
        out["Roll"] = roll * kRad2Deg;
        out["Pitch"] = pitch * kRad2Deg;
        out["Yaw"] = yaw * kRad2Deg;
        out["FitnessScore"] = fitness;
        out["Converged"] = (coarseOk || icpOk);
        if (!icpOk && !coarseOk)
            m_lastError = "配准未收敛（可调大对应点距离或减小体素边长后重试）";
        return ToolResult::ToolOk;
    }
    catch (const std::exception& e)
    {
        m_lastError = std::string("配准失败：") + cloudutil::trimError(e.what());
        return ToolResult::ToolError;
    }
}

void PointCloudRegistrationTool::LoadParam(std::string) {}
void PointCloudRegistrationTool::SaveParam(std::string) {}

std::string PointCloudRegistrationTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["templatePath"] = QString::fromStdString(m_templatePath);
    o["leafSize"] = m_leafSize;
    o["normalRadius"] = m_normalRadius;
    o["fpfhRadius"] = m_fpfhRadius;
    o["maxCorrespondenceDistance"] = m_maxCorrDist;
    o["maxIterations"] = m_maxIter;
    o["icpMaxIterations"] = m_icpMaxIter;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void PointCloudRegistrationTool::LoadParamsFromJson(const std::string& json)
{
    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_templatePath = o["templatePath"].toString().toStdString();
    m_leafSize = o["leafSize"].toDouble(m_leafSize);
    m_normalRadius = o["normalRadius"].toDouble(m_normalRadius);
    m_fpfhRadius = o["fpfhRadius"].toDouble(m_fpfhRadius);
    m_maxCorrDist = o["maxCorrespondenceDistance"].toDouble(m_maxCorrDist);
    m_maxIter = o["maxIterations"].toInt(m_maxIter);
    m_icpMaxIter = o["icpMaxIterations"].toInt(m_icpMaxIter);
}

VF_REGISTER_TOOL_ICON(PointCloudRegistrationTool, "PointCloudRegistrationTool", "3D 模板匹配", "3D", "cloud-register");
