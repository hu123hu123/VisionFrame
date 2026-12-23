#pragma once
#include "FrameToolBase.h"

// 二值化（对齐 VisionMaster「二值化」模块）：固定阈值 / Otsu 自动阈值 / 自适应阈值。
// 输入 Image（彩色自动转灰度），输出单通道二值图。
class ImageThresholdTool : public FrameToolBase
{
public:
    enum Mode
    {
        Fixed = 0,
        Otsu = 1,
        Adaptive = 2
    };

    ImageThresholdTool();
    ~ImageThresholdTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    int    mode() const { return m_mode; }
    void   setMode(int v) { m_mode = v; }

    double threshold() const { return m_threshold; }
    void   setThreshold(double v) { m_threshold = v; }

    int  maxValue() const { return m_maxValue; }
    void setMaxValue(int v) { m_maxValue = v; }

    bool inverse() const { return m_inverse; }
    void setInverse(bool v) { m_inverse = v; }

    int  blockSize() const { return m_blockSize; }
    void setBlockSize(int v) { m_blockSize = v; }

    double c() const { return m_c; }
    void   setC(double v) { m_c = v; }

private:
    int    m_mode{ Otsu };
    double m_threshold{ 128.0 };
    int    m_maxValue{ 255 };
    bool   m_inverse{ false };
    int    m_blockSize{ 31 };  // 自适应阈值邻域（奇数）
    double m_c{ 5.0 };
};
