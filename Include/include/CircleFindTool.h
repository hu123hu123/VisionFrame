#pragma once
#include "FrameToolBase.h"
#include "Frame2DGraphic.h"

#include <memory>
#include <string>
#include <vector>

// 圆查找（对齐 VisionPro 卡尺思想）：圆弧卡尺扇环内沿径向卡齿找边点，
// 去粗差后拟合圆。扇环/卡齿/极性等参数就是工具内的圆卡尺图形（图形契约）。
// 输出：OutputImage、CircleCount(Int)、Radius(Double)、CenterX/CenterY(Double)。
class CircleFindTool : public FrameToolBase
{
public:
    CircleFindTool();
    ~CircleFindTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    // 图形契约：唯一可编辑图形 = 圆弧卡尺
    int get2DGraphicCount() const override { return 1; }
    Frame2DGraphicBase* get2DGraphicBase(int index) const override;
    void set2DGraphicBase(int index, Frame2DGraphicBase* g) override;
    int get2DResultGraphicCount() const override;
    Frame2DGraphicBase* get2DResultGraphicBase(int index) const override;

    Frame2DGraphicCircleCaliper* caliper() const;

    int    lastCount() const { return m_count; }
    double lastRadius() const { return m_radius; }
    double lastCenterX() const { return m_cx; }
    double lastCenterY() const { return m_cy; }
    std::string LastError() const override { return m_lastError; }

private:
    std::unique_ptr<Frame2DGraphicBase> m_graphic;      // 圆弧卡尺（可编辑）
    std::unique_ptr<Frame2DGraphicBase> m_resultLabel;  // 结果标签（只读）
    int         m_count{ 0 };
    double      m_radius{ 0.0 };
    double      m_cx{ 0.0 };
    double      m_cy{ 0.0 };
    std::string m_lastError;
};
