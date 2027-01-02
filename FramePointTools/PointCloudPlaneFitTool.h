#pragma once
#include "PointCloudToolBase.h"
#include "Frame3DGraphic.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

// 3D 平面估计（对齐 VisionPro 9.5 Cog3DRangeImagePlaneEstimatorTool）
//
// 输入：InputImage(RangeImage，必填，深度图→点云)；InputCloud(PointCloud，可选，与 InputImage 互斥，只能连一路，
//       只连它时直接按点云算——不投影/不栅格/不猜尺度)；ColorImage(Image，可选，默认隐藏，仅校验同宽高)
// 输出（对齐 Result）：Plane(Plane，含法向/偏移/Tilt/Rotation)、ResidualsRMS(Double)、
//   NumberOfPointsUsedInEstimation(Int)；Plane 的成员展开成终端：NormalX/NormalY/NormalZ/
//   PlaneOffset/Tilt(rad)/Rotation(rad)（默认隐藏，可按需在终端页显示）。
// 参数（对齐 Cog3DRangeImagePlaneEstimator / Cog3DRobustFitParameters）：
//   FitMethod{Points=0,Area=1}（默认 Area：区域=整个图像时对全部输入点拟合）；
//   采样（Points）：NumPoints 采样点列表（AddPoint/DeletePoint/SetPoint/GetPoint/SetPointX/Y/GetPointX/Y，
//     坐标为 XY 平面 2D 位置，至少 3 点）、ZLookupMethod{SinglePixel=0,NeighborhoodMedian=1,Neighborhood=2}、
//     NeighborhoodSizeXInPixels/YInPixels（默认 3）；
//   区域（Area）：RegionShape{WholeImage=0,RectangleAffine=1}（CogRectangleAffine 映射到 XY 平面
//     Rect 图形：中心 XY、边长、绕 Z 旋转角）、RegionMode；
//   拟合：PlaneDirection{PositivePixelSpaceZ=0,NegativePixelSpaceZ=1}、
//     RobustFitTechnique{AllPoints=0,AdaptiveRANSAC=1}、DistanceThreshold（m）、Assurance（0~1）、
//     WorstCaseProportionOutliers（为 0 时与 VP 一致强制按 AllPoints 拟合）、WorstCaseProportionOutliersMode、
//     ResidualsRMSThreshold、Timeout(ms)/TimeoutEnabled；
//   点云无 range image 掩膜：InputImageMask/InputImageMaskOffsetX/Y 仅保存参数（标注未支持）。
//
// 图形：FitMethod=Points 时每个采样点一个 Marker（可拖拽，Z 在运行后回填为查得高度）；
//       FitMethod=Area 且 RegionShape=RectangleAffine 时 1 个 Rect（X/Y 拖动、角点缩放、绕 Z 旋转）；
//       只读结果图形：拟合平面 Plane + 结果标签 Label。
// 点云映射说明：
//   - Points：每个采样点按 ZLookupMethod 从点云查 Z：
//       SinglePixel=取 XY 最近点 Z（最近距离超过 1.5 像素间距视为缺失，不参与拟合）；
//       NeighborhoodMedian=取 NxM 像素邻域内点 Z 的中值，每点生成 1 个 3D 点；
//       Neighborhood=取 NxM 像素邻域内全部点（各以其自身 XYZ 参与拟合，对应 VP 用邻域全部像素高度）。
//   - Area：取落入 XY 区域矩形（WholeImage=全部）的点直接拟合。
//   - AdaptiveRANSAC：RANSAC 选内点 -> 内点最小二乘重拟合两次；迭代次数按 Assurance 与
//     WorstCaseProportionOutliers 估算（上限 20000），并受 Timeout 约束。
class PointCloudPlaneFitTool : public PointCloudToolBase
{
public:
    enum FitMethod { FitPoints = 0, FitArea = 1 };
    enum ZLookupMethod { SinglePixel = 0, NeighborhoodMedian = 1, Neighborhood = 2 };
    enum PlaneDirection { PositivePixelSpaceZ = 0, NegativePixelSpaceZ = 1 };
    enum RobustFitTechnique { AllPoints = 0, AdaptiveRANSAC = 1 };
    enum OutliersMode { Standard = 0, Legacy = 1 };
    enum RegionShape { WholeImage = 0, RectangleAffine = 1 };
    enum RegionMode { PixelAlignedBoundingBox = 0, PixelAlignedBoundingBoxAdjustMask = 1 };

    PointCloudPlaneFitTool();
    ~PointCloudPlaneFitTool() override;

