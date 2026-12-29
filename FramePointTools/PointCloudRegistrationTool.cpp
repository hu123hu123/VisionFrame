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
#include <Eigen/Geometry>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace
{
using PclXYZ = pcl::PointCloud<pcl::PointXYZ>;
constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg2Rad = kPi / 180.0;
constexpr double kRad2Deg = 180.0 / kPi;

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

// 计算 query→target 的最近邻命中率：query 中能在 target 的 dist 范围内找到点的比例
double matchRatio(const PclXYZ::Ptr& query, const pcl::search::KdTree<pcl::PointXYZ>& targetTree,
                  double dist)
{
    if (query->empty())
        return 0.0;
    const float d2 = static_cast<float>(dist * dist);
    int hit = 0;
    std::vector<int> idx(1);
    std::vector<float> sqDist(1);
    for (size_t i = 0; i < query->size(); ++i)
    {
        const pcl::PointXYZ& p = query->points[i];
        if (targetTree.nearestKSearch(p, 1, idx, sqDist) > 0 && sqDist[0] <= d2)
            ++hit;
    }
    return static_cast<double>(hit) / static_cast<double>(query->size());
}

// 由 3x3 旋转矩阵（R = Rz*Ry*Rx）提取欧拉角（度）：roll=Rx, pitch=Ry, yaw=Rz
void rotationToRpyDeg(const Eigen::Matrix3f& R, double& roll, double& pitch, double& yaw)
{
    const double p = std::asin(static_cast<double>(std::clamp(-R(2, 0), -1.0f, 1.0f)));
    const double r = std::atan2(static_cast<double>(R(2, 1)), static_cast<double>(R(2, 2)));
    const double y = std::atan2(static_cast<double>(R(1, 0)), static_cast<double>(R(0, 0)));
    roll = r * kRad2Deg;
    pitch = p * kRad2Deg;
    yaw = y * kRad2Deg;
}

// RPY（度）→ 旋转矩阵 R = Rz*Ry*Rx（与点云变换、OBB 约定一致）
Eigen::Matrix4f poseFromXyzRpy(const double p[6])
{
    const Eigen::AngleAxisf rx(static_cast<float>(p[3] * kDeg2Rad), Eigen::Vector3f::UnitX());
    const Eigen::AngleAxisf ry(static_cast<float>(p[4] * kDeg2Rad), Eigen::Vector3f::UnitY());
    const Eigen::AngleAxisf rz(static_cast<float>(p[5] * kDeg2Rad), Eigen::Vector3f::UnitZ());
    Eigen::Matrix4f T = Eigen::Matrix4f::Identity();
    T.block<3, 3>(0, 0) = (rz * ry * rx).toRotationMatrix();
    T(0, 3) = static_cast<float>(p[0]);
    T(1, 3) = static_cast<float>(p[1]);
    T(2, 3) = static_cast<float>(p[2]);
    return T;
}

bool inSearchBox(const Frame3DGraphicBox* box, double x, double y, double z)
{
    return !box || box->containsPoint(x, y, z);
}
} // namespace

PointCloudRegistrationTool::PointCloudRegistrationTool()
    : m_trainBox(std::make_unique<Frame3DGraphicBox>())
    , m_searchBox(std::make_unique<Frame3DGraphicBox>())
    , m_poseLabel(std::make_unique<Frame3DGraphicLabel>())
    , m_resultBox(std::make_unique<Frame3DGraphicBox>())
{
    m_poseLabel->readOnly = true;
    m_poseLabel->setNumber("fontSize", 13.0);
    m_resultBox->readOnly = true;
    m_resultBox->color = 0xCC226633;

    m_axes[0] = std::make_unique<Frame3DGraphicSegment>();
    m_axes[1] = std::make_unique<Frame3DGraphicSegment>();
    m_axes[2] = std::make_unique<Frame3DGraphicSegment>();
    m_axes[0]->color = 0xFFFF3333;
    m_axes[1]->color = 0xFF33CC33;
    m_axes[2]->color = 0xFF3366FF;
    for (int i = 0; i < 3; ++i)
    {
        m_axes[i]->readOnly = true;
        m_axes[i]->lineWidth = 2.0;
    }
}

