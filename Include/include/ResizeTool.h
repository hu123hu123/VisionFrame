#pragma once
#include "FrameToolBase.h"

// 图像缩放（对齐 VisionMaster「缩放」模块）：按比例或按目标尺寸，可选插值方式。
class ResizeTool : public FrameToolBase
{
public:
    enum Mode
    {
        ByScale = 0,
        BySize = 1
    };

    ResizeTool();
    ~ResizeTool() override;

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
    double scale() const { return m_scale; }
    void   setScale(double v) { m_scale = v; }
    int    targetWidth() const { return m_width; }
    void   setTargetWidth(int v) { m_width = v; }
    int    targetHeight() const { return m_height; }
    void   setTargetHeight(int v) { m_height = v; }
    int    interpolation() const { return m_interp; }
    void   setInterpolation(int v) { m_interp = v; }

private:
    int    m_mode{ ByScale };
    double m_scale{ 0.5 };
    int    m_width{ 640 };
    int    m_height{ 480 };
    int    m_interp{ 1 }; // cv::INTER_LINEAR
};
