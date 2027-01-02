#pragma once
#include "PointCloudToolBase.h"
#include "PointCloud.h"
#include "Frame3DGraphic.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

// 3D PatMax（3D 模板匹配，对齐 VisionPro 9.5 Cog3DPatMaxTool）
//
// 输入：InputImage(RangeImage，必填，深度图→点云，运行时数据)；
//       InputCloud(PointCloud，可选，与 InputImage 互斥，只能连一路，只连它时直接按点云算——不投影/不栅格/不猜尺度)；
//       ColorImage(Image，可选，默认隐藏，仅校验同宽高)；
//       TrainVisionData(PointCloud，可选，默认隐藏；训练视觉数据，未接且未"抓取"时用 trainVisionDataPath 文件)。
// 输出（对齐 Result）：Output(PointCloud，匹配到的训练模型点集，对应 GetVisionData())；
//   Score/Coverage/Clutter(Double)、ID(Int，恒 0=最佳实例)、PoseX/Y/Z(m)、Rx/Ry/Rz(°，GetPose() 分解)、
//   Accepted(Bool，接受阈值/角度区域/位置约束/超时判定)。
//   多实例（numberToFind>1）追加：Count(Int) 与 Result{i}.ID/Score/Coverage/Clutter/PoseX..Rz
//   （i=1..N，ID 从 0 递增且唯一，Result1 即最佳实例；NumberToFind==1 时不声明这些终端、输出键不变）。
//   记录键（默认隐藏，追加在输出末尾）：TrainImage(PointCloud，本次训练用的点云，裁剪前)、
//   TrainRegion(String，JSON：{trainRegionShape, trainBox})。
// 参数（对齐 Cog3DPatMaxPattern / Cog3DPatMaxRunParams）：
//   训练：trainFromInput（抓取训练视觉数据：TrainVisionData 引用 InputImage 换算出的点云）、trainRegionShape
//     {Box=0,WholeTrainImage=1}、TrainRegion 为可编辑 Box 图形、Origin(x/y/z m + rx/ry/rz °,
//     模型 Pattern Space → 训练数据空间)、Granularity(m)/GranularityAutoSelect/GranularityFineFraction、
//     TrainTimeout(ms，默认 6000)/TrainTimeoutEnabled、Trained(只读状态，Train()/Untrain())、
//     trainVisionDataPath（文件路径备选）；
//   运行：numberToFind（>1 时按「取最佳位姿 → 剔除已匹配区（模板包围球半径×1.2）→ 复用 FPFH
//     缓存重跑」迭代，直到 N/未达 acceptThreshold/timeoutMs，位姿差去重，上限 8）、acceptThreshold、clutterMultiplier、
//     timeout(ms)/timeoutEnabled、locationConstraintMode{Origin=0,BoundingBoxCorners=1,None=2}、
//     saveTrainedVisionDataInResults、runMode{SearchImage=0,RefineStartPose=1}、
//     scoreMode{CoverageAndClutter=0,Coverage=1,ApproximateCoverage=2}、
//     zoneAngleDecomposition{EulerXYZ=0,EulerZYZMovingAxes=1}、
//     zoneAngleFirst/Second/Third 的 Low/High/Overlap（弧度，与 VP API 一致）、xyzOverlap、
//     startPose(X/Y/Z m + Rx/Ry/Rz°)；
//     SearchRegionShape{WholeInput=0,Box=1}（默认整个输入；Box 时为可编辑搜索框图形）。
// 结果图形（只读）：0/1/2=位姿轴 X/Y/Z（Segment，红/绿/蓝）、3=位姿标签、4=结果边界框；
//   显示开关 showPose/showBoundingBox（结果页复选框）。
// 点云映射说明：
//   - 训练：按 TrainRegion 取训练视觉数据点集作为模型（Trained=true 由 Train() 校验并持久化），
//     运行时用 FPFH + SampleConsensusPrerejective + ICP 在实测点云中定位模型；
//   - Granularity → 降采样体素边长/法线/FPFH/对应点距离（法线=2×粒度、FPFH=4×粒度、对应距离=4×粒度），
//     GranularityAutoSelect=true 时按模型包围盒对角线/150 自动选取；
//     GranularityFineFraction → 粗配准内点比例阈值；NumberToFind>1 走上面的迭代剔除。
//   - Origin：Pattern Space→训练空间；报告位姿 = (实测→训练)⁻¹ × Origin（Pattern Space→实测空间）。
//   - xyzOverlap 仅保存（多实例去重用固定阈值：位姿中心距 <0.5×模板包围球半径 且 姿态差 <5°）。
class PointCloudRegistrationTool : public PointCloudToolBase
{
public:
    enum LocationConstraintMode { ConstraintOrigin = 0, ConstraintBoundingBoxCorners = 1, ConstraintNone = 2 };
    enum RunMode { RunSearchImage = 0, RunRefineStartPose = 1 };
    enum ScoreMode { ScoreCoverageAndClutter = 0, ScoreCoverage = 1, ScoreApproximateCoverage = 2 };
    enum ZoneAngleDecomposition { EulerXYZ = 0, EulerZYZMovingAxes = 1 };
    enum TrainRegionShape { TrainRegionBox = 0, TrainRegionWholeImage = 1 };
    enum SearchRegionShape { SearchWholeInput = 0, SearchBox = 1 };