PointCloudRegistrationTool::~PointCloudRegistrationTool() = default;

void PointCloudRegistrationTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal in;
    in.name = "Input";
    in.type = PinType::PointCloud;
    in.isInput = true;
    ports.push_back(in);

    // 训练视觉数据（TrainVisionData）：默认隐藏，使用者在终端树手动加；有输入时优先于 trainVisionDataPath
    FTerminal tr;
    tr.name = "TrainVisionData";
    tr.type = PinType::PointCloud;
    tr.isInput = true;
    tr.optional = true;
    tr.visibleByDefault = false;
    ports.push_back(tr);

    FTerminal out;
    out.name = "Output";
    out.type = PinType::PointCloud;
    out.isInput = false;
    ports.push_back(out);

    // ---- 对齐 Result：Score/Coverage/Clutter/ID/位姿(PoseX..Rz)/Accepted ----
    for (const char* name : { "Score", "Coverage", "Clutter" })
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Double;
        t.isInput = false;
        ports.push_back(t);
    }
    {
        FTerminal t;
        t.name = "ID";
        t.type = PinType::Int;
        t.isInput = false;
        ports.push_back(t);
    }
    for (const char* name : { "PoseX", "PoseY", "PoseZ", "Rx", "Ry", "Rz" })
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Double;
        t.isInput = false;
        ports.push_back(t);
    }
    {
        FTerminal t;
        t.name = "Accepted";
        t.type = PinType::Bool;
        t.isInput = false;
        ports.push_back(t);
    }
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
    m_acceptNote.clear();
    m_hasResult = false;
    m_trainFromTerminal = false;

    const auto tStart = std::chrono::steady_clock::now();
    auto elapsedMs = [&]() {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tStart).count();
    };

    if (!m_trained)
    {
        m_lastError = "3D PatMax 尚未训练：请先抓取训练视觉数据并点击“训练”";
        return ToolResult::ToolError;
    }

    FPointCloudPtr rawInput;
    const auto it = in.find("Input");
    if (it == in.end() || !cloudutil::fetchCloud(it->second, &rawInput))
    {
        m_lastError = "输入终端没有点云数据";
        return ToolResult::ToolError;
    }
    if (m_locationMode != ConstraintOrigin && m_locationMode != ConstraintBoundingBoxCorners
        && m_locationMode != ConstraintNone)
    {
        m_lastError = "位置约束模式无效（应为 0=Origin / 1=BoundingBoxCorners / 2=None）";
        return ToolResult::ToolError;
    }
    if (m_runMode != RunSearchImage && m_runMode != RunRefineStartPose)
    {
        m_lastError = "RunMode 无效（应为 0=SearchImage / 1=RefineStartPose）";
        return ToolResult::ToolError;
    }
    if (m_scoreMode != ScoreCoverageAndClutter && m_scoreMode != ScoreCoverage
        && m_scoreMode != ScoreApproximateCoverage)
    {
        m_lastError = "ScoreMode 无效";
        return ToolResult::ToolError;
    }
    if (m_trainRegionShape != TrainRegionBox && m_trainRegionShape != TrainRegionWholeImage)
    {
        m_lastError = "训练区域形状无效（应为 0=Box / 1=WholeTrainImage）";
        return ToolResult::ToolError;
    }
    if (m_searchRegionShape != SearchWholeInput && m_searchRegionShape != SearchBox)
    {
        m_lastError = "搜索区域形状无效（应为 0=WholeInput / 1=Box）";
        return ToolResult::ToolError;
    }
    if (m_numberToFind < 1)
        m_numberToFind = 1;

    try
    {
        // ---- 1) 训练视觉数据（TrainVisionData）----
        FPointCloudPtr trainSrc;
        if (m_trainFromInput)
        {
            trainSrc = rawInput;
            m_trainFromTerminal = true;
        }
        else if (const auto itT = in.find("TrainVisionData"); itT != in.end()
                 && cloudutil::fetchCloud(itT->second, &trainSrc))
        {
            m_trainFromTerminal = true;
        }
        else if (!m_trainVisionDataPath.empty())
        {
            auto loaded = std::make_shared<FPointCloud>();
            std::string err;
            if (!cloudio::load(m_trainVisionDataPath, *loaded, err))
            {
                m_lastError = "训练视觉数据加载失败：" + err;
                return ToolResult::ToolError;
            }
            trainSrc = loaded;
        }
        if (!trainSrc || trainSrc->empty())
        {
            m_lastError = "缺少训练视觉数据：请抓取训练视觉数据、连接 TrainVisionData 终端或设置训练数据路径";
            return ToolResult::ToolError;
        }

        // ---- 2) 训练：按 TrainRegion 从训练视觉数据取模型点集 ----
        const bool trainWhole = (m_trainRegionShape == TrainRegionWholeImage);
        const Frame3DGraphicBox* tbox = static_cast<const Frame3DGraphicBox*>(m_trainBox.get());
        auto modelCloud = std::make_shared<FPointCloud>();
        modelCloud->reserve(trainSrc->size());
        for (size_t i = 0; i < trainSrc->size(); ++i)
        {
            const double x = trainSrc->x(i), y = trainSrc->y(i), z = trainSrc->z(i);
            if (trainWhole || (tbox && tbox->containsPoint(x, y, z)))
                modelCloud->pushPoint(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z));
        }
        if (modelCloud->size() < 10)
        {
            m_lastError = "训练区域内的点太少（至少 10 点），请调整 TrainRegion";
            return ToolResult::ToolError;
        }
        if (m_trainTimeoutEnabled && m_trainTimeoutMs > 0.0 && elapsedMs() > m_trainTimeoutMs)
        {
            char buf[128];
            std::snprintf(buf, sizeof(buf), "训练超时（%.0f ms > %.0f ms）", elapsedMs(), m_trainTimeoutMs);
            m_lastError = buf;
            return ToolResult::ToolError;
        }

        // Origin：Pattern Space → 训练数据空间
        const Eigen::Matrix4f O = poseFromXyzRpy(m_origin);

        // 运行时输入：SearchRegion=Box 时只保留框内点
        FPointCloudPtr searchSrc = rawInput;
        if (m_searchRegionShape == SearchBox && m_searchBox)
        {
            const auto* sbox = static_cast<const Frame3DGraphicBox*>(m_searchBox.get());
            auto filtered = std::make_shared<FPointCloud>();
            const bool hasRgb = rawInput->hasRgb();
            for (size_t i = 0; i < rawInput->size(); ++i)
            {
                const float x = rawInput->x(i), y = rawInput->y(i), z = rawInput->z(i);
                if (sbox && sbox->containsPoint(x, y, z))
                    filtered->pushPoint(x, y, z, hasRgb ? &rawInput->rgb[i * 3] : nullptr);
            }
            if (filtered->size() < 10)
            {
                m_lastError = "搜索区域框内的输入点云太少（至少 10 点），请调整搜索区域框";
                return ToolResult::ToolError;
            }
            searchSrc = filtered;
        }

        const PclXYZ::Ptr srcFull = cloudutil::toPcl(searchSrc);
        const PclXYZ::Ptr tgtFull = cloudutil::toPcl(FPointCloudPtr(modelCloud));
        if (srcFull->size() < 10 || tgtFull->size() < 10)
        {
            m_lastError = "实测点云或训练模型点数太少（至少 10 点）";
            return ToolResult::ToolError;
        }

        // ---- 3) Granularity：体素/法线/FPFH/对应点距离由粒度派生 ----
        double gran = m_granularity;
        if (m_granularityAuto)
        {
            double mn[3], mx[3];
            cloudutil::boundsOf(*tgtFull, mn, mx);
            const double diag = std::sqrt((mx[0] - mn[0]) * (mx[0] - mn[0])
                                        + (mx[1] - mn[1]) * (mx[1] - mn[1])
                                        + (mx[2] - mn[2]) * (mx[2] - mn[2]));
            const double sp = cloudutil::estimateSpacing(*tgtFull);
            gran = std::max(sp * 2.0, diag / 150.0);
            gran = std::max(1e-4, std::min(0.02, gran));
        }
        if (!(gran > 0.0))
        {
            m_lastError = "Granularity 必须大于 0";
            return ToolResult::ToolError;
        }
        const double leaf = gran;
        const double normalRadius = gran * 2.0;
        const double fpfhRadius = gran * 4.0;
        const double maxCorrDist = gran * 4.0;

        const PclXYZ::Ptr srcDS = voxelDown(srcFull, static_cast<float>(leaf));
        const PclXYZ::Ptr tgtDS = voxelDown(tgtFull, static_cast<float>(leaf));
        if (srcDS->size() < 10 || tgtDS->size() < 10)
        {
            m_lastError = "降采样后点数太少，请减小 Granularity";
            return ToolResult::ToolError;
        }

        pcl::PointCloud<pcl::Normal>::Ptr srcNormals, tgtNormals;
        pcl::search::KdTree<pcl::PointXYZ>::Ptr srcTree, tgtTree;
        if (!computeNormals(srcDS, normalRadius, srcNormals, srcTree) ||
            !computeNormals(tgtDS, normalRadius, tgtNormals, tgtTree))
        {
            m_lastError = "法线估计失败，请增大 Granularity";
            return ToolResult::ToolError;
        }
        pcl::PointCloud<pcl::FPFHSignature33>::Ptr srcFpfh, tgtFpfh;
        if (!computeFpfh(srcDS, srcNormals, fpfhRadius, srcTree, srcFpfh) ||
            !computeFpfh(tgtDS, tgtNormals, fpfhRadius, tgtTree, tgtFpfh))
        {
            m_lastError = "FPFH 特征计算失败，请增大 Granularity";
            return ToolResult::ToolError;
        }

        // ---- 4) 配准：RefineStartPose 从 StartPose 细化；否则 FPFH 粗配准 + ICP ----
        Eigen::Matrix4f init = Eigen::Matrix4f::Identity();
        bool coarseOk = false;
        const bool refineMode = (m_runMode == RunRefineStartPose);
        if (refineMode)
        {
            const Eigen::Matrix4f S = poseFromXyzRpy(m_startPose);   // Pattern → Runtime
            init = O.inverse() * S.inverse();                         // Runtime → Training
            coarseOk = true;
        }
        else
        {
            pcl::SampleConsensusPrerejective<pcl::PointXYZ, pcl::PointXYZ, pcl::FPFHSignature33> align;
            align.setInputSource(srcDS);
            align.setSourceFeatures(srcFpfh);
            align.setInputTarget(tgtDS);
            align.setTargetFeatures(tgtFpfh);
            align.setMaximumIterations(3000);
            align.setNumberOfSamples(3);
            align.setCorrespondenceRandomness(5);
            align.setSimilarityThreshold(0.9f);
            align.setMaxCorrespondenceDistance(static_cast<float>(maxCorrDist));
            align.setInlierFraction(static_cast<float>(std::clamp(m_granularityFineFraction, 0.05, 1.0)));
            pcl::PointCloud<pcl::PointXYZ> aligned;
            align.align(aligned);
            coarseOk = align.hasConverged();
            if (coarseOk)
                init = align.getFinalTransformation();
        }

        Eigen::Matrix4f T = init;
        bool icpOk = false;
        {
            pcl::IterativeClosestPoint<pcl::PointXYZ, pcl::PointXYZ> icp;
            icp.setInputSource(srcDS);
            icp.setInputTarget(tgtDS);
            icp.setMaxCorrespondenceDistance(static_cast<float>(maxCorrDist));
            icp.setMaximumIterations(50);
            icp.setTransformationEpsilon(1e-8);
            icp.setEuclideanFitnessEpsilon(1e-6);
            pcl::PointCloud<pcl::PointXYZ> finalDS;
            icp.align(finalDS, init);
            icpOk = icp.hasConverged();
            if (icpOk)
                T = icp.getFinalTransformation();
        }
        const bool converged = coarseOk || icpOk;

        // T：Runtime → Training；Tinv：Training → Runtime
        const Eigen::Matrix4f Tinv = T.inverse();
        // Pose = Pattern → Runtime = Tinv * Origin
        const Eigen::Matrix4f pose = Tinv * O;
        const Eigen::Matrix3f Rpose = pose.block<3, 3>(0, 0);
        double rxDeg = 0.0, ryDeg = 0.0, rzDeg = 0.0;
        rotationToRpyDeg(Rpose, rxDeg, ryDeg, rzDeg);
        const double poseX = static_cast<double>(pose(0, 3));
        const double poseY = static_cast<double>(pose(1, 3));
        const double poseZ = static_cast<double>(pose(2, 3));

        // ---- 5) 评分：Coverage / Clutter / Score ----
        const double dist = maxCorrDist;
        pcl::search::KdTree<pcl::PointXYZ> treeAlignedDS, treeTgtDS;
        PclXYZ::Ptr alignedDS(new PclXYZ);
        pcl::transformPointCloud(*srcDS, *alignedDS, T);
        treeAlignedDS.setInputCloud(alignedDS);
        treeTgtDS.setInputCloud(tgtDS);
        const double coverageBase = matchRatio(tgtDS, treeAlignedDS, dist);
        const double clutter = 1.0 - matchRatio(alignedDS, treeTgtDS, dist);
        double coverage = coverageBase;
        double score = 0.0;
        if (m_scoreMode == ScoreCoverage)
        {
            score = coverage;
        }
        else if (m_scoreMode == ScoreApproximateCoverage)
        {
            coverage = matchRatio(tgtDS, treeAlignedDS, dist * 2.0);
            score = coverage;
        }
        else
        {
            score = coverage - m_clutterMultiplier * clutter;
        }
        score = std::clamp(score, 0.0, 1.0);
        coverage = std::clamp(coverage, 0.0, 1.0);
        const double clutterOut = std::clamp(clutter, 0.0, 1.0);

        // ---- 6) 结果边界框 + 结果图形 ----
        if (m_resultBox && tbox)
        {
            const double s[3] = { tbox->getNumber("sizeX"), tbox->getNumber("sizeY"), tbox->getNumber("sizeZ") };
            const Eigen::Vector3f c(static_cast<float>(tbox->getNumber("centerX")),
                                    static_cast<float>(tbox->getNumber("centerY")),
                                    static_cast<float>(tbox->getNumber("centerZ")));
            const Eigen::Vector3f cw = Tinv.block<3, 3>(0, 0) * c + Tinv.block<3, 1>(0, 3);
            const Eigen::AngleAxisf brx(static_cast<float>(tbox->getNumber("rx") * kDeg2Rad), Eigen::Vector3f::UnitX());
            const Eigen::AngleAxisf bry(static_cast<float>(tbox->getNumber("ry") * kDeg2Rad), Eigen::Vector3f::UnitY());
            const Eigen::AngleAxisf brz(static_cast<float>(tbox->getNumber("rz") * kDeg2Rad), Eigen::Vector3f::UnitZ());
            const Eigen::Matrix3f Rb = (brz * bry * brx).toRotationMatrix();
            double brxDeg = 0, bryDeg = 0, brzDeg = 0;
            rotationToRpyDeg(Tinv.block<3, 3>(0, 0) * Rb, brxDeg, bryDeg, brzDeg);
            m_resultBox->setNumber("centerX", static_cast<double>(cw.x()));
            m_resultBox->setNumber("centerY", static_cast<double>(cw.y()));
            m_resultBox->setNumber("centerZ", static_cast<double>(cw.z()));
            m_resultBox->setNumber("sizeX", s[0]);
            m_resultBox->setNumber("sizeY", s[1]);
            m_resultBox->setNumber("sizeZ", s[2]);
            m_resultBox->setNumber("rx", brxDeg);
            m_resultBox->setNumber("ry", bryDeg);
            m_resultBox->setNumber("rz", brzDeg);
            m_resultBox->visible = m_showBoundingBox;
            m_resultBox->readOnly = true;
        }

        // 位姿轴（红 X / 绿 Y / 蓝 Z）
        {
            const double boxDiag = std::sqrt((tbox ? tbox->getNumber("sizeX") : 0.1) * (tbox ? tbox->getNumber("sizeX") : 0.1)
                                           + (tbox ? tbox->getNumber("sizeY") : 0.1) * (tbox ? tbox->getNumber("sizeY") : 0.1)
                                           + (tbox ? tbox->getNumber("sizeZ") : 0.1) * (tbox ? tbox->getNumber("sizeZ") : 0.1));
            const double len = std::max(0.005, 0.3 * boxDiag);
            const Eigen::Vector3f p0(static_cast<float>(poseX), static_cast<float>(poseY), static_cast<float>(poseZ));
            for (int k = 0; k < 3; ++k)
            {
                const Eigen::Vector3f d = Rpose.col(k);
                m_axes[k]->setNumber("x1", p0.x());
                m_axes[k]->setNumber("y1", p0.y());
                m_axes[k]->setNumber("z1", p0.z());
                m_axes[k]->setNumber("x2", static_cast<double>(p0.x() + d.x() * static_cast<float>(len)));
                m_axes[k]->setNumber("y2", static_cast<double>(p0.y() + d.y() * static_cast<float>(len)));
                m_axes[k]->setNumber("z2", static_cast<double>(p0.z() + d.z() * static_cast<float>(len)));
                m_axes[k]->visible = m_showPose;
                m_axes[k]->readOnly = true;
            }
            if (m_poseLabel)
            {
                m_poseLabel->setNumber("centerX", poseX);
                m_poseLabel->setNumber("centerY", poseY);
                m_poseLabel->setNumber("centerZ", poseZ);
                char buf[240];
                std::snprintf(buf, sizeof(buf), "ID 0  Score %.3f  (%.3f, %.3f, %.3f)  RPY (%.1f, %.1f, %.1f)",
                              score, poseX, poseY, poseZ, rxDeg, ryDeg, rzDeg);
                m_poseLabel->setString("text", buf);
                m_poseLabel->visible = true;
                m_poseLabel->readOnly = true;
            }
        }

        // ---- 7) 接受判定：收敛 + Score + 角度区域 + 搜索区域位置约束 + 超时 ----
        bool accepted = converged;
        std::string note;
        if (!accepted)
            note = "配准未收敛";
        if (accepted && score < m_acceptThreshold)
        {
            accepted = false;
            note = "Score 低于接受阈值";
        }
        if (accepted)
        {
            // 角度区域（弧度，与 VP API 一致）
            double ang[3] = { rxDeg * kDeg2Rad, ryDeg * kDeg2Rad, rzDeg * kDeg2Rad };
            if (m_zoneDecomp == EulerZYZMovingAxes)
            {
                const double b = std::acos(std::clamp(static_cast<double>(Rpose(2, 2)), -1.0, 1.0));
                const double a = std::atan2(static_cast<double>(Rpose(1, 2)), static_cast<double>(Rpose(0, 2)));
                const double cc = std::atan2(static_cast<double>(Rpose(2, 1)), -static_cast<double>(Rpose(2, 0)));
                ang[0] = a; ang[1] = b; ang[2] = cc;
            }
            for (int i = 0; i < 3 && accepted; ++i)
            {
                const double lo = m_zoneLow[i] - m_zoneOverlap[i];
                const double hi = m_zoneHigh[i] + m_zoneOverlap[i];
                if (ang[i] < lo - 1e-9 || ang[i] > hi + 1e-9)
                {
                    accepted = false;
                    char buf[160];
                    std::snprintf(buf, sizeof(buf), "角度超出区域（第 %d 轴 %.2f° 不在 [%.2f°, %.2f°]）",
                                  i + 1, ang[i] * kRad2Deg, lo * kRad2Deg, hi * kRad2Deg);
                    note = buf;
                }
            }
        }
        if (accepted && m_locationMode != ConstraintNone && m_searchRegionShape == SearchBox && m_searchBox)
        {
            const auto* sbox = static_cast<const Frame3DGraphicBox*>(m_searchBox.get());
            if (sbox)
            {
                if (m_locationMode == ConstraintOrigin)
                {
                    if (!inSearchBox(sbox, poseX, poseY, poseZ))
                    {
                        accepted = false;
                        note = "结果原点在搜索区域外";
                    }
                }
                else if (m_locationMode == ConstraintBoundingBoxCorners && m_resultBox)
                {
                    const auto* rbox = static_cast<const Frame3DGraphicBox*>(m_resultBox.get());
                    const std::vector<double> cs = rbox->corners();
                    for (size_t k = 0; k + 2 < cs.size(); k += 3)
                    {
                        if (!inSearchBox(sbox, cs[k], cs[k + 1], cs[k + 2]))
                        {
                            accepted = false;
                            note = "结果边界框角点在搜索区域外";
                            break;
                        }
                    }
                }
            }
        }
        if (accepted && m_timeoutEnabled && m_timeoutMs > 0.0 && elapsedMs() > m_timeoutMs)
        {
            accepted = false;
            char buf[128];
            std::snprintf(buf, sizeof(buf), "搜索超时（%.0f ms > %.0f ms）", elapsedMs(), m_timeoutMs);
            note = buf;
        }
        m_acceptNote = note;

        // ---- 8) 输出 ----
        // Output：匹配到的训练模型点集（对应 Result.GetVisionData()），位于运行时空间
        PclXYZ::Ptr outModelPcl(new PclXYZ);
        pcl::transformPointCloud(*tgtFull, *outModelPcl, Tinv);
        FPointCloudPtr matchedModel;
        if (m_saveTrainedVisionData)
            matchedModel = cloudutil::fromPcl(*outModelPcl);
        else
            matchedModel = std::make_shared<FPointCloud>();

        out["Output"] = matchedModel;
        out["Score"] = score;
        out["Coverage"] = coverage;
        out["Clutter"] = clutterOut;
        out["ID"] = 0;
        out["PoseX"] = poseX;
        out["PoseY"] = poseY;
        out["PoseZ"] = poseZ;
        out["Rx"] = rxDeg;
        out["Ry"] = ryDeg;
        out["Rz"] = rzDeg;
        out["Accepted"] = accepted;

        m_hasResult = true;
        if (!converged)
            m_lastError = "配准未收敛（可减小 Granularity 或改用 RefineStartPose 重试）";
        return ToolResult::ToolOk;
    }
    catch (const std::exception& e)
    {
        m_lastError = std::string("3D PatMax 执行失败：") + cloudutil::trimError(e.what());
        return ToolResult::ToolError;
    }
}

