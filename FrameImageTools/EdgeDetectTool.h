#pragma once
#include "FrameToolBase.h"

// 边缘检测（对齐 VisionMaster「边缘检测」模块）：Canny / Sobel / Laplacian。
// 注意与「边缘查找」区分：边缘检测出整幅边缘图，边缘查找是在 ROI 内找边点并拟合直线。
class EdgeDetectTool : public FrameToolBase
{
public:
    enum Method
    {
        Canny = 0,
        Sobel = 1,
        Laplacian = 2
    };

    EdgeDetectTool();
    ~EdgeDetectTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    int    method() const { return m_method; }
    void   setMethod(int v) { m_method = v; }
    double lowThreshold() const { return m_low; }
    void   setLowThreshold(double v) { m_low = v; }
    double highThreshold() const { return m_high; }
    void   setHighThreshold(double v) { m_high = v; }
    int    aperture() const { return m_aperture; }
    void   setAperture(int v) { m_aperture = v; }

private:
    int    m_method{ Canny };
    double m_low{ 50.0 };
    double m_high{ 150.0 };
    int    m_aperture{ 3 }; // Sobel/Laplacian 核尺寸（1/3/5/7）
};
