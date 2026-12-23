#include "CommSendTool.h"

#include "CommManager.h"
#include "FrameLog.h"
#include "FrameToolPlugin.h"

#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

QString fromUtf8(const std::string& s)
{
    return QString::fromUtf8(s.data(), int(s.size()));
}

// 十六进制文本 -> 字节（容忍空格与 0x 前缀）
std::string decodeHex(const std::string& text)
{
    QByteArray hex = QByteArray::fromStdString(text);
    hex = hex.simplified().replace(" ", "");
    if (hex.startsWith("0x") || hex.startsWith("0X"))
        hex.remove(0, 2);
    return QByteArray::fromHex(hex).toStdString();
}

} // namespace

CommSendTool::CommSendTool() = default;
CommSendTool::~CommSendTool() = default;

std::string CommSendTool::ToolName()
{
    return "CommSendTool";
}

void CommSendTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();

    FTerminal in;
    in.name = "Input";
    in.type = PinType::String;
    in.isInput = true;
    in.optional = true;      // 不接线时发参数里的固定内容
    ports.push_back(in);

    FTerminal bytes;
    bytes.name = "SentBytes";
    bytes.type = PinType::Int;
    bytes.isInput = false;
    ports.push_back(bytes);

    FTerminal ok;
    ok.name = "Success";
    ok.type = PinType::Bool;
    ok.isInput = false;
    ports.push_back(ok);
}

std::string CommSendTool::resolvePayload(const std::map<std::string, NodeData>& in, bool* fromInput) const
{
    bool used = false;
    std::string text;
    const auto it = in.find("Input");
    if (it != in.end() && it->second.has_value())
    {
        if (const std::string* s = std::any_cast<std::string>(&it->second))
        {
            text = *s;
            used = true;
        }
    }
    if (!used)
        text = m_payload;

    if (fromInput)
        *fromInput = used;

    return m_hexPayload ? decodeHex(text) : text;
}

ToolResult CommSendTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult CommSendTool::execute(const std::map<std::string, NodeData>& in,
                                 std::map<std::string, NodeData>& out)
{
    out.clear();
    out["SentBytes"] = 0;
    out["Success"] = false;

    if (m_channelId.empty())
    {
        m_lastError = "未选择通信通道";
        VFL_WARN("comm") << "CommSendTool: channel not selected";
        return ToolResult::ToolError;
    }

    bool fromInput = false;
    const std::string text = resolvePayload(in, &fromInput);
    if (text.empty())
    {
        m_lastError = "发送内容为空";
        return ToolResult::ToolError;
    }

    const QString channel = fromUtf8(m_channelId);
    const QByteArray payload(text.data(), int(text.size()));

    QString error;
    const bool ok = m_syncSend
        ? CommManager::instance().sendSync(channel, payload, m_timeoutMs, &error)
        : CommManager::instance().send(channel, payload, &error);

    out["SentBytes"] = int(payload.size());
    out["Success"] = ok;

    if (!ok)
    {
        m_lastError = error.toStdString();
        VFL_WARN("comm") << "send failed on " << m_channelId << ": " << m_lastError;
        return ToolResult::ToolError;
    }

    m_lastError.clear();
    if (!m_loggedFirst)
    {
        m_loggedFirst = true;
        VFL_INFO("comm") << "send first frame on " << m_channelId << ", bytes=" << payload.size();
    }
    return ToolResult::ToolOk;
}

void CommSendTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void CommSendTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string CommSendTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["channelId"] = fromUtf8(m_channelId);
    o["payload"] = fromUtf8(m_payload);
    o["hex"] = m_hexPayload;
    o["sync"] = m_syncSend;
    o["timeoutMs"] = m_timeoutMs;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void CommSendTool::LoadParamsFromJson(const std::string& json)
{
    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_channelId = o.value("channelId").toString().toStdString();
    m_payload = o.value("payload").toString().toStdString();
    m_hexPayload = o.value("hex").toBool(false);
    m_syncSend = o.value("sync").toBool(false);
    m_timeoutMs = o.value("timeoutMs").toInt(1000);
}

VF_REGISTER_TOOL_ICON(CommSendTool, "CommSendTool", "通信发送", "通信", "comm-send");