void PointCloudRegistrationTool::LoadParam(std::string) {}
void PointCloudRegistrationTool::SaveParam(std::string) {}

std::string PointCloudRegistrationTool::SaveParamsToJson() const
{
    FJsonObject o;
    o["trainVisionDataPath"] = FString::fromStdString(m_trainVisionDataPath);
    o["trainFromInput"] = m_trainFromInput;
    o["trainRegionShape"] = m_trainRegionShape;
    for (int i = 0; i < 6; ++i)
    {
        static const char* names[6] = { "originX", "originY", "originZ", "originRx", "originRy", "originRz" };
        o[names[i]] = m_origin[i];
    }
    o["granularity"] = m_granularity;
    o["granularityAutoSelect"] = m_granularityAuto;
    o["granularityFineFraction"] = m_granularityFineFraction;
    o["trainTimeoutMs"] = m_trainTimeoutMs;
    o["trainTimeoutEnabled"] = m_trainTimeoutEnabled;
    o["trained"] = m_trained;

    o["numberToFind"] = m_numberToFind;
    o["acceptThreshold"] = m_acceptThreshold;
    o["clutterMultiplier"] = m_clutterMultiplier;
    o["timeoutMs"] = m_timeoutMs;
    o["timeoutEnabled"] = m_timeoutEnabled;
    o["locationConstraintMode"] = m_locationMode;
    o["saveTrainedVisionDataInResults"] = m_saveTrainedVisionData;
    o["runMode"] = m_runMode;
    o["scoreMode"] = m_scoreMode;
    o["zoneAngleDecomposition"] = m_zoneDecomp;
    o["xyzOverlap"] = m_xyzOverlap;
    static const char* zoneNames[3] = { "zoneAngleFirst", "zoneAngleSecond", "zoneAngleThird" };
    for (int i = 0; i < 3; ++i)
    {
        const std::string base = zoneNames[i];
        o[base + "Low"] = m_zoneLow[i];
        o[base + "High"] = m_zoneHigh[i];
        o[base + "Overlap"] = m_zoneOverlap[i];
    }
    static const char* poseNames[6] = { "startPoseX", "startPoseY", "startPoseZ",
                                        "startPoseRx", "startPoseRy", "startPoseRz" };
    for (int i = 0; i < 6; ++i)
        o[poseNames[i]] = m_startPose[i];

    o["searchRegionShape"] = m_searchRegionShape;
    o["showPose"] = m_showPose;
    o["showBoundingBox"] = m_showBoundingBox;
    o["showTrainedModel"] = m_showTrainedModel;

    if (m_trainBox)
        o["trainBox"] = FString(m_trainBox->toJson());
    if (m_searchBox)
        o["searchBox"] = FString(m_searchBox->toJson());
    return FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
}