    PointCloudRegistrationTool();
    ~PointCloudRegistrationTool() override;

    std::string ToolName() override { return "PointCloudRegistrationTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    // ---- 训练（Pattern）----
    const std::string& trainVisionDataPath() const { return m_trainVisionDataPath; }
    void setTrainVisionDataPath(const std::string& v) { m_trainVisionDataPath = v; }
    bool trainFromInput() const { return m_trainFromInput; }
    void setTrainFromInput(bool v) { m_trainFromInput = v; }
    int trainRegionShape() const { return m_trainRegionShape; }
    void setTrainRegionShape(int v) { m_trainRegionShape = v; }
    bool trainRegionWholeImage() const { return m_trainRegionShape == TrainRegionWholeImage; }
    void setTrainRegionWholeImage(bool v) { m_trainRegionShape = v ? TrainRegionWholeImage : TrainRegionBox; }
    Frame3DGraphicBox* trainBox() const { return m_trainBox.get(); }
    double originX() const { return m_origin[0]; }   void setOriginX(double v) { m_origin[0] = v; }
    double originY() const { return m_origin[1]; }   void setOriginY(double v) { m_origin[1] = v; }
    double originZ() const { return m_origin[2]; }   void setOriginZ(double v) { m_origin[2] = v; }
    double originRx() const { return m_origin[3]; }  void setOriginRx(double v) { m_origin[3] = v; }
    double originRy() const { return m_origin[4]; }  void setOriginRy(double v) { m_origin[4] = v; }
    double originRz() const { return m_origin[5]; }  void setOriginRz(double v) { m_origin[5] = v; }
    void setOrigin(double x, double y, double z, double rx, double ry, double rz)
    {
        m_origin[0] = x; m_origin[1] = y; m_origin[2] = z;
        m_origin[3] = rx; m_origin[4] = ry; m_origin[5] = rz;
    }
    double granularity() const { return m_granularity; }        void setGranularity(double v) { m_granularity = v; }
    bool granularityAutoSelect() const { return m_granularityAuto; }
    void setGranularityAutoSelect(bool v) { m_granularityAuto = v; }
    double granularityFineFraction() const { return m_granularityFineFraction; }
    void setGranularityFineFraction(double v) { m_granularityFineFraction = v; }
    double trainTimeoutMs() const { return m_trainTimeoutMs; }  void setTrainTimeoutMs(double v) { m_trainTimeoutMs = v; }
    bool trainTimeoutEnabled() const { return m_trainTimeoutEnabled; }
    void setTrainTimeoutEnabled(bool v) { m_trainTimeoutEnabled = v; }
    bool trained() const { return m_trained; }
    const std::string& trainNote() const { return m_trainNote; }

    // 训练（供编辑器在界面上点击"训练"时调用）：校验训练区域内点数并置 Trained=true。
    // 云为空且设置了训练数据路径时先乐观置位，执行时再校验实际数据。
    bool trainWithCloud(const FPointCloudPtr& cloud, std::string* errOut = nullptr)
    {
        auto fail = [&](const std::string& msg) {
            m_trainNote = msg;
            if (errOut) *errOut = msg;
            m_trained = false;
            return false;
        };
        if (!cloud || cloud->empty())
        {
            if (!m_trainVisionDataPath.empty())
            {
                m_trained = true;
                m_trainNote = "已训练（训练数据来自路径，执行时校验）";
                return true;
            }
            return fail("缺少训练视觉数据：请先抓取训练视觉数据、连接 TrainVisionData 终端或设置训练数据路径");
        }
        size_t n = 0;
        const bool whole = trainRegionWholeImage();
        for (size_t i = 0; i < cloud->size(); ++i)
        {
            const double x = cloud->x(i), y = cloud->y(i), z = cloud->z(i);
            if (whole || (m_trainBox && m_trainBox->containsPoint(x, y, z)))
                ++n;
        }
        if (n < 10)
            return fail("训练区域内的点太少（至少 10 个），请调整训练区域或训练视觉数据");
        char buf[160];
        std::snprintf(buf, sizeof(buf), "训练完成：训练区域点数 %d", static_cast<int>(n));
        m_trained = true;
        m_trainNote = buf;
        return true;
    }
    void untrain()
    {
        m_trained = false;
        m_trainNote.clear();
    }

    // ---- 运行参数（RunParams）----
    int numberToFind() const { return m_numberToFind; }            void setNumberToFind(int v) { m_numberToFind = v; }
    double acceptThreshold() const { return m_acceptThreshold; }  void setAcceptThreshold(double v) { m_acceptThreshold = v; }
    double clutterMultiplier() const { return m_clutterMultiplier; } void setClutterMultiplier(double v) { m_clutterMultiplier = v; }
    double timeoutMs() const { return m_timeoutMs; }              void setTimeoutMs(double v) { m_timeoutMs = v; }
    bool timeoutEnabled() const { return m_timeoutEnabled; }      void setTimeoutEnabled(bool v) { m_timeoutEnabled = v; }
    int locationConstraintMode() const { return m_locationMode; } void setLocationConstraintMode(int v) { m_locationMode = v; }
    bool saveTrainedVisionDataInResults() const { return m_saveTrainedVisionData; }
    void setSaveTrainedVisionDataInResults(bool v) { m_saveTrainedVisionData = v; }
    int runMode() const { return m_runMode; }                      void setRunMode(int v) { m_runMode = v; }
    int scoreMode() const { return m_scoreMode; }                  void setScoreMode(int v) { m_scoreMode = v; }
    int zoneAngleDecomposition() const { return m_zoneDecomp; }    void setZoneAngleDecomposition(int v) { m_zoneDecomp = v; }
    double xyzOverlap() const { return m_xyzOverlap; }             void setXyzOverlap(double v) { m_xyzOverlap = v; }
    // 角度区域：index 0/1/2 = First/Second/Third（弧度，与 VP API 一致）
    double zoneLow(int i) const { return (i >= 0 && i < 3) ? m_zoneLow[i] : -3.14159265358979323846; }
    void setZoneLow(int i, double v) { if (i >= 0 && i < 3) m_zoneLow[i] = v; }
    double zoneHigh(int i) const { return (i >= 0 && i < 3) ? m_zoneHigh[i] : 3.14159265358979323846; }
    void setZoneHigh(int i, double v) { if (i >= 0 && i < 3) m_zoneHigh[i] = v; }
    double zoneOverlap(int i) const { return (i >= 0 && i < 3) ? m_zoneOverlap[i] : 0.0; }
    void setZoneOverlap(int i, double v) { if (i >= 0 && i < 3) m_zoneOverlap[i] = v; }
    // 起始位姿：index 0..5 = X,Y,Z(m), Rx,Ry,Rz(°)
    double startPose(int i) const { return (i >= 0 && i < 6) ? m_startPose[i] : 0.0; }
    void setStartPose(int i, double v) { if (i >= 0 && i < 6) m_startPose[i] = v; }

    // 搜索区域（SearchRegion）：null（整个输入）或 Box
    int searchRegionShape() const { return m_searchRegionShape; }
    void setSearchRegionShape(int v) { m_searchRegionShape = v; }
    bool useSearchRegion() const { return m_searchRegionShape == SearchBox; }
    void setUseSearchRegion(bool v) { m_searchRegionShape = v ? SearchBox : SearchWholeInput; }
    Frame3DGraphicBox* searchBox() const { return m_searchBox.get(); }

    // 结果显示选项（VP 结果页：显示位姿 / 显示边界框 / 显示训练模型）
    bool showPose() const { return m_showPose; }                    void setShowPose(bool v) { m_showPose = v; }
    bool showBoundingBox() const { return m_showBoundingBox; }      void setShowBoundingBox(bool v) { m_showBoundingBox = v; }
    bool showTrainedModel() const { return m_showTrainedModel; }    void setShowTrainedModel(bool v) { m_showTrainedModel = v; }

    // 图形契约：0=TrainRegion 框（可编辑）、1=SearchRegion 框（SearchBox 时存在）
    int get3DGraphicCount() const override { return useSearchRegion() ? 2 : 1; }
    Frame3DGraphicBase* get3DGraphicBase(int index) const override
    {
        if (index == 0)
            return m_trainBox.get();
        if (index == 1 && useSearchRegion())
            return m_searchBox.get();
        return nullptr;
    }
    void set3DGraphicBase(int index, Frame3DGraphicBase* g) override
    {
        if (!g)
            return;
        if (g->typeName() != "Box")
        {
            delete g;
            return;
        }
        if (index == 1)
            m_searchBox.reset(static_cast<Frame3DGraphicBox*>(g));
        else
            m_trainBox.reset(static_cast<Frame3DGraphicBox*>(g));
    }
    // 结果图形：0/1/2=位姿轴 X/Y/Z，3=位姿标签，4=结果边界框
    int get3DResultGraphicCount() const override { return m_hasResult ? 5 : 0; }
    Frame3DGraphicBase* get3DResultGraphicBase(int index) const override
    {
        if (!m_hasResult)
            return nullptr;
        if (index >= 0 && index < 3)
            return m_axes[index].get();
        if (index == 3)
            return m_poseLabel.get();
        if (index == 4)
            return m_resultBox.get();
        return nullptr;
    }

    // 首次显示训练/搜索点云时把默认框贴合点云包围盒（用户随后拖角点微调）。
    // 内联实现：界面程序集不链接工具 DLL，只能调用工具头里的内联方法。
    void alignBoxToCloud(const FPointCloud& cloud)
    {
        if (!m_trainBox || cloud.empty())
            return;
        auto isDefaultBox = [](const std::unique_ptr<Frame3DGraphicBox>& b) {
            return b
                && std::fabs(b->getNumber("centerX")) < 1e-9
                && std::fabs(b->getNumber("centerY")) < 1e-9
                && std::fabs(b->getNumber("centerZ")) < 1e-9
                && std::fabs(b->getNumber("sizeX") - 0.1) < 1e-9
                && std::fabs(b->getNumber("sizeY") - 0.1) < 1e-9
                && std::fabs(b->getNumber("sizeZ") - 0.1) < 1e-9;
        };
        const bool boxDefault = isDefaultBox(m_trainBox);
        const bool searchDefault = isDefaultBox(m_searchBox);
        if (!boxDefault && !searchDefault)
            return;
        double mn[3] = { 1e300, 1e300, 1e300 }, mx[3] = { -1e300, -1e300, -1e300 };
        for (size_t i = 0; i < cloud.size(); ++i)
        {
            const double x = cloud.x(i), y = cloud.y(i), z = cloud.z(i);
            mn[0] = std::min(mn[0], x); mx[0] = std::max(mx[0], x);
            mn[1] = std::min(mn[1], y); mx[1] = std::max(mx[1], y);
            mn[2] = std::min(mn[2], z); mx[2] = std::max(mx[2], z);
        }
        if (boxDefault)
        {
            m_trainBox->setNumber("centerX", (mn[0] + mx[0]) * 0.5);
            m_trainBox->setNumber("centerY", (mn[1] + mx[1]) * 0.5);
            m_trainBox->setNumber("centerZ", (mn[2] + mx[2]) * 0.5);
            m_trainBox->setNumber("sizeX", std::max(0.001, (mx[0] - mn[0]) * 0.8));
            m_trainBox->setNumber("sizeY", std::max(0.001, (mx[1] - mn[1]) * 0.8));
            m_trainBox->setNumber("sizeZ", std::max(0.001, (mx[2] - mn[2]) * 0.8));
        }
        if (searchDefault)
        {
            m_searchBox->setNumber("centerX", (mn[0] + mx[0]) * 0.5);
            m_searchBox->setNumber("centerY", (mn[1] + mx[1]) * 0.5);
            m_searchBox->setNumber("centerZ", (mn[2] + mx[2]) * 0.5);
            m_searchBox->setNumber("sizeX", std::max(0.001, (mx[0] - mn[0]) * 1.05));
            m_searchBox->setNumber("sizeY", std::max(0.001, (mx[1] - mn[1]) * 1.05));
            m_searchBox->setNumber("sizeZ", std::max(0.001, (mx[2] - mn[2]) * 1.05));
        }
    }

    // 最近一次执行训练数据是否来自 TrainVisionData 终端（或抓取 Input）
    bool trainingFromTerminal() const { return m_trainFromTerminal; }
    // 最近一次执行接受/拒绝原因（空=接受；供面板结果页显示）
    const std::string& lastAcceptNote() const { return m_acceptNote; }

private:
    // 训练参数
    std::string m_trainVisionDataPath;
    bool        m_trainFromInput{ false };
    int         m_trainRegionShape{ TrainRegionBox };
    double      m_origin[6]{ 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };
    double      m_granularity{ 0.003 };
    bool        m_granularityAuto{ true };
    double      m_granularityFineFraction{ 0.25 };
    double      m_trainTimeoutMs{ 6000.0 };
    bool        m_trainTimeoutEnabled{ true };
    bool        m_trained{ false };
    std::string m_trainNote;
    // 运行参数
    int         m_numberToFind{ 1 };
    double      m_acceptThreshold{ 0.5 };
    double      m_clutterMultiplier{ 0.2 };
    double      m_timeoutMs{ 60000.0 };
    bool        m_timeoutEnabled{ false };
    int         m_locationMode{ ConstraintNone };
    bool        m_saveTrainedVisionData{ true };
    int         m_runMode{ RunSearchImage };
    int         m_scoreMode{ ScoreCoverageAndClutter };
    int         m_zoneDecomp{ EulerXYZ };
    double      m_xyzOverlap{ 0.0 };
    double      m_zoneLow[3]{ -3.14159265358979323846, -3.14159265358979323846, -3.14159265358979323846 };
    double      m_zoneHigh[3]{ 3.14159265358979323846, 3.14159265358979323846, 3.14159265358979323846 };
    double      m_zoneOverlap[3]{ 0.0, 0.0, 0.0 };
    double      m_startPose[6]{ 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };
    // 搜索区域与显示选项
    int         m_searchRegionShape{ SearchWholeInput };
    bool        m_showPose{ true };
    bool        m_showBoundingBox{ true };
    bool        m_showTrainedModel{ true };

    // 图形与状态
    std::unique_ptr<Frame3DGraphicBox> m_trainBox;   // TrainRegion（可编辑）
    std::unique_ptr<Frame3DGraphicBox> m_searchBox;  // SearchRegion（可编辑）
    std::unique_ptr<Frame3DGraphicSegment> m_axes[3]; // 位姿轴结果图形
    std::unique_ptr<Frame3DGraphicLabel> m_poseLabel; // 位姿标签（只读结果图形）
    std::unique_ptr<Frame3DGraphicBox> m_resultBox;   // 结果边界框（只读结果图形）
    bool        m_trainFromTerminal{ false };
    bool        m_hasResult{ false };
    std::string m_acceptNote;
};
