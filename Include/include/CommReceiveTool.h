#pragma once

#include <string>

#include "FrameToolBase.h"

// 通信接收：从「通信设置」里配好的通道取一帧，输出 String。
//
// 语义约定：
//   - 超时 = 这一轮没收到数据 → **不算失败**（返回 ToolOk，Success=false），
//     否则按节拍循环的任务每轮都会红一次；
//   - 通道未配置 / 不存在 / 未打开 → ToolError，明确告诉用户去通信窗口配置并连接。
class CommReceiveTool : public FrameToolBase
{
public:
    CommReceiveTool();
    ~CommReceiveTool() override;

    std::string ToolName() override;
    ToolResult  execute() override;
    ToolResult  execute(const std::map<std::string, NodeData>& in,
                        std::map<std::string, NodeData>& out) override;
    void        LoadParam(std::string strFilePath) override;
    void        SaveParam(std::string strFilePath) override;

    void        GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void        LoadParamsFromJson(const std::string& json) override;

    // ---- 参数访问器（内联，供界面程序集只靠头文件调用）----
    std::string channelId() const { return m_channelId; }
    void setChannelId(const std::string& id) { m_channelId = id; }

    int  timeoutMs() const { return m_timeoutMs; }
    void setTimeoutMs(int ms) { m_timeoutMs = ms; }

    std::string lastError() const { return m_lastError; }

private:
    std::string m_channelId;
    int         m_timeoutMs{ 0 };   // 0=不等待；>0 最多等这么久；<0 一直等到有数据
    std::string m_lastError;
    bool        m_loggedFirst{ false };
};
