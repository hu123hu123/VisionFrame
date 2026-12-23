#pragma once
#include "FrameToolBase.h"

// 延时（对齐 VisionMaster「逻辑工具-延时」）：阻塞当前任务线程指定毫秒，图像原样透传。
// 注意：延时是同步阻塞的，会拖慢整条流程，仅用于节拍控制/等待上游稳定。
class DelayTool : public FrameToolBase
{
public:
    DelayTool();
    ~DelayTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    int  delayMs() const { return m_delayMs; }
    void setDelayMs(int v) { m_delayMs = v; }

private:
    int m_delayMs{ 100 };
};
