#pragma once
#include "FrameToolBase.h"

// 形态学（对齐 VisionMaster「形态学」模块）：腐蚀 / 膨胀 / 开 / 闭 / 形态学梯度。
// 输入 Image，输出 Image。参数：操作类型、核形状、核大小、迭代次数。
class MorphologyTool : public FrameToolBase
{
public:
    enum Op
    {
        Erode = 0,
        Dilate = 1,
        Open = 2,
        Close = 3,
        Gradient = 4
    };

    enum KernelShape
    {
        Rect = 0,
        Ellipse = 1,
        Cross = 2
    };

    MorphologyTool();
    ~MorphologyTool() override;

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

    int  kernelShape() const { return m_shape; }
    void setKernelShape(int v) { m_shape = v; }

    int  kernelSize() const { return m_kernelSize; }
    void setKernelSize(int v) { m_kernelSize = v; }

    int  iterations() const { return m_iterations; }
    void setIterations(int v) { m_iterations = v; }

private:
    int m_op{ Erode };
    int m_shape{ Rect };
    int m_kernelSize{ 3 };
    int m_iterations{ 1 };
};
