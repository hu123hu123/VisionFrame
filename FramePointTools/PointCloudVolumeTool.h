#pragma once
#include "PointCloudToolBase.h"
#include "Frame3DGraphic.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

// 体积计算（对齐 VisionPro 9.5 Cog3DRangeImageVolumeCalculatorTool）
//
// 输入：InputImage(RangeImage，必填，深度图→点云)、InputCloud(PointCloud，可选，与 InputImage 互斥，只能连一路，
//       只连它时直接按点云算——不投影/不栅格/不猜尺度)、ColorImage(Image，可选，默认隐藏，仅校验同宽高)、
//       BasePlane(Plane，必填——VP 的 BasePlane: Cog3DPlane，通常来自平面估计器)
// 输出（对齐 Result）：Output(PointCloud，按高度着色的"已用点"预览，点云等效于 LastRun 诊断图)；
//   Volume(Double，m³)、NumRegionBoundingBoxPixels/NumCarePixels/NumVisibleCarePixels/UsedPixels
//   (Int，PixelCounts)；Result(String，JSON：上面除 Output 外的全部结果键，默认隐藏，追加在输出末尾)。
// 参数（对齐 Cog3DRangeImageVolumeCalculator）：
//   RegionShape{WholeImage=0,RectangleAffine=1}（CogRectangleAffine→XY Rect 图形）、
//   RegionMode{PixelAlignedBoundingBox=0,PixelAlignedBoundingBoxAdjustMask=1}（点云无掩膜，仅保存）、
//   PlaneSide{IncreasingPlaneNormal=1,DecreasingPlaneNormal=2}（默认 IncreasingPlaneNormal）、
//   MinimumHeightThreshold（默认 0）、ComputePixelCountsDiagImage（默认 true，仅保存）。
// 说明：点云没有 range image 像素网格，体积按"每点对应一个像素"积分：
//   像素面积 = estimateSpacing²，Volume = Σ(基准面选定侧高度 ≥ MinimumHeightThreshold 的点高度 × 像素面积)。
//   InputImageMask/InputImageMaskOffsetX/Y 仅保存（未支持）。
class PointCloudVolumeTool : public PointCloudToolBase
{
public:
    enum PlaneSide { IncreasingPlaneNormal = 1, DecreasingPlaneNormal = 2 };
    enum RegionShape { WholeImage = 0, RectangleAffine = 1 };
    enum RegionMode { PixelAlignedBoundingBox = 0, PixelAlignedBoundingBoxAdjustMask = 1 };

    PointCloudVolumeTool();
    ~PointCloudVolumeTool() override;

    std::string ToolName() override { return "PointCloudVolumeTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    int planeSide() const { return m_planeSide; }              void setPlaneSide(int v) { m_planeSide = v; }
    double minimumHeightThreshold() const { return m_minHeight; }
    void setMinimumHeightThreshold(double v) { m_minHeight = v; }
    bool computePixelCountsDiagImage() const { return m_computeDiag; }
    void setComputePixelCountsDiagImage(bool v) { m_computeDiag = v; }

    // ---- 区域 ----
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
    const std::string& inputImageMask() const { return m_imageMask; }
    void setInputImageMask(const std::string& v) { m_imageMask = v; }
    int inputImageMaskOffsetX() const { return m_imageMaskOffsetX; }
    void setInputImageMaskOffsetX(int v) { m_imageMaskOffsetX = v; }
    int inputImageMaskOffsetY() const { return m_imageMaskOffsetY; }
    void setInputImageMaskOffsetY(int v) { m_imageMaskOffsetY = v; }

    // 编辑图形：区域矩形（仅 RegionShape=RectangleAffine）
    int get3DGraphicCount() const override { return m_regionShape == RectangleAffine ? 1 : 0; }
    Frame3DGraphicBase* get3DGraphicBase(int index) const override
    {
        return (m_regionShape == RectangleAffine && index == 0) ? m_regionRect.get() : nullptr;
    }
    void set3DGraphicBase(int index, Frame3DGraphicBase* g) override
    {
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
        if (index == 0)
            m_regionShape = WholeImage;
    }

private:
    int    m_planeSide{ IncreasingPlaneNormal };
    double m_minHeight{ 0.0 };
    bool   m_computeDiag{ true };
    int    m_regionShape{ WholeImage };
    int    m_regionMode{ PixelAlignedBoundingBoxAdjustMask };
    std::string m_imageMask;
    int    m_imageMaskOffsetX{ 0 };
    int    m_imageMaskOffsetY{ 0 };
    std::unique_ptr<Frame3DGraphicRect> m_regionRect;
};
