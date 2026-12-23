#pragma once
#include "FrameToolBase.h"

// 镜像翻转（对齐 VisionMaster「镜像」模块）：水平 / 垂直 / 双向。
class MirrorTool : public FrameToolBase
{
public:
    enum Direction
    {
        Horizontal = 0, // 左右翻
        Vertical = 1,   // 上下翻
        Both = 2
    };

    MirrorTool();
    ~MirrorTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    int  direction() const { return m_direction; }
    void setDirection(int v) { m_direction = v; }

private:
    int m_direction{ Horizontal };
};
