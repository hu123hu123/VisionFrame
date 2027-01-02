#pragma once
#include "PointCloudToolBase.h"
#include "Frame3DGraphic.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

// 3D 截面分析（对齐 VisionPro 9.5 Cog3DRangeImageCrossSectionTool）
//
// VP 的截面由 2D 仿射矩形区域（RunParams.ProfileParams.Region，CogRectangleAffine）定义：
// 沿矩形 X 轴切割、按图像像素网格采样高度得到 Profile 轮廓（Cog3DRangeImageCrossSectionProfile），
// 再做夹具（ProfileSpace）变换，并按顺序执行 Operators 得到各项测量/特征。
//
// 点云映射：
//   - 输入：InputImage(RangeImage，必填，深度图→点云)、InputCloud(PointCloud，可选，与 InputImage 互斥，只能连一路，
//     只连它时直接按点云算——不投影/不栅格/不猜尺度)、ColorImage(Image，可选，默认隐藏，仅校验同宽高)；
//   - 区域 Region 映射为 XY 平面 Rect 图形（中心 X/Y、局部边长 sideX=切割长度、sideY=投影带宽、
//     绕 Z 旋转 rotation(弧度)），位于「竖直切割平面 × 矩形范围」内的点构成截面点云 Output；
//     沿切割方向 U 按点云间距分箱，每箱取 Z 均值得到 OutputProfile 轮廓（点云形式：X=沿切割位置, Y=高度）。
//   - ProfileDefaultSpaceName 默认 "Profile2D"（仅名称，点云轮廓高度=世界 Z）。
//   - InputProfile / UseInputProfile：可选输入终端 InputProfile（点云，X=轮廓位置, Y=轮廓高度），
//     为 true 时直接使用其作为轮廓来源。
//   - 夹具：ProfileSpaceSelection{Default=0,Existing=1,New=2}；New 时新空间相对默认空间平移
//     (ProfileSpaceOffsetX/Y) 并旋转 ProfileSpaceRotationDeg，算子结果在选定空间中报告。
//   - 运算符：15 种 VP 算子（Add/Delete/Move 顺序执行，多输入算子按 Name 引用上游算子）；
//     输出终端动态生成：<算子名>(Double 主结果)、<算子名>.Y(Double 次结果，点算子为 Y / 线段为角度 /
//     圆为 RMS)、<算子名>.Status(Int，状态枚举)；另有 Output(截面点云)、OutputProfile(轮廓点云)、
//     CuttingPlane(Plane，过区域中心线且平行于世界 Z 轴的竖直平面)。
//   - 公差：每个算子两组公差（主结果 / 次结果），Enabled 时若结果不在 [Min, Max] 则状态 FailedTolerance。
//     角度内部用弧度（与 VP 一致）。
//   - 未实现/近似：ExtractCornerV2 为峰谷/角度近似实现；AreaLineSegments 未实现最大填充长度
//     (MaxFillLength 仅保存)；算子级多区域仅支持单个区域（CogRectangleAffine）。
class PointCloudSectionTool : public PointCloudToolBase
{
public:
    enum ProfileSpaceSelection { ProfileSpaceDefault = 0, ProfileSpaceExisting = 1, ProfileSpaceNew = 2 };
    enum ProfileRegionShape { RegionRectangleAffine = 0, RegionWholeImage = 1 };
    enum OperatorType
    {
        OpExtractPoint = 0,
        OpExtractLineSegment = 1,
        OpExtractCornerV2 = 2,
        OpExtractCircleFit = 3,
        OpDistancePointPoint = 4,
        OpDistancePointLine = 5,
        OpAngleLineLine = 6,
        OpAreaLineSegments = 7,
        OpIntersectLineLine = 8,
        OpPointLineSegment = 9,
        OpLineSegmentPointPoint = 10,
        OpMidpointPointPoint = 11,
        OpNearestPoint = 12,
        OpPointCircle = 13,
        OpPointAreaResult = 14
    };
    enum OperatorOutputType
    {
        OutputPoint = 1, OutputLineSegment = 2, OutputAngle = 8, OutputValue = 16,
        OutputAreaResult = 32, OutputCircle = 64
    };
    enum OperatorStatus
    {
        StatusNotRun = 0,
        StatusPassed = 1,
        StatusFailedTolerance = 2,
        StatusFeatureNotComputed = 4,
        StatusFeatureNotExtracted = 5,
        StatusFailedToMeasure = 6,
        StatusInputFeatureMissing = 7
    };
    enum PointType
    {
        PointTop = 0, PointBottom = 1, PointLeft = 2, PointRight = 3, PointMean = 4,
        PointTopLeft = 5, PointTopRight = 6, PointBottomLeft = 7, PointBottomRight = 8
    };
    enum CornerType { CornerPeak = 0, CornerValley = 1, CornerTop = 2, CornerLeft = 3, CornerRight = 4 };
    enum DistanceType { DistanceEuclidean = 0, DistanceX = 1, DistanceY = 2 };
    enum NearestType { NearestToLine = 0, NearestToLineSegment = 1 };
    enum LineSegmentPoint { LinePointStart = 0, LinePointEnd = 1, LinePointMiddle = 2 };
    enum AreaPointType
    {
        AreaPointLeft = 0, AreaPointRight = 1, AreaPointFarthestAbove = 2,
        AreaPointClosestAbove = 3, AreaPointFarthestBelow = 4, AreaPointClosestBelow = 5
    };
    enum ExtractPointDirectionMode { DirectionPredefinedList = 0, DirectionFromAngle = 1, DirectionFromLineSegment = 2 };
    enum AreaSide { AreaAboveReference = 0, AreaBelowReference = 1, AreaAboveAndBelow = 2 };

