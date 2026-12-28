#pragma once
#include "FrameToolBase.h"
#include "Frame2DGraphic.h"

#include <memory>
#include <string>
#include <vector>

// 边缘查找（独立工具，不并入直线查找）：卡尺投影思想找边 + 拟合直线。
// 自身复用 CaliperCore + 直线卡尺图形（旧 ScanDirection 语义由默认卡尺方向体现：
// 水平扫描=找竖边=卡尺方向 90°，垂直扫描=找横边=卡尺方向 0°）。
// 输出：OutputImage（边点 + 拟合线）、PointCount(Int)、Angle(Double)。
class EdgeFindTool : public FrameToolBase
{
public:
    enum ScanDirection
    {
        Horizontal = 0, // 逐行从左到右扫（找竖直方向的边）
        Vertical = 1    // 逐列从上到下扫（找水平方向的边）
    };

    enum Polarity
    {
        Any = 0,
        DarkToBright = 1,
        BrightToDark = 2
    };

    EdgeFindTool();
    ~EdgeFindTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    // 图形契约：唯一可编辑图形 = 直线卡尺
    int get2DGraphicCount() const override { return 1; }
    Frame2DGraphicBase* get2DGraphicBase(int index) const override;
    void set2DGraphicBase(int index, Frame2DGraphicBase* g) override;
    int get2DResultGraphicCount() const override;
    Frame2DGraphicBase* get2DResultGraphicBase(int index) const override;

    Frame2DGraphicLineCaliper* caliper() const;

    double lastAngle() const { return m_angle; }
    int    lastPointCount() const { return m_count; }
    std::string LastError() const override { return m_lastError; }

private:
    std::unique_ptr<Frame2DGraphicBase> m_graphic;
    std::unique_ptr<Frame2DGraphicBase> m_resultLabel;
    int         m_count{ 0 };
    double      m_angle{ 0.0 };
    std::string m_lastError;
};
