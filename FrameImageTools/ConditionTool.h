#pragma once
#include "FrameToolBase.h"

// 条件检测（对齐 VisionMaster「逻辑工具-条件检测」）：把上游数值与阈值比较，输出 OK/NG。
// 输入：Value(Double,opt) 待判定值；InputImage(Image,opt) 仅用于把结果画在图上。
// 输出：Result(Bool)、Value(Double，透传输入值便于串接)、OutputImage。
class ConditionTool : public FrameToolBase
{
public:
    enum Compare
    {
        Greater = 0,
        GreaterEqual = 1,
        Less = 2,
        LessEqual = 3,
        Equal = 4,
        NotEqual = 5,
        InRange = 6
    };

    ConditionTool();
    ~ConditionTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    int  compare() const { return m_compare; }
    void setCompare(int v) { m_compare = v; }

    double threshold() const { return m_threshold; }
    void   setThreshold(double v) { m_threshold = v; }

    double lower() const { return m_lower; }
    void   setLower(double v) { m_lower = v; }

    double upper() const { return m_upper; }
    void   setUpper(double v) { m_upper = v; }

    double fallbackValue() const { return m_fallback; }
    void   setFallbackValue(double v) { m_fallback = v; }

    bool   lastResult() const { return m_lastResult; }
    double lastValue() const { return m_lastValue; }

private:
    int    m_compare{ GreaterEqual };
    double m_threshold{ 0.8 };
    double m_lower{ 0.0 };
    double m_upper{ 1.0 };
    double m_fallback{ 0.0 }; // 终端没接时用的值，方便先在面板里调通

    bool   m_lastResult{ false };
    double m_lastValue{ 0.0 };
};