    struct Tolerance
    {
        bool   enabled{ false };
        double min{ 0.0 };
        double max{ 0.0 };
    };

    struct Operator
    {
        int         type{ OpExtractPoint };
        std::string name;
        // 算子在轮廓选定空间中的区域（profile 坐标：X=沿切割位置, Y=高度；sideX/Y<=0 表示整个轮廓）
        double      regionCenterX{ 0.0 };
        double      regionCenterY{ 0.0 };
        double      regionSideX{ 0.0 };
        double      regionSideY{ 0.0 };
        double      regionRotationDeg{ 0.0 };
        std::string input1;   // 上游算子名（Point1 / LineSegment / Point / Point1）
        std::string input2;   // 上游算子名（Point2 / LineSegment2 / LineSegment）
        // ExtractPoint / PointAreaResult
        int         pointType{ PointTop };
        int         directionMode{ DirectionPredefinedList };
        double      directionAngle{ 0.0 };        // 弧度
        int         lineSegmentDirection{ 0 };    // 0=AroundLineSegment 1=OppositeOfLineSegment 2=PerpendicularLeft 3=PerpendicularRight
        // ExtractCornerV2
        int         cornerType{ CornerPeak };
        double      lineFitLength{ 0.0 };
        double      lineFitSpacing{ 0.0 };
        double      minCornerAngle{ 0.0 };        // 度
        double      maxCornerAngle{ 180.0 };      // 度
        int         cornerIndex{ 0 };
        int         sortType{ 0 };                // 0=Sharpeness 1=LeftToRight 2=RightToLeft
        double      maxGapToFill{ 0.0005 };
        bool        stopLineFitAtGap{ false };
        // Distance / Nearest / Angle / Area
        int         distanceType{ DistanceEuclidean };
        int         nearestType{ NearestToLine };
        int         lineSegmentPoint{ LinePointStart };
        bool        supplementaryAngle{ false };
        std::string lineSegmentNames;             // AreaLineSegments：逗号分隔的上游线段算子名
        int         areaReference{ 0 };           // 0=最高线段包络 1=最低线段包络
        int         areaSide{ AreaAboveReference };
        double      areaHeightThreshold{ 0.0 };
        double      areaMaxFillLength{ 0.0 };     // 仅保存
        // 公差：0=主结果，1=次结果（点算子的 Y / 圆的 RMS）
        Tolerance   tol[2];
        bool        combineGraphicsEnabled{ true };
        bool        inputGraphicsEnabled{ false };
        bool        outputGraphicsEnabled{ true };
    };

    struct OpPoint { bool valid{ false }; double x{ 0.0 }; double y{ 0.0 }; };
    struct OpLine
    {
        bool valid{ false };
        double x1{ 0.0 }, y1{ 0.0 }, x2{ 0.0 }, y2{ 0.0 };
        double angle{ 0.0 };   // 弧度
        double rmse{ 0.0 };
    };
    struct OpCircle { bool valid{ false }; double cx{ 0.0 }; double cy{ 0.0 }; double r{ 0.0 }; double rms{ 0.0 }; };
    struct OpArea
    {
        bool valid{ false };
        double area{ 0.0 };
        OpPoint left, right, farthestAbove, closestAbove, farthestBelow, closestBelow;
    };
    struct OpResult
    {
        int      status{ StatusNotRun };
        OpPoint  point;
        OpLine   line;
        OpCircle circle;
        OpArea   area;
        double   value{ 0.0 };    // 数值型结果（Distance*/Angle* 的主结果）
        double   value2{ 0.0 };
    };

