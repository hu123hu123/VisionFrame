#include "CommReceiveTool.h"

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

QString hexDump(const QByteArray& data)
{
    return QString::fromLatin1(data.toHex(' '));
}

} // namespace

CommReceiveTool::CommReceiveTool() = default;
CommReceiveTool::~CommReceiveTool() = default;

std::string CommReceiveTool::ToolName()
{
    return "CommReceiveTool";
}

void CommReceiveTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();

    FTerminal text;
    text.name = "Output";
    text.type = PinType::String;
    text.isInput = false;
    ports.push_back(text);

    FTerminal bytes;
    bytes.name = "ByteCount";
    bytes.type = PinType::Int;
    bytes.isInput = false;
    ports.push_back(bytes);

    FTerminal ok;
    ok.name = "Success";
    ok.type = PinType::Bool;
    ok.isInput = false;
    ports.push_back(ok);

    FTerminal hex;
    hex.name = "Hex";
    hex.type = PinType::String;
    hex.isInput = false;
    hex.visibleByDefault = false;   // 二进制报文排查时再从终端树加回来
    ports.push_back(hex);
}

ToolResult CommReceiveTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult CommReceiveTool::execute(const std::map<std::string, NodeData>& in,
                                    std::map<std::string, NodeData>& out)
{
    (void)in;
    out.clear();
    out["Output"] = std::string();
    out["ByteCount"] = 0;
    out["Success"] = false;
    out["Hex"] = std::string();

    if (m_channelId.empty())
    {
        m_lastError = "未选择通信通道";
        VFL_WARN("comm") << "CommReceiveTool: channel not selected";
        return ToolResult::ToolError;
    }

    QByteArray data;
    QString from;
    QString error;
    const CommReceiveStatus st = CommManager::instance().receive(
        fromUtf8(m_channelId), &data, m_timeoutMs, &from, &error);

    switch (st)
    {
    case CommReceiveStatus::Ok:
        out["Output"] = std::string(data.constData(), std::size_t(data.size()));
        out["ByteCount"] = int(data.size());
        out["Success"] = true;
        out["Hex"] = hexDump(data).toStdString();
        m_lastError.clear();
        if (!m_loggedFirst)
        {
            // 现场调试用：每条通道只需一行"确实收到了"，之后不再刷日志
            m_loggedFirst = true;
            VFL_INFO("comm") << "receive first frame on " << m_channelId
                             << ", bytes=" << data.size()
                             << (from.isEmpty() ? std::string() : ", from=" + from.toStdString());
        }
        return ToolResult::ToolOk;

    case CommReceiveStatus::Timeout:
        // 没数据是常态，不报错
        m_lastError.clear();
        return ToolResult::ToolOk;

    case CommReceiveStatus::Closed:
    case CommReceiveStatus::NotOpen:
    case CommReceiveStatus::Error:
    default:
        m_lastError = error.toStdString();
        VFL_WARN("comm") << "receive failed on " << m_channelId << ": " << m_lastError;
        return ToolResult::ToolError;
    }
}

void CommReceiveTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void CommReceiveTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string CommReceiveTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["channelId"] = fromUtf8(m_channelId);
    o["timeoutMs"] = m_timeoutMs;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void CommReceiveTool::LoadParamsFromJson(const std::string& json)
{
    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_channelId = o.value("channelId").toString().toStdString();
    m_timeoutMs = o.value("timeoutMs").toInt(0);
}

VF_REGISTER_TOOL_ICON(CommReceiveTool, "CommReceiveTool", "通信接收", "通信", "comm-receive");
