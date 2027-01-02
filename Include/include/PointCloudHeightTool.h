#pragma once
#include "PointCloudToolBase.h"
#include "Frame3DGraphic.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

// 高度计算（对齐 VisionPro 9.5 Cog3DRangeImageHeightCalculatorTool）
//
// 输入：InputImage(RangeImage，必填，深度图→点云)、InputCloud(PointCloud，可选，与 InputImage 互斥，只能连一路，
//       只连它时直接按点云算——不投影/不栅格/不猜尺度)、ColorImage(Image，可选，默认隐藏，仅校验同宽高)、
//       BasePlane(Plane，必填——VP 的 BasePlane: Cog3DPlane，典型来自平面估计器 Result.Plane)
// 输出（对齐 Result）：
//   Output(PointCloud，按高度着色的"已用点"预览，点云等效于 LastRun 诊断图)；
//   Minimum/Maximum/Mean/Median/LowTail/HighTail/MeanPlusStdDevMult/StdDevMult(Double)；
//   Histogram(String，JSON 数组；IncludeHistogramInResult=false 时为空串)、
//   HistogramHeightFromBinOffset/HistogramHeightFromBinScale(Double，binHeight = index*Scale+Offset)；
//   NumRegionBoundingBoxPixels/NumCarePixels/NumVisibleCarePixels/UsedPixels(Int，PixelCounts)；
//   Result(String，JSON：上面除 Output 外的全部结果键，默认隐藏，追加在输出末尾)。
// 参数（对齐 Cog3DRangeImageHeightCalculator）：
//   RegionShape{WholeImage=0,RectangleAffine=1}（CogRectangleAffine→XY Rect 图形）、
//   RegionMode{PixelAlignedBoundingBox=0,PixelAlignedBoundingBoxAdjustMask=1}（点云无掩膜，仅保存）、
//   PlaneSide{IncreasingPlaneNormal=1,DecreasingPlaneNormal=2}（默认 IncreasingPlaneNormal）、
//   HeightRangeFilterEnabled（默认 false）、Low（默认 10）、High（默认 100）、
//   HeightRangeFilterMode{IncludeValuesInRange=0,ExcludeValuesInRange=1}（默认 Include）、
//   LowTailFrac/HighTailFrac（默认 0.01）、StdDevMult（默认 0）、
//   IncludeHistogramInResult（默认 true）、ComputePixelCountsDiagImage（默认 true，仅保存）。
// 说明：点云没有 range image 像素网格——像素计数按点云 XY 间距估算的栅格近似；
//   InputImageMask/InputImageMaskOffsetX/Y 仅保存（未支持）。
class PointCloudHeightTool : public PointCloudToolBase
{
public:
    enum PlaneSide { IncreasingPlaneNormal = 1, DecreasingPlaneNormal = 2 };
    enum HeightRangeFilterMode { IncludeValuesInRange = 0, ExcludeValuesInRange = 1 };
    enum RegionShape { WholeImage = 0, RectangleAffine = 1 };
    enum RegionMode { PixelAlignedBoundingBox = 0, PixelAlignedBoundingBoxAdjustMask = 1 };

    PointCloudHeightTool();
    ~PointCloudHeightTool() override;

    std::string ToolName() override { return "PointCloudHeightTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    int planeSide() const { return m_planeSide; }             void setPlaneSide(int v) { m_planeSide = v; }
    bool heightRangeFilterEnabled() const { return m_filterEnabled; }
    void setHeightRangeFilterEnabled(bool v) { m_filterEnabled = v; }
    double heightRangeFilterLow() const { return m_filterLow; }   void setHeightRangeFilterLow(double v) { m_filterLow = v; }
    double heightRangeFilterHigh() const { return m_filterHigh; } void setHeightRangeFilterHigh(double v) { m_filterHigh = v; }
    int heightRangeFilterMode() const { return m_filterMode; }    void setHeightRangeFilterMode(int v) { m_filterMode = v; }
    double lowTailFrac() const { return m_lowTailFrac; }      void setLowTailFrac(double v) { m_lowTailFrac = v; }
    double highTailFrac() const { return m_highTailFrac; }    void setHighTailFrac(double v) { m_highTailFrac = v; }
    double stdDevMult() const { return m_stdDevMult; }        void setStdDevMult(double v) { m_stdDevMult = v; }
    bool includeHistogramInResult() const { return m_includeHistogram; }
    void setIncludeHistogramInResult(bool v) { m_includeHistogram = v; }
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

    // 编辑图形：区域矩形（仅 RegionShape=RectangleAffine）；只读结果图形无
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
    bool   m_filterEnabled{ false };
    double m_filterLow{ 10.0 };
    double m_filterHigh{ 100.0 };
    int    m_filterMode{ IncludeValuesInRange };
    double m_lowTailFrac{ 0.01 };
    double m_highTailFrac{ 0.01 };
    double m_stdDevMult{ 0.0 };
    bool   m_includeHistogram{ true };
    bool   m_computeDiag{ true };
    int    m_regionShape{ WholeImage };
    int    m_regionMode{ PixelAlignedBoundingBoxAdjustMask };
    std::string m_imageMask;
    int    m_imageMaskOffsetX{ 0 };
    int    m_imageMaskOffsetY{ 0 };
    std::unique_ptr<Frame3DGraphicRect> m_regionRect;
};