    PointCloudSectionTool();
    ~PointCloudSectionTool() override;

    std::string ToolName() override { return "PointCloudSectionTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    // ---- 轮廓区域（ProfileParams.Region，映射到 XY 平面 Rect 图形）----
    int profileRegionShape() const { return m_profileRegionShape; }
    void setProfileRegionShape(int v) { m_profileRegionShape = v; }
    double profileCenterX() const { return m_regionRect->getNumber("centerX"); }
    void setProfileCenterX(double v) { m_regionRect->setNumber("centerX", v); }
    double profileCenterY() const { return m_regionRect->getNumber("centerY"); }
    void setProfileCenterY(double v) { m_regionRect->setNumber("centerY", v); }
    double profileSideX() const { return m_regionRect->getNumber("sideXLength"); }
    void setProfileSideX(double v) { m_regionRect->setNumber("sideXLength", std::max(1e-6, v)); }
    double profileSideY() const { return m_regionRect->getNumber("sideYLength"); }
    void setProfileSideY(double v) { m_regionRect->setNumber("sideYLength", std::max(1e-6, v)); }
    double profileRotation() const { return m_regionRect->getNumber("rotation") * 3.14159265358979323846 / 180.0; }
    void setProfileRotation(double rad) { m_regionRect->setNumber("rotation", rad * 180.0 / 3.14159265358979323846); }
    double profileRotationDeg() const { return m_regionRect->getNumber("rotation"); }
    void setProfileRotationDeg(double deg) { m_regionRect->setNumber("rotation", deg); }
    void setProfileRect(double cx, double cy, double sx, double sy, double rotDeg)
    {
        m_regionRect->setNumber("centerX", cx);
        m_regionRect->setNumber("centerY", cy);
        m_regionRect->setNumber("sideXLength", std::max(1e-6, sx));
        m_regionRect->setNumber("sideYLength", std::max(1e-6, sy));
        m_regionRect->setNumber("rotation", rotDeg);
    }
    const std::string& profileDefaultSpaceName() const { return m_profileDefaultSpace; }
    void setProfileDefaultSpaceName(const std::string& v) { m_profileDefaultSpace = v; }

    // ---- 输入轮廓 ----
    bool useInputProfile() const { return m_useInputProfile; }
    void setUseInputProfile(bool v) { m_useInputProfile = v; }

    // ---- 夹具（Profile Space）----
    int profileSpaceSelection() const { return m_spaceSelection; }
    void setProfileSpaceSelection(int v) { m_spaceSelection = v; }
    const std::string& profileExistingSpaceName() const { return m_existingSpace; }
    void setProfileExistingSpaceName(const std::string& v) { m_existingSpace = v; }
    const std::string& profileNewSpaceName() const { return m_newSpace; }
    void setProfileNewSpaceName(const std::string& v) { m_newSpace = v; }
    bool pinRegions() const { return m_pinRegions; }
    void setPinRegions(bool v) { m_pinRegions = v; }
    double profileSpaceOffsetX() const { return m_spaceOffsetX; }
    void setProfileSpaceOffsetX(double v) { m_spaceOffsetX = v; }
    double profileSpaceOffsetY() const { return m_spaceOffsetY; }
    void setProfileSpaceOffsetY(double v) { m_spaceOffsetY = v; }
    double profileSpaceRotationDeg() const { return m_spaceRotationDeg; }
    void setProfileSpaceRotationDeg(double v) { m_spaceRotationDeg = v; }

    // ---- 运算符列表 ----
    int operatorCount() const { return static_cast<int>(m_operators.size()); }
    Operator* operatorAt(int i)
    {
        return (i >= 0 && i < static_cast<int>(m_operators.size())) ? &m_operators[static_cast<size_t>(i)] : nullptr;
    }
    const Operator* operatorAt(int i) const
    {
        return (i >= 0 && i < static_cast<int>(m_operators.size())) ? &m_operators[static_cast<size_t>(i)] : nullptr;
    }
    const OpResult* opResult(int i) const
    {
        return (i >= 0 && i < static_cast<int>(m_results.size())) ? &m_results[static_cast<size_t>(i)] : nullptr;
    }
    static const char* operatorTypeName(int type)
    {
        switch (type)
        {
        case OpExtractPoint: return "ExtractPoint";
        case OpExtractLineSegment: return "ExtractLineSegment";
        case OpExtractCornerV2: return "ExtractCornerV2";
        case OpExtractCircleFit: return "ExtractCircleFit";
        case OpDistancePointPoint: return "DistancePointPoint";
        case OpDistancePointLine: return "DistancePointLine";
        case OpAngleLineLine: return "AngleLineLine";
        case OpAreaLineSegments: return "AreaLineSegments";
        case OpIntersectLineLine: return "IntersectLineLine";
        case OpPointLineSegment: return "PointLineSegment";
        case OpLineSegmentPointPoint: return "LineSegmentPointPoint";
        case OpMidpointPointPoint: return "MidpointPointPoint";
        case OpNearestPoint: return "NearestPoint";
        case OpPointCircle: return "PointCircle";
        case OpPointAreaResult: return "PointAreaResult";
        default: return "Unknown";
        }
    }
    static int operatorOutputType(int type)
    {
        switch (type)
        {
        case OpExtractPoint: case OpExtractCornerV2: case OpIntersectLineLine:
        case OpPointLineSegment: case OpMidpointPointPoint: case OpNearestPoint:
        case OpPointCircle: case OpPointAreaResult:
            return OutputPoint;
        case OpExtractLineSegment: case OpLineSegmentPointPoint:
            return OutputLineSegment;
        case OpAngleLineLine: return OutputAngle;
        case OpExtractCircleFit: return OutputCircle;
        case OpAreaLineSegments: return OutputAreaResult;
        case OpDistancePointPoint: case OpDistancePointLine: return OutputValue;
        default: return OutputValue;
        }
    }
    int addOperator(int type)
    {
        Operator op;
        op.type = type;
        const std::string prefix = operatorTypeName(type);
        for (int n = 1; n < 10000; ++n)
        {
            const std::string cand = prefix + std::to_string(n);
            bool used = false;
            for (const auto& o : m_operators)
                if (o.name == cand) { used = true; break; }
            if (!used) { op.name = cand; break; }
        }
        m_operators.push_back(op);
        m_results.assign(m_operators.size(), OpResult());
        return static_cast<int>(m_operators.size()) - 1;
    }
    void removeOperator(int index)
    {
        if (index < 0 || index >= static_cast<int>(m_operators.size()))
            return;
        m_operators.erase(m_operators.begin() + index);
        m_results.assign(m_operators.size(), OpResult());
    }
    void moveOperator(int index, int delta)
    {
        const int n = static_cast<int>(m_operators.size());
        const int j = index + delta;
        if (index < 0 || index >= n || j < 0 || j >= n)
            return;
        std::swap(m_operators[static_cast<size_t>(index)], m_operators[static_cast<size_t>(j)]);
        m_results.assign(m_operators.size(), OpResult());
    }

    // ---- 3D 图形 ----
    // 编辑图形：区域 Rect（RegionRectangleAffine 时 1 个）；只读结果：切割平面 Plane + 状态标签 Label
    int get3DGraphicCount() const override { return m_profileRegionShape == RegionRectangleAffine ? 1 : 0; }
    Frame3DGraphicBase* get3DGraphicBase(int index) const override
    {
        return (m_profileRegionShape == RegionRectangleAffine && index == 0) ? m_regionRect.get() : nullptr;
    }
    void set3DGraphicBase(int index, Frame3DGraphicBase* g) override
    {
        if (g)
        {
            if (g->typeName() == "Rect")
            {
                m_regionRect.reset(static_cast<Frame3DGraphicRect*>(g));
                m_profileRegionShape = RegionRectangleAffine;
            }
            else
            {
                delete g;
            }
            return;
        }
        if (index == 0)
            m_profileRegionShape = RegionWholeImage;
    }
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
    int         m_profileRegionShape{ RegionRectangleAffine };
    std::string m_profileDefaultSpace{ "Profile2D" };
    bool        m_useInputProfile{ false };
    int         m_spaceSelection{ ProfileSpaceDefault };
    std::string m_existingSpace;
    std::string m_newSpace;
    bool        m_pinRegions{ false };
    double      m_spaceOffsetX{ 0.0 };
    double      m_spaceOffsetY{ 0.0 };
    double      m_spaceRotationDeg{ 0.0 };
    std::vector<Operator> m_operators;
    std::vector<OpResult> m_results;

    std::unique_ptr<Frame3DGraphicRect>  m_regionRect;
    std::unique_ptr<Frame3DGraphicPlane> m_resPlane;
    std::unique_ptr<Frame3DGraphicLabel> m_resLabel;
    bool        m_hasResult{ false };
    double      m_profilePitch{ 0.001 };   // 最近一次轮廓提取的 bin 间距（供面积积分使用）
};
