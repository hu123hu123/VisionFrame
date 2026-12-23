#pragma once

#include <string>

#include "FrameToolBase.h"

// 通信发送：把上游 String 终端的数据（或参数里的固定内容）发到「通信设置」里配好的通道。
//
// 设计约定：
//   - 通道用 **id** 引用（名称可改，id 稳定），参数面板里显示名称；
//   - 上游没连时用参数里的固定内容发送，方便先调通链路再接流程；
//   - 通道未打开 / 不存在 → ToolError；send 入队失败 → ToolError。
class CommSendTool : public FrameToolBase
{
public:
    CommSendTool();
    ~CommSendTool() override;

    std::string ToolName() override;
    ToolResult  execute() override;
    ToolResult  execute(const std::map<std::string, NodeData>& in,
                        std::map<std::string, NodeData>& out) override;
    void        LoadParam(std::string strFilePath) override;
    void        SaveParam(std::string strFilePath) override;

    void        GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void        LoadParamsFromJson(const std::string& json) override;

    // ---- 参数访问器：必须内联（界面程序集只 include 本头，不链接工具 DLL）----
    std::string channelId() const { return m_channelId; }
    void setChannelId(const std::string& id) { m_channelId = id; }

    std::string payload() const { return m_payload; }
    void setPayload(const std::string& text) { m_payload = text; }

    bool hexPayload() const { return m_hexPayload; }
    void setHexPayload(bool on) { m_hexPayload = on; }

    bool syncSend() const { return m_syncSend; }
    void setSyncSend(bool on) { m_syncSend = on; }

    int  timeoutMs() const { return m_timeoutMs; }
    void setTimeoutMs(int ms) { m_timeoutMs = ms; }

    std::string lastError() const { return m_lastError; }

private:
    // 取发送内容：上游 String 优先，否则用参数里的固定内容（hex 时按十六进制解析）
    std::string resolvePayload(const std::map<std::string, NodeData>& in, bool* fromInput) const;

private:
    std::string m_channelId;
    std::string m_payload;
    bool        m_hexPayload{ false };
    bool        m_syncSend{ false };
    int         m_timeoutMs{ 1000 };
    std::string m_lastError;
    bool        m_loggedFirst{ false };
};
