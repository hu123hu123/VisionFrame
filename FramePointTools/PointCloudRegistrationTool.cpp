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

// 多实例上限（与文档 Phase 5 的「结果去重，上限 8」一致）：超过的 NumberToFind 按 8 处理，
// 否则终端/记录键数量与搜索耗时都会失控。
constexpr int kMaxInstances = 8;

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
    in.name = "InputImage";
    in.type = PinType::RangeImage;
    in.isInput = true;
    ports.push_back(in);

    // 双输入口径：点云可直连 InputCloud（不经栅格化，层叠点不丢）；有 InputImage 时以深度图为准
    FTerminal cl;
    cl.name = "InputCloud";
    cl.type = PinType::PointCloud;
    cl.isInput = true;
    cl.optional = true;
    ports.push_back(cl);

    // 可由上游数据替代的终端默认隐藏（契约 §8.4.5）：ColorImage 本批只做尺寸校验
    FTerminal color;
    color.name = "ColorImage";
    color.type = PinType::Image;
    color.isInput = true;
    color.optional = true;
    color.visibleByDefault = false;
    ports.push_back(color);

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

    // 多实例（NumberToFind>1）：Count + Result{i}.ID/Score/Coverage/Clutter/PoseX..Rz。
    // 默认隐藏（不占节点引脚），结果页与记录树按名取值即可；NumberToFind==1 时一个都不声明，
    // 保证单实例工程的输出键集合与旧版本一致。
    const int n = std::min(m_numberToFind, kMaxInstances);
    if (n > 1)
    {
        auto add = [&ports](const std::string& name, PinType type) {
            FTerminal t;
            t.name = name;
            t.type = type;
            t.isInput = false;
            t.visibleByDefault = false;
            ports.push_back(t);
        };
        add("Count", PinType::Int);
        for (int i = 1; i <= n; ++i)
        {
            const std::string p = "Result" + std::to_string(i) + ".";
            add(p + "ID", PinType::Int);
            for (const char* f : { "Score", "Coverage", "Clutter", "PoseX", "PoseY", "PoseZ", "Rx", "Ry", "Rz" })
                add(p + f, PinType::Double);
        }
    }

    // 记录键（对齐 VP RunResult.GetTrainImageData/GetTrainRegion）：本次训练用的点云（裁剪前）
    // 与训练区域（JSON），默认隐藏、追加在所有输出末尾
    {
        FTerminal t;
        t.name = "TrainImage";
        t.type = PinType::PointCloud;
        t.isInput = false;
        t.visibleByDefault = false;
        ports.push_back(t);
    }
    {
        FTerminal t;
        t.name = "TrainRegion";
        t.type = PinType::String;
        t.isInput = false;
        t.visibleByDefault = false;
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
    std::string err;
    if (!cloudutil::inputCloudFromRange(in, &rawInput, &err))
    {
        m_lastError = err;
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
    // 非法参数只在本次执行内兜底，不回写 m_numberToFind：就地改参数成员会被 SaveParamsToJson
    // 静默落盘，且执行线程写参成员与界面线程存在并发读写。
    const bool multiInstance = (m_numberToFind > 1);
    const int  wantCount = std::max(1, std::min(m_numberToFind, kMaxInstances));

    try
    {
        // ---- 1) 训练视觉数据（TrainVisionData）----
        FPointCloudPtr trainSrc;
        if (m_trainFromInput)
        {
            // 抓取训练数据 = 用本次输入（现在由 InputImage 深度图换算出的点云），语义不变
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

        // ---- 4) 单实例配准 ----
        // T: Runtime→Training、Tinv: Training→Runtime、Pose = Pattern→Runtime = Tinv * Origin。
        // 抽成 lambda：多实例时只换「未被剔除的源点集」，模型侧的降采样/法线/FPFH 只算一次。
        struct Instance
        {
            Eigen::Matrix4f Tinv{ Eigen::Matrix4f::Identity() };
            bool            converged{ false };
            double          score{ 0.0 }, coverage{ 0.0 }, clutter{ 0.0 };
            double          poseX{ 0.0 }, poseY{ 0.0 }, poseZ{ 0.0 };
            double          rxDeg{ 0.0 }, ryDeg{ 0.0 }, rzDeg{ 0.0 };
            Eigen::Matrix3f Rpose{ Eigen::Matrix3f::Identity() };
            bool            accepted{ false };
            std::string     note;
        };
        const bool   refineMode = (m_runMode == RunRefineStartPose);
        const double dist = maxCorrDist;

        auto matchOne = [&](const PclXYZ::Ptr& src,
                            const pcl::PointCloud<pcl::FPFHSignature33>::Ptr& srcFeat,
                            Instance& r)
        {
            Eigen::Matrix4f init = Eigen::Matrix4f::Identity();
            bool coarseOk = false;
            if (refineMode)
            {
                const Eigen::Matrix4f S = poseFromXyzRpy(m_startPose);   // Pattern → Runtime
                init = O.inverse() * S.inverse();                         // Runtime → Training
                coarseOk = true;
            }
            else
            {
                pcl::SampleConsensusPrerejective<pcl::PointXYZ, pcl::PointXYZ, pcl::FPFHSignature33> align;
                align.setInputSource(src);
                align.setSourceFeatures(srcFeat);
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
                icp.setInputSource(src);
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
            r.converged = coarseOk || icpOk;
            r.Tinv = T.inverse();
            const Eigen::Matrix4f pose = r.Tinv * O;   // Pattern → Runtime
            r.Rpose = pose.block<3, 3>(0, 0);
            rotationToRpyDeg(r.Rpose, r.rxDeg, r.ryDeg, r.rzDeg);
            r.poseX = static_cast<double>(pose(0, 3));
            r.poseY = static_cast<double>(pose(1, 3));
            r.poseZ = static_cast<double>(pose(2, 3));

            // 评分：Coverage / Clutter / Score（clutter 只影响默认模式，Coverage* 模式下仍回报）
            pcl::search::KdTree<pcl::PointXYZ> treeAligned, treeTgt;
            PclXYZ::Ptr alignedSrc(new PclXYZ);
            pcl::transformPointCloud(*src, *alignedSrc, T);
            treeAligned.setInputCloud(alignedSrc);
            treeTgt.setInputCloud(tgtDS);
            const double coverageBase = matchRatio(tgtDS, treeAligned, dist);
            const double clutter = 1.0 - matchRatio(alignedSrc, treeTgt, dist);
            double coverage = coverageBase;
            double score = 0.0;
            if (m_scoreMode == ScoreCoverage)
            {
                score = coverage;
            }
            else if (m_scoreMode == ScoreApproximateCoverage)
            {
                coverage = matchRatio(tgtDS, treeAligned, dist * 2.0);
                score = coverage;
            }
            else
            {
                score = coverage - m_clutterMultiplier * clutter;
            }
            r.score = std::clamp(score, 0.0, 1.0);
            r.coverage = std::clamp(coverage, 0.0, 1.0);
            r.clutter = std::clamp(clutter, 0.0, 1.0);
        };

        // 结果边界框：训练框按某实例的 Tinv 变到运行时空间（图形显示与位置约束判定共用）
        auto fillResultBox = [&](Frame3DGraphicBox& box, const Eigen::Matrix4f& Tinv)
        {
            const Frame3DGraphicBox* tb = tbox;
            if (!tb)
                return;
            const double s[3] = { tb->getNumber("sizeX"), tb->getNumber("sizeY"), tb->getNumber("sizeZ") };
            const Eigen::Vector3f c(static_cast<float>(tb->getNumber("centerX")),
                                    static_cast<float>(tb->getNumber("centerY")),
                                    static_cast<float>(tb->getNumber("centerZ")));
            const Eigen::Vector3f cw = Tinv.block<3, 3>(0, 0) * c + Tinv.block<3, 1>(0, 3);
            const Eigen::AngleAxisf brx(static_cast<float>(tb->getNumber("rx") * kDeg2Rad), Eigen::Vector3f::UnitX());
            const Eigen::AngleAxisf bry(static_cast<float>(tb->getNumber("ry") * kDeg2Rad), Eigen::Vector3f::UnitY());
            const Eigen::AngleAxisf brz(static_cast<float>(tb->getNumber("rz") * kDeg2Rad), Eigen::Vector3f::UnitZ());
            const Eigen::Matrix3f Rb = (brz * bry * brx).toRotationMatrix();
            double brxDeg = 0, bryDeg = 0, brzDeg = 0;
            rotationToRpyDeg(Tinv.block<3, 3>(0, 0) * Rb, brxDeg, bryDeg, brzDeg);
            box.setNumber("centerX", static_cast<double>(cw.x()));
            box.setNumber("centerY", static_cast<double>(cw.y()));
            box.setNumber("centerZ", static_cast<double>(cw.z()));
            box.setNumber("sizeX", s[0]);
            box.setNumber("sizeY", s[1]);
            box.setNumber("sizeZ", s[2]);
            box.setNumber("rx", brxDeg);
            box.setNumber("ry", bryDeg);
            box.setNumber("rz", brzDeg);
        };

        // 接受判定：收敛 + Score + 角度区域 + 搜索区域位置约束 + 超时（note 带回拒绝原因）
        auto evaluateAccept = [&](Instance& r) -> bool
        {
            bool accepted = r.converged;
            std::string note;
            if (!accepted)
                note = "配准未收敛";
            if (accepted && r.score < m_acceptThreshold)
            {
                accepted = false;
                note = "Score 低于接受阈值";
            }
            if (accepted)
            {
                // 角度区域（弧度，与 VP API 一致）
                double ang[3] = { r.rxDeg * kDeg2Rad, r.ryDeg * kDeg2Rad, r.rzDeg * kDeg2Rad };
                if (m_zoneDecomp == EulerZYZMovingAxes)
                {
                    const double b = std::acos(std::clamp(static_cast<double>(r.Rpose(2, 2)), -1.0, 1.0));
                    const double a = std::atan2(static_cast<double>(r.Rpose(1, 2)), static_cast<double>(r.Rpose(0, 2)));
                    const double cc = std::atan2(static_cast<double>(r.Rpose(2, 1)), -static_cast<double>(r.Rpose(2, 0)));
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
                        if (!inSearchBox(sbox, r.poseX, r.poseY, r.poseZ))
                        {
                            accepted = false;
                            note = "结果原点在搜索区域外";
                        }
                    }
                    else if (m_locationMode == ConstraintBoundingBoxCorners)
                    {
                        Frame3DGraphicBox rbox;
                        fillResultBox(rbox, r.Tinv);
                        const std::vector<double> cs = rbox.corners();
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
            r.note = note;
            return accepted;
        };

        // ---- 5) 多实例（阶段 5 对齐 3D PatMax）----
        // 取最佳位姿 → 按模板包围球半径×1.2 剔除已匹配区 → 复用 FPFH 缓存重跑粗/精配准，
        // 直到 N / 未达 acceptThreshold / timeoutMs；位姿差去重，上限 kMaxInstances。
        // NumberToFind==1 只跑一轮且源点集与旧实现完全一致（输出键也不变，示例 09 不回归）。
        // 模板包围球（全量模型点）：剔除已匹配区与位姿去重都以它为尺度
        double mc[3] = { 0.0, 0.0, 0.0 };
        for (size_t i = 0; i < tgtFull->size(); ++i)
        {
            mc[0] += tgtFull->points[i].x;
            mc[1] += tgtFull->points[i].y;
            mc[2] += tgtFull->points[i].z;
        }
        for (int k = 0; k < 3; ++k)
            mc[k] /= static_cast<double>(tgtFull->size());
        double sphereR = 0.0;
        for (size_t i = 0; i < tgtFull->size(); ++i)
        {
            const double dx = static_cast<double>(tgtFull->points[i].x) - mc[0];
            const double dy = static_cast<double>(tgtFull->points[i].y) - mc[1];
            const double dz = static_cast<double>(tgtFull->points[i].z) - mc[2];
            sphereR = std::max(sphereR, std::sqrt(dx * dx + dy * dy + dz * dz));
        }
        if (!(sphereR > 0.0))
            sphereR = maxCorrDist;   // 退化模型（所有点重合）时用对应点距离兜底

        std::vector<char> keep(srcDS->size(), 1);
        std::vector<Instance> found;
        for (int iter = 0; iter < wantCount; ++iter)
        {
            if (iter > 0 && m_timeoutEnabled && m_timeoutMs > 0.0 && elapsedMs() > m_timeoutMs)
                break;

            // 当前未剔除的源点集 + 对应特征（第一轮 = 全量）
            PclXYZ::Ptr srcSub(new PclXYZ);
            pcl::PointCloud<pcl::FPFHSignature33>::Ptr featSub(new pcl::PointCloud<pcl::FPFHSignature33>);
            srcSub->reserve(srcDS->size());
            featSub->reserve(srcDS->size());
            for (size_t i = 0; i < srcDS->size(); ++i)
            {
                if (!keep[i])
                    continue;
                srcSub->push_back(srcDS->points[i]);
                featSub->push_back(srcFpfh->points[i]);
            }
            if (srcSub->size() < 10)
                break;

            Instance r;
            matchOne(srcSub, featSub, r);
            r.accepted = evaluateAccept(r);
            if (iter > 0)
            {
                // 后续实例必须达接受阈值（首个结果无论接受与否都要回报，与单实例时代一致）
                if (!r.accepted)
                    break;
                // 位姿几乎重合的视为同一实例（pose 原点位移 + 姿态角差）
                bool dup = false;
                for (const Instance& f : found)
                {
                    const double dx = r.poseX - f.poseX, dy = r.poseY - f.poseY, dz = r.poseZ - f.poseZ;
                    const Eigen::Matrix3f dR = f.Rpose.transpose() * r.Rpose;
                    const double cosA = std::clamp(static_cast<double>(dR.trace() - 1.0f) * 0.5, -1.0, 1.0);
                    const double dAng = std::acos(cosA) * kRad2Deg;
                    if (std::sqrt(dx * dx + dy * dy + dz * dz) < 0.5 * sphereR && dAng < 5.0)
                    {
                        dup = true;
                        break;
                    }
                }
                if (dup)
                    break;
            }
            found.push_back(r);
            if (static_cast<int>(found.size()) >= wantCount)
                break;

            // 剔除本轮已匹配区：模板包围球中心随 Tinv 落到运行时空间，半径放大 1.2 倍
            const Eigen::Matrix4f& Ti = r.Tinv;
            const double cxw = Ti(0, 0) * mc[0] + Ti(0, 1) * mc[1] + Ti(0, 2) * mc[2] + Ti(0, 3);
            const double cyw = Ti(1, 0) * mc[0] + Ti(1, 1) * mc[1] + Ti(1, 2) * mc[2] + Ti(1, 3);
            const double czw = Ti(2, 0) * mc[0] + Ti(2, 1) * mc[1] + Ti(2, 2) * mc[2] + Ti(2, 3);
            const double excludeR2 = (1.2 * sphereR) * (1.2 * sphereR);
            for (size_t i = 0; i < srcDS->size(); ++i)
            {
                if (!keep[i])
                    continue;
                const double dx = static_cast<double>(srcDS->points[i].x) - cxw;
                const double dy = static_cast<double>(srcDS->points[i].y) - cyw;
                const double dz = static_cast<double>(srcDS->points[i].z) - czw;
                if (dx * dx + dy * dy + dz * dz <= excludeR2)
                    keep[i] = 0;
            }
        }
        if (found.empty())
        {
            m_lastError = "配准未收敛（可减小 Granularity 或改用 RefineStartPose 重试）";
            return ToolResult::ToolError;
        }
        // 多实例按迭代顺序累积，后续实例的 score 可能高于首个 → 输出前按 score 降序排列（只在前者
        // 严格更小时交换，同分保持发现顺序），保证 ID/Score/... 与 Result1 都是最高分实例
        // （去重已在上面的循环里完成，排序不影响去重）。
        // 手写插入排序而不是 std::stable_sort：Instance 含 Eigen 固定尺寸成员，STL 排序内部会为
        // 元素建临时缓冲，MSVC 在 aligned_storage 扩展对齐上直接静态断言失败；N≤8 手写更快也更稳。
        for (size_t i = 1; i < found.size(); ++i)
            for (size_t j = i; j > 0 && found[j].score > found[j - 1].score; --j)
                std::swap(found[j], found[j - 1]);
        const Instance& best = found.front();

        // ---- 6) 结果图形（按最佳实例）：边界框 + 位姿轴 + 位姿标签 ----
        if (m_resultBox && tbox)
        {
            fillResultBox(*m_resultBox, best.Tinv);
            m_resultBox->visible = m_showBoundingBox;
            m_resultBox->readOnly = true;
        }

        // 位姿轴（红 X / 绿 Y / 蓝 Z）
        {
            const double boxDiag = std::sqrt((tbox ? tbox->getNumber("sizeX") : 0.1) * (tbox ? tbox->getNumber("sizeX") : 0.1)
                                           + (tbox ? tbox->getNumber("sizeY") : 0.1) * (tbox ? tbox->getNumber("sizeY") : 0.1)
                                           + (tbox ? tbox->getNumber("sizeZ") : 0.1) * (tbox ? tbox->getNumber("sizeZ") : 0.1));
            const double len = std::max(0.005, 0.3 * boxDiag);
            const Eigen::Vector3f p0(static_cast<float>(best.poseX), static_cast<float>(best.poseY), static_cast<float>(best.poseZ));
            for (int k = 0; k < 3; ++k)
            {
                const Eigen::Vector3f d = best.Rpose.col(k);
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
                m_poseLabel->setNumber("centerX", best.poseX);
                m_poseLabel->setNumber("centerY", best.poseY);
                m_poseLabel->setNumber("centerZ", best.poseZ);
                char buf[240];
                std::snprintf(buf, sizeof(buf), "ID 0  Score %.3f  (%.3f, %.3f, %.3f)  RPY (%.1f, %.1f, %.1f)",
                              best.score, best.poseX, best.poseY, best.poseZ, best.rxDeg, best.ryDeg, best.rzDeg);
                m_poseLabel->setString("text", buf);
                m_poseLabel->visible = true;
                m_poseLabel->readOnly = true;
            }
        }

        m_acceptNote = best.note;

        // ---- 7) 输出：ID/Score/... 始终为最佳实例；NumberToFind>1 时追加 Count 与 Result{i}.* ----
        // Output：匹配到的训练模型点集（对应 Result.GetVisionData()），位于运行时空间
        PclXYZ::Ptr outModelPcl(new PclXYZ);
        pcl::transformPointCloud(*tgtFull, *outModelPcl, best.Tinv);
        FPointCloudPtr matchedModel;
        if (m_saveTrainedVisionData)
            matchedModel = cloudutil::fromPcl(*outModelPcl);
        else
            matchedModel = std::make_shared<FPointCloud>();

        out["Output"] = matchedModel;
        out["Score"] = best.score;
        out["Coverage"] = best.coverage;
        out["Clutter"] = best.clutter;
        out["ID"] = 0;
        out["PoseX"] = best.poseX;
        out["PoseY"] = best.poseY;
        out["PoseZ"] = best.poseZ;
        out["Rx"] = best.rxDeg;
        out["Ry"] = best.ryDeg;
        out["Rz"] = best.rzDeg;
        out["Accepted"] = best.accepted;

        if (multiInstance)
        {
            out["Count"] = static_cast<int>(found.size());
            for (size_t i = 0; i < found.size(); ++i)
            {
                const Instance& r = found[i];
                const std::string p = "Result" + std::to_string(i + 1) + ".";
                out[p + "ID"] = static_cast<int>(i);   // ID 从 0 起递增，唯一
                out[p + "Score"] = r.score;
                out[p + "Coverage"] = r.coverage;
                out[p + "Clutter"] = r.clutter;
                out[p + "PoseX"] = r.poseX;
                out[p + "PoseY"] = r.poseY;
                out[p + "PoseZ"] = r.poseZ;
                out[p + "Rx"] = r.rxDeg;
                out[p + "Ry"] = r.ryDeg;
                out[p + "Rz"] = r.rzDeg;
            }
        }

        // TrainImage = 本次训练实际使用的点云（裁剪前的 trainSrc，不是 TrainRegion 内的模型点集）
        out["TrainImage"] = FPointCloudPtr(trainSrc);
        // TrainRegion：记录本次训练区域，键名与参数键保持一致（重放时可原样喂回 LoadParamsFromJson）；
        // 整图训练（shape==1）时省略 trainBox 键
        {
            FJsonObject tro;
            tro["trainRegionShape"] = m_trainRegionShape;
            if (m_trainRegionShape != TrainRegionWholeImage && tbox)
                tro["trainBox"] = FString::fromStdString(tbox->toJson());
            out["TrainRegion"] = FJsonDocument(tro).toJson(FJsonDocument::Compact).toStdString();
        }

        m_hasResult = true;
        if (!best.converged)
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
