#pragma once
#include "FrameToolBase.h"

// 图像增强（对齐 VisionMaster「图像增强」模块）：亮度 / 对比度 / Gamma。
// 输入 Image，输出 Image（8 位）。
class ImageEnhanceTool : public FrameToolBase
{
public:
    ImageEnhanceTool();
    ~ImageEnhanceTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    double brightness() const { return m_brightness; }  // -100..100，直接加到像素值
    void   setBrightness(double v) { m_brightness = v; }

    double contrast() const { return m_contrast; }      // 0.1..3，乘性增益
    void   setContrast(double v) { m_contrast = v; }

    double gamma() const { return m_gamma; }            // 0.1..5，<1 提亮
    void   setGamma(double v) { m_gamma = v; }

private:
    double m_brightness{ 0.0 };
    double m_contrast{ 1.0 };
    double m_gamma{ 1.0 };
};
