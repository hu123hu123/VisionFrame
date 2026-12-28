#pragma once
#include "FrameToolBase.h"
#include "Frame2DGraphic.h"

#include <memory>
#include <string>
#include <vector>

// 直线查找（对齐 VisionPro 卡尺思想）：在直线卡尺搜索区内沿卡齿方向找边点，
// 去粗差后拟合直线。搜索区/卡齿/极性等参数就是工具内的直线卡尺图形（图形契约）。
// 输出：OutputImage（叠加边点与拟合线）、LineCount(Int)、Angle(Double)。
class LineFindTool : public FrameToolBase
{
public:
    LineFindTool();
    ~LineFindTool() override;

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

    int    lineCount() const { return m_count; }
    double lastAngle() const { return m_angle; }
    std::string LastError() const override { return m_lastError; }

private:
    std::unique_ptr<Frame2DGraphicBase> m_graphic;      // 直线卡尺（可编辑）
    std::unique_ptr<Frame2DGraphicBase> m_resultLabel;  // 结果标签（只读）
    int         m_count{ 0 };
    double      m_angle{ 0.0 };
    std::string m_lastError;
};
