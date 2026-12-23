#pragma once
#include "FrameToolBase.h"

// 色彩转换（对齐 VisionMaster「色彩转换」模块）：灰度 / HSV / Lab / RGB 互转，可只取某个通道。
class ColorConvertTool : public FrameToolBase
{
public:
    enum Target
    {
        ToGray = 0,
        ToHSV = 1,
        ToLab = 2,
        ToRGB = 3
    };

    ColorConvertTool();
    ~ColorConvertTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    int target() const { return m_target; }
    void setTarget(int v) { m_target = v; }

    int channel() const { return m_channel; } // -1 表示保留全部通道
    void setChannel(int v) { m_channel = v; }

private:
    int m_target{ ToGray };
    int m_channel{ -1 };
};
