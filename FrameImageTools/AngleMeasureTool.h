#pragma once
#include "FrameToolBase.h"

// 角度测量（对齐 VisionMaster「角度测量」模块）：三点夹角。
// P1 为顶点，P2/P3 为两臂端点；坐标可由终端输入，未连线时用参数值。
// 输出：OutputImage、Angle(Double，0..180°)、AngleRad(Double)。
class AngleMeasureTool : public FrameToolBase
{
public:
    AngleMeasureTool();
    ~AngleMeasureTool() override;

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
    double p3x() const { return m_p3x; }
    void   setP3x(double v) { m_p3x = v; }
    double p3y() const { return m_p3y; }
    void   setP3y(double v) { m_p3y = v; }

    double lastAngle() const { return m_lastAngle; }

private:
    double m_p1x{ 100.0 };
    double m_p1y{ 100.0 };
    double m_p2x{ 200.0 };
    double m_p2y{ 100.0 };
    double m_p3x{ 100.0 };
    double m_p3y{ 220.0 };
    double m_lastAngle{ 0.0 };
};
