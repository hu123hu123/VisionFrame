#pragma once
#include "FrameToolBase.h"

// 图像运算（对齐 VisionMaster「图像运算」模块）：
// 两图逐像素加减绝对差/乘、按位与或异或；没有第二输入时与常数运算。
class ImageArithmeticTool : public FrameToolBase
{
public:
    enum Op
    {
        Add = 0,
        Subtract = 1,
        AbsDiff = 2,
        Multiply = 3,
        BitAnd = 4,
        BitOr = 5,
        BitXor = 6
    };

    ImageArithmeticTool();
    ~ImageArithmeticTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    int  opType() const { return m_op; }
    void setOpType(int v) { m_op = v; }

    double constant() const { return m_constant; }
    void   setConstant(double v) { m_constant = v; }

    double gain() const { return m_gain; }
    void   setGain(double v) { m_gain = v; }

private:
    int    m_op{ Add };
    double m_constant{ 0.0 }; // 无第二输入时参与运算的常数
    double m_gain{ 1.0 };     // 结果整体增益
};
