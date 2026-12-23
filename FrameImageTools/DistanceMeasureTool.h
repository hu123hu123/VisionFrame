#pragma once
#include "FrameToolBase.h"

// 距离测量（对齐 VisionMaster「距离测量」模块的简化版）：测两点间距离与连线角度。
// 输入：InputImage（可选，用于画标注）、P1X/P1Y/P2X/P2Y（可选，为真时优先于参数）。
// 输出：OutputImage、Distance(Double)、Angle(Double)。
class DistanceMeasureTool : public FrameToolBase
{
public:
    DistanceMeasureTool();
    ~DistanceMeasureTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    double p1x() const { return m_p1x; }
    void   setP1x(double v) { m_p1x = v; }
    double p1y() const { return m_p1y; }
    void   setP1y(double v) { m_p1y = v; }
    double p2x() const { return m_p2x; }
    void   setP2x(double v) { m_p2x = v; }
    double p2y() const { return m_p2y; }
    void   setP2y(double v) { m_p2y = v; }

private:
    double m_p1x{ 100.0 };
    double m_p1y{ 100.0 };
    double m_p2x{ 300.0 };
    double m_p2y{ 200.0 };
};