    std::string ToolName() override { return "PointCloudPlaneFitTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    // ---- 采样 / 拟合参数 ----
    int fitMethod() const { return m_fitMethod; }              void setFitMethod(int v) { m_fitMethod = v; }
    int zLookupMethod() const { return m_zLookup; }            void setZLookupMethod(int v) { m_zLookup = v; }
    int neighborhoodSizeX() const { return m_nbX; }            void setNeighborhoodSizeX(int v) { m_nbX = v; }
    int neighborhoodSizeY() const { return m_nbY; }            void setNeighborhoodSizeY(int v) { m_nbY = v; }
    int planeDirection() const { return m_planeDirection; }    void setPlaneDirection(int v) { m_planeDirection = v; }
    int robustFitTechnique() const { return m_robustTechnique; }
    void setRobustFitTechnique(int v) { m_robustTechnique = v; }
    double distanceThreshold() const { return m_distanceThreshold; }
    void setDistanceThreshold(double v) { m_distanceThreshold = v; }
    double assurance() const { return m_assurance; }          void setAssurance(double v) { m_assurance = v; }
    double worstCaseProportionOutliers() const { return m_worstCaseOutliers; }
    void setWorstCaseProportionOutliers(double v) { m_worstCaseOutliers = v; }
    int worstCaseProportionOutliersMode() const { return m_worstCaseOutliersMode; }
    void setWorstCaseProportionOutliersMode(int v) { m_worstCaseOutliersMode = v; }
    double residualsRMSThreshold() const { return m_residualsThreshold; }
    void setResidualsRMSThreshold(double v) { m_residualsThreshold = v; }
    double timeout() const { return m_timeout; }              void setTimeout(double v) { m_timeout = v; }
    bool timeoutEnabled() const { return m_timeoutEnabled; }  void setTimeoutEnabled(bool v) { m_timeoutEnabled = v; }
    const std::string& inputImageMask() const { return m_imageMask; }
    void setInputImageMask(const std::string& v) { m_imageMask = v; }
    int inputImageMaskOffsetX() const { return m_imageMaskOffsetX; }
    void setInputImageMaskOffsetX(int v) { m_imageMaskOffsetX = v; }
    int inputImageMaskOffsetY() const { return m_imageMaskOffsetY; }
    void setInputImageMaskOffsetY(int v) { m_imageMaskOffsetY = v; }

    // ---- 区域（Area 模式）----
    int regionShape() const { return m_regionShape; }        void setRegionShape(int v) { m_regionShape = v; }
    int regionMode() const { return m_regionMode; }          void setRegionMode(int v) { m_regionMode = v; }
    double regionCenterX() const { return m_regionRect->getNumber("centerX"); }
    void setRegionCenterX(double v) { m_regionRect->setNumber("centerX", v); }
    double regionCenterY() const { return m_regionRect->getNumber("centerY"); }
    void setRegionCenterY(double v) { m_regionRect->setNumber("centerY", v); }
    double regionSideX() const { return m_regionRect->getNumber("sideXLength"); }
    void setRegionSideX(double v) { m_regionRect->setNumber("sideXLength", std::max(1e-6, v)); }
    double regionSideY() const { return m_regionRect->getNumber("sideYLength"); }
    void setRegionSideY(double v) { m_regionRect->setNumber("sideYLength", std::max(1e-6, v)); }
    // 区域旋转角：API 用弧度（对齐 CogRectangleAffine.Rotation），图形内部按度保存
    double regionRotation() const { return m_regionRect->getNumber("rotation") * 3.14159265358979323846 / 180.0; }
    void setRegionRotation(double rad) { m_regionRect->setNumber("rotation", rad * 180.0 / 3.14159265358979323846); }
    double regionRotationDeg() const { return m_regionRect->getNumber("rotation"); }
    void setRegionRotationDeg(double deg) { m_regionRect->setNumber("rotation", deg); }
    void setRegionRect(double cx, double cy, double sx, double sy, double rotDeg)
    {
        m_regionRect->setNumber("centerX", cx);
        m_regionRect->setNumber("centerY", cy);
        m_regionRect->setNumber("sideXLength", std::max(1e-6, sx));
        m_regionRect->setNumber("sideYLength", std::max(1e-6, sy));
        m_regionRect->setNumber("rotation", rotDeg);
    }

    // ---- 采样点列表（Points 模式；坐标为 XY 平面位置，单位 m）----
    int numPoints() const { return static_cast<int>(m_points.size()); }
    void addPoint(double x, double y)
    {
        auto m = std::make_unique<Frame3DGraphicMarker>();
        m->setNumber("centerX", x);
        m->setNumber("centerY", y);
        m->setNumber("centerZ", 0.0);
        m->color = 0xFFCC3333;
        m_points.push_back(std::move(m));
    }
    void deletePoint(int index)
    {
        if (index >= 0 && index < static_cast<int>(m_points.size()))
            m_points.erase(m_points.begin() + index);
    }
    void clearPoints() { m_points.clear(); }
    void setPoint(int index, double x, double y)
    {
        if (index < 0 || index >= static_cast<int>(m_points.size()))
            return;
        m_points[static_cast<size_t>(index)]->setNumber("centerX", x);
        m_points[static_cast<size_t>(index)]->setNumber("centerY", y);
    }
    bool getPoint(int index, double* x, double* y) const
    {
        if (index < 0 || index >= static_cast<int>(m_points.size()))
            return false;
        if (x) *x = m_points[static_cast<size_t>(index)]->getNumber("centerX");
        if (y) *y = m_points[static_cast<size_t>(index)]->getNumber("centerY");
        return true;
    }
    double getPointX(int index) const
    {
        return (index >= 0 && index < static_cast<int>(m_points.size()))
                 ? m_points[static_cast<size_t>(index)]->getNumber("centerX") : 0.0;
    }
    double getPointY(int index) const
    {
        return (index >= 0 && index < static_cast<int>(m_points.size()))
                 ? m_points[static_cast<size_t>(index)]->getNumber("centerY") : 0.0;
    }
    void setPointX(int index, double x) { if (index >= 0 && index < static_cast<int>(m_points.size())) m_points[static_cast<size_t>(index)]->setNumber("centerX", x); }
    void setPointY(int index, double y) { if (index >= 0 && index < static_cast<int>(m_points.size())) m_points[static_cast<size_t>(index)]->setNumber("centerY", y); }

    // ---- 图形契约 ----
    // 编辑图形：Points 模式 = 采样点 Marker（每个采样点 1 个）；Area 模式 = 区域 Rect（仅 RectangleAffine）
    int get3DGraphicCount() const override
    {
        if (m_fitMethod == FitPoints)
            return static_cast<int>(m_points.size());
        return m_regionShape == RectangleAffine ? 1 : 0;
    }
    Frame3DGraphicBase* get3DGraphicBase(int index) const override
    {
        if (m_fitMethod == FitPoints)
            return (index >= 0 && index < static_cast<int>(m_points.size()))
                     ? m_points[static_cast<size_t>(index)].get() : nullptr;
        if (m_regionShape == RectangleAffine && index == 0)
            return m_regionRect.get();
        return nullptr;
    }
    void set3DGraphicBase(int index, Frame3DGraphicBase* g) override
    {
        if (m_fitMethod == FitPoints)
        {
            if (g && g->typeName() == "Marker")
            {
                if (index >= 0 && index < static_cast<int>(m_points.size()))
                {
                    m_points[static_cast<size_t>(index)].reset(static_cast<Frame3DGraphicMarker*>(g));
                }
                else
                {
                    m_points.emplace_back(static_cast<Frame3DGraphicMarker*>(g));
                }
            }
            else if (!g && index >= 0 && index < static_cast<int>(m_points.size()))
            {
                m_points.erase(m_points.begin() + index);
            }
            else if (g)
            {
                delete g;
            }
            return;
        }
        if (g)
        {
            if (g->typeName() == "Rect")
            {
                m_regionRect.reset(static_cast<Frame3DGraphicRect*>(g));
                m_regionShape = RectangleAffine;
            }
            else
            {
                delete g;
            }
            return;
        }
        // Area + Rect：删除区域矩形 = 改为整个图像
        if (index == 0)
            m_regionShape = WholeImage;
    }
    // 只读结果图形：0=拟合平面 Plane，1=结果标签 Label（上次执行成功后预览）
    int get3DResultGraphicCount() const override { return m_hasResult ? 2 : 0; }
    Frame3DGraphicBase* get3DResultGraphicBase(int index) const override
    {
        if (!m_hasResult)
            return nullptr;
        if (index == 0)
            return m_resPlane.get();
        if (index == 1)
            return m_resLabel.get();
        return nullptr;
    }

private:
    int    m_fitMethod{ FitArea };
    int    m_zLookup{ Neighborhood };
    int    m_nbX{ 3 };
    int    m_nbY{ 3 };
    int    m_planeDirection{ PositivePixelSpaceZ };
    int    m_robustTechnique{ AllPoints };
    double m_distanceThreshold{ 0.001 };   // 内点距离阈值（m）
    double m_assurance{ 1.0 };             // 0~1
    double m_worstCaseOutliers{ 0.0 };     // 0 = 强制 AllPoints（与 VP 一致）
    int    m_worstCaseOutliersMode{ Standard };
    double m_residualsThreshold{ 1e300 };  // 默认 HUGE_VAL：不限制
    double m_timeout{ 60000.0 };           // ms
    bool   m_timeoutEnabled{ false };
    int    m_regionShape{ WholeImage };
    int    m_regionMode{ PixelAlignedBoundingBoxAdjustMask };
    std::string m_imageMask;               // 仅保存（点云无 range image 掩膜）
    int    m_imageMaskOffsetX{ 0 };
    int    m_imageMaskOffsetY{ 0 };

    std::unique_ptr<Frame3DGraphicRect>   m_regionRect;
    std::vector<std::unique_ptr<Frame3DGraphicMarker>> m_points;
    std::unique_ptr<Frame3DGraphicPlane>  m_resPlane;
    std::unique_ptr<Frame3DGraphicLabel>  m_resLabel;
    bool   m_hasResult{ false };
};
