#pragma once
#include "FrameToolBase.h"

// 条件分支（对齐 VisionMaster「逻辑工具-分支」的选通语义）：
// 按判定结果从两路图像里选一路往下传，替代「条件成立才走这条边」。
// 上游两条支路都会执行，这里只决定哪一路的结果继续往下流。
// 输入：Value(Double,opt)、TrueImage(Image,opt)、FalseImage(Image,opt)
// 输出：OutputImage、Result(Bool)、BranchIndex(Int，0=假 1=真)
class BranchTool : public FrameToolBase
{
public:
    enum Compare
    {
        Greater = 0,
        GreaterEqual = 1,
        Less = 2,
        LessEqual = 3,
        Equal = 4,
        NotEqual = 5
    };

    BranchTool();
    ~BranchTool() override;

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
    double fallbackValue() const { return m_fallback; }
    void   setFallbackValue(double v) { m_fallback = v; }

    bool   lastResult() const { return m_lastResult; }
    double lastValue() const { return m_lastValue; }

private:
    int    m_compare{ GreaterEqual };
    double m_threshold{ 0.8 };
    double m_fallback{ 0.0 };

    bool   m_lastResult{ false };
    double m_lastValue{ 0.0 };
};