void PointCloudRegistrationTool::LoadParamsFromJson(const std::string& json)
{
    const FJsonObject o = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();
    m_trainVisionDataPath = o["trainVisionDataPath"].toString().toStdString();
    m_trainFromInput = o["trainFromInput"].toBool(m_trainFromInput);
    m_trainRegionShape = o["trainRegionShape"].toInt(m_trainRegionShape);
    static const char* names[6] = { "originX", "originY", "originZ", "originRx", "originRy", "originRz" };
    for (int i = 0; i < 6; ++i)
        m_origin[i] = o[names[i]].toDouble(m_origin[i]);
    m_granularity = o["granularity"].toDouble(m_granularity);
    m_granularityAuto = o["granularityAutoSelect"].toBool(m_granularityAuto);
    m_granularityFineFraction = o["granularityFineFraction"].toDouble(m_granularityFineFraction);
    m_trainTimeoutMs = o["trainTimeoutMs"].toDouble(m_trainTimeoutMs);
    m_trainTimeoutEnabled = o["trainTimeoutEnabled"].toBool(m_trainTimeoutEnabled);
    m_trained = o["trained"].toBool(m_trained);

    m_numberToFind = o["numberToFind"].toInt(m_numberToFind);
    m_acceptThreshold = o["acceptThreshold"].toDouble(m_acceptThreshold);
    m_clutterMultiplier = o["clutterMultiplier"].toDouble(m_clutterMultiplier);
    m_timeoutMs = o["timeoutMs"].toDouble(m_timeoutMs);
    m_timeoutEnabled = o["timeoutEnabled"].toBool(m_timeoutEnabled);
    m_locationMode = o["locationConstraintMode"].toInt(m_locationMode);
    m_saveTrainedVisionData = o["saveTrainedVisionDataInResults"].toBool(m_saveTrainedVisionData);
    m_runMode = o["runMode"].toInt(m_runMode);
    m_scoreMode = o["scoreMode"].toInt(m_scoreMode);
    m_zoneDecomp = o["zoneAngleDecomposition"].toInt(m_zoneDecomp);
    m_xyzOverlap = o["xyzOverlap"].toDouble(m_xyzOverlap);
    static const char* zoneNames[3] = { "zoneAngleFirst", "zoneAngleSecond", "zoneAngleThird" };
    for (int i = 0; i < 3; ++i)
    {
        const std::string base = zoneNames[i];
        m_zoneLow[i] = o[base + "Low"].toDouble(m_zoneLow[i]);
        m_zoneHigh[i] = o[base + "High"].toDouble(m_zoneHigh[i]);
        m_zoneOverlap[i] = o[base + "Overlap"].toDouble(m_zoneOverlap[i]);
    }
    static const char* poseNames[6] = { "startPoseX", "startPoseY", "startPoseZ",
                                        "startPoseRx", "startPoseRy", "startPoseRz" };
    for (int i = 0; i < 6; ++i)
        m_startPose[i] = o[poseNames[i]].toDouble(m_startPose[i]);

    m_searchRegionShape = o["searchRegionShape"].toInt(m_searchRegionShape);
    m_showPose = o["showPose"].toBool(m_showPose);
    m_showBoundingBox = o["showBoundingBox"].toBool(m_showBoundingBox);
    m_showTrainedModel = o["showTrainedModel"].toBool(m_showTrainedModel);

    if (o.contains("trainBox") && m_trainBox)
        m_trainBox->fromJson(o["trainBox"].toString().toStdString());
    if (o.contains("searchBox") && m_searchBox)
        m_searchBox->fromJson(o["searchBox"].toString().toStdString());
}

VF_REGISTER_TOOL_ICON(PointCloudRegistrationTool, "PointCloudRegistrationTool", "3D PatMax", "3D", "cloud-register");
