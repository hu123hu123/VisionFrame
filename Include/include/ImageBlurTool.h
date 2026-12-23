#pragma once
#include "FrameToolBase.h"

// 图像滤波（对齐 VisionMaster「图像滤波」模块）：均值 / 高斯 / 中值 / 双边。
// 输入 Image，输出 Image。参数：滤波类型、核大小（奇数）、Sigma、双边直径。
class ImageBlurTool : public FrameToolBase
{
public:
    enum FilterType
    {
        Mean = 0,      // 均值滤波
        Gaussian = 1,  // 高斯滤波
        Median = 2,    // 中值滤波
        Bilateral = 3  // 双边滤波（保边）
    };

    ImageBlurTool();
    ~ImageBlurTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    // 参数访问器内联：界面程序集只依赖本头，不链接工具程序集。
    int  kernelSize() const { return m_kernelSize; }
    void setKernelSize(int k) { m_kernelSize = k; }

    int  filterType() const { return m_filterType; }
    void setFilterType(int t) { m_filterType = t; }

    double sigma() const { return m_sigma; }
    void setSigma(double v) { m_sigma = v; }

    int  diameter() const { return m_diameter; }
    void setDiameter(int d) { m_diameter = d; }

private:
    int    m_filterType{ Gaussian };
    int    m_kernelSize{ 5 };
    double m_sigma{ 0.0 };   // 0 = 由核大小推导
    int    m_diameter{ 9 };  // 双边滤波邻域直径
};
