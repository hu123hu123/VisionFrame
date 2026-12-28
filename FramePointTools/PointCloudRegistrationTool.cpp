#include "PointCloudRegistrationTool.h"
#include "FJson.h"
#include "CloudIO.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"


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
#include <cstdio>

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

PointCloudRegistrationTool::PointCloudRegistrationTool()
    : m_box(std::make_unique<Frame3DGraphicBox>())
    , m_poseLabel(std::make_unique<Frame3DGraphicLabel>())
{
    m_poseLabel->readOnly = true;
    m_poseLabel->setNumber("fontSize", 13.0);
}

PointCloudRegistrationTool::~PointCloudRegistrationTool() = default;

Frame3DGraphicBase* PointCloudRegistrationTool::get3DGraphicBase(int index) const
{
    return index == 0 ? m_box.get() : nullptr;
}

void PointCloudRegistrationTool::set3DGraphicBase(int index, Frame3DGraphicBase* g)
{
    (void)index;
    if (!g)
        return;
    if (g->typeName() != "Box")
    {
        delete g;
        return;
    }
    m_box.reset(g);
}

int PointCloudRegistrationTool::get3DResultGraphicCount() const
{
    return m_poseLabel ? 1 : 0;
}

Frame3DGraphicBase* PointCloudRegistrationTool::get3DResultGraphicBase(int index) const
{
    return index == 0 ? m_poseLabel.get() : nullptr;
}

void PointCloudRegistrationTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal in;
    in.name = "Input";
    in.type = PinType::PointCloud;
    in.isInput = true;
    ports.push_back(in);

    // 可选模板来源：默认不显示，使用者在终端树手动加；有输入时优先于界面 templatePath
    FTerminal tpl;
    tpl.name = "Template";
    tpl.type = PinType::PointCloud;
    tpl.isInput = true;
    tpl.optional = true;
    tpl.visibleByDefault = false;
    ports.push_back(tpl);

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
    // 模板来源：Template 终端有输入时优先（终端优先于界面参数）
    FPointCloudPtr tplSrc;
    bool templateFromTerminal = false;
    if (const auto itT = in.find("Template"); itT != in.end() && cloudutil::fetchCloud(itT->second, &tplSrc))
        templateFromTerminal = true;
    m_templateFromTerminal = templateFromTerminal;

    if (!templateFromTerminal && m_templatePath.empty())
    {
        m_lastError = "未设置模板点云文件路径（或在终端树添加并连接 Template 输入终端）";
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
        if (templateFromTerminal)
        {
            // 取 Template 点云落在模板框（Box，OBB）内的点作为模板
            const auto* box = static_cast<const Frame3DGraphicBox*>(m_box.get());
            auto sub = std::make_shared<FPointCloud>();
            const bool hasRgb = tplSrc->hasRgb();
            for (size_t i = 0; i < tplSrc->size(); ++i)
            {
                const float x = tplSrc->x(i), y = tplSrc->y(i), z = tplSrc->z(i);
                if (box && box->containsPoint(x, y, z))
                    sub->pushPoint(x, y, z, hasRgb ? &tplSrc->rgb[i * 3] : nullptr);
            }
            if (sub->size() < 10)
            {
                m_lastError = "Template 输入点云在模板框内的点数太少（至少 10 点），请调整框";
                return ToolResult::ToolError;
            }
            tplCloud = sub;
        }
        else
        {
            std::string err;
            if (!cloudio::load(FrameToolBase::resolvePath(m_templatePath), *tplCloud, err))
            {
                m_lastError = "模板加载失败：" + err;
                return ToolResult::ToolError;
            }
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
        const double poseX = static_cast<double>(Tinv(0, 3));
        const double poseY = static_cast<double>(Tinv(1, 3));
        const double poseZ = static_cast<double>(Tinv(2, 3));
        out["Output"] = outCloud;
        out["ColorImage"] = cloudutil::renderColorImage(*outCloud);
        out["PoseX"] = poseX;
        out["PoseY"] = poseY;
        out["PoseZ"] = poseZ;
        out["Roll"] = roll * kRad2Deg;
        out["Pitch"] = pitch * kRad2Deg;
        out["Yaw"] = yaw * kRad2Deg;
        out["FitnessScore"] = fitness;
        out["Converged"] = (coarseOk || icpOk);
        if (m_poseLabel)
        {
            m_poseLabel->setNumber("centerX", poseX);
            m_poseLabel->setNumber("centerY", poseY);
            m_poseLabel->setNumber("centerZ", poseZ);
            char buf[200];
            std::snprintf(buf, sizeof(buf), "位姿 (%.3f, %.3f, %.3f)  RPY (%.1f, %.1f, %.1f)",
                          poseX, poseY, poseZ, roll * kRad2Deg, pitch * kRad2Deg, yaw * kRad2Deg);
            m_poseLabel->setString("text", buf);
        }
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
    FJsonObject o;
    o["templatePath"] = FString::fromStdString(m_templatePath);
    o["leafSize"] = m_leafSize;
    o["normalRadius"] = m_normalRadius;
    o["fpfhRadius"] = m_fpfhRadius;
    o["maxCorrespondenceDistance"] = m_maxCorrDist;
    o["maxIterations"] = m_maxIter;
    o["icpMaxIterations"] = m_icpMaxIter;
    if (m_box)
        o["box"] = FString(m_box->toJson());
    return FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
}

void PointCloudRegistrationTool::LoadParamsFromJson(const std::string& json)
{
    const FJsonObject o = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();
    m_templatePath = o["templatePath"].toString().toStdString();
    m_leafSize = o["leafSize"].toDouble(m_leafSize);
    m_normalRadius = o["normalRadius"].toDouble(m_normalRadius);
    m_fpfhRadius = o["fpfhRadius"].toDouble(m_fpfhRadius);
    m_maxCorrDist = o["maxCorrespondenceDistance"].toDouble(m_maxCorrDist);
    m_maxIter = o["maxIterations"].toInt(m_maxIter);
    m_icpMaxIter = o["icpMaxIterations"].toInt(m_icpMaxIter);
    if (o.contains("box") && m_box)
        m_box->fromJson(o["box"].toString().toStdString());
}

VF_REGISTER_TOOL_ICON(PointCloudRegistrationTool, "PointCloudRegistrationTool", "3D 模板匹配", "3D", "cloud-register");
