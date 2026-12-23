#include "ScriptTool.h"
#include "FrameToolPlugin.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QString>

#include <sstream>

namespace {

std::vector<std::string> splitList(const std::string& spec)
{
    std::vector<std::string> out;
    std::string cur;
    std::istringstream ss(spec);
    while (std::getline(ss, cur, ','))
    {
        // 去掉首尾空白
        const auto first = cur.find_first_not_of(" \t");
        if (first == std::string::npos)
            continue;
        const auto last = cur.find_last_not_of(" \t");
        out.push_back(cur.substr(first, last - first + 1));
    }
    return out;
}

// 宿主可执行文件：<exe目录>/Bin/ScriptHost/ScriptHost.dll
QString hostDllPath()
{
    return QCoreApplication::applicationDirPath() + QStringLiteral("/Bin/ScriptHost/ScriptHost.dll");
}

} // namespace

ScriptTool::ScriptTool() = default;

ScriptTool::~ScriptTool()
{
    stopHost();
}

std::string ScriptTool::ToolName()
{
    return "ScriptTool";
}

std::vector<std::string> ScriptTool::splitSpec(const std::string& spec) const
{
    return splitList(spec);
}

void ScriptTool::GetTerminals(std::vector<FTerminal>& terminals) const
{
    // 输入/输出终端由参数里的名字列表决定，全部按 Double 处理
    for (const std::string& name : splitList(m_inputs))
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Double;
        t.isInput = true;
        t.optional = true;
        terminals.push_back(t);
    }
    for (const std::string& name : splitList(m_outputs))
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Double;
        t.isInput = false;
        terminals.push_back(t);
    }
}

void ScriptTool::stopHost()
{
    if (!m_host)
        return;
    if (m_host->state() != QProcess::NotRunning)
    {
        m_host->kill();
        m_host->waitForFinished(1000);
    }
    m_host.reset();
}

bool ScriptTool::ensureHost()
{
    if (m_host && m_host->state() == QProcess::Running)
        return true;

    const QString dll = hostDllPath();
    if (!QFile::exists(dll))
    {
        m_lastError = "找不到脚本宿主：" + dll.toStdString()
            + "（需要先执行 dotnet publish，见 doc/script-tool.md）";
        return false;
    }

    m_host = std::make_unique<QProcess>();
    m_host->setProgram(QStringLiteral("dotnet"));
    m_host->setArguments({ dll });
    m_host->setProcessChannelMode(QProcess::SeparateChannels);
    m_host->start();
    if (!m_host->waitForStarted(5000))
    {
        m_lastError = "脚本宿主启动失败：" + m_host->errorString().toStdString();
        m_host.reset();
        return false;
    }

    // 等就绪握手
    if (!m_host->waitForReadyRead(m_timeoutMs))
    {
        m_lastError = "脚本宿主未响应（等待就绪超时）";
        stopHost();
        return false;
    }
    const QByteArray ready = m_host->readLine().trimmed();
    if (!ready.contains("\"ready\":true"))
    {
        m_lastError = "脚本宿主就绪消息异常：" + ready.toStdString();
        stopHost();
        return false;
    }
    return true;
}

ToolResult ScriptTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult ScriptTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_lastError.clear();

    // 脚本内容优先用工具里存的那份；为空时兼容旧工程（从 sourcePath 读一次）
    QString code = QString::fromStdString(m_code);
    if (code.trimmed().isEmpty() && !m_sourcePath.empty())
    {
        QFile f(QString::fromStdString(m_sourcePath));
        if (f.open(QIODevice::ReadOnly))
        {
            code = QString::fromUtf8(f.readAll());
            f.close();
            m_code = code.toStdString(); // 读进来就留着，下次不必再读文件
        }
    }

    if (code.trimmed().isEmpty())
    {
        m_lastError = "脚本内容为空，请打开脚本编辑器编写";
        return ToolResult::ToolError;
    }

    // 组装输入（只取数值终端）
    QJsonObject inputsObj;
    for (const auto& kv : in)
    {
        if (const auto* d = std::any_cast<double>(&kv.second))
            inputsObj[QString::fromStdString(kv.first)] = *d;
        else if (const auto* i = std::any_cast<int>(&kv.second))
            inputsObj[QString::fromStdString(kv.first)] = static_cast<double>(*i);
        else if (const auto* b = std::any_cast<bool>(&kv.second))
            inputsObj[QString::fromStdString(kv.first)] = *b ? 1.0 : 0.0;
    }

    QJsonObject req;
    req["cmd"] = QStringLiteral("run");
    req["code"] = code;
    req["inputs"] = inputsObj;

    const QByteArray payload = QJsonDocument(req).toJson(QJsonDocument::Compact) + "\n";

    // 宿主异常就重启一次再试
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        if (!ensureHost())
            return ToolResult::ToolError;

        m_host->write(payload);
        if (!m_host->waitForBytesWritten(m_timeoutMs))
        {
            m_lastError = "向脚本宿主写入失败";
            stopHost();
            continue;
        }

        if (!m_host->waitForReadyRead(m_timeoutMs))
        {
            // 超时：多半是脚本死循环，杀掉进程避免卡住产线
            m_lastError = "脚本执行超时（" + std::to_string(m_timeoutMs) + " ms），宿主已重启";
            stopHost();
            continue;
        }

        const QByteArray line = m_host->readLine().trimmed();
        if (line.isEmpty())
        {
            m_lastError = "脚本宿主没有返回结果";
            stopHost();
            continue;
        }

        const QJsonObject resp = QJsonDocument::fromJson(line).object();
        if (resp.isEmpty())
        {
            m_lastError = "脚本宿主返回的内容无法解析：" + line.left(120).toStdString();
            stopHost();
            continue;
        }

        if (!resp.value("ok").toBool(false))
        {
            m_lastError = resp.value("error").toString().toStdString();
            return ToolResult::ToolError; // 脚本自身错误：宿主还活着，不重启
        }

        const QJsonObject outs = resp.value("outputs").toObject();
        for (auto it = outs.constBegin(); it != outs.constEnd(); ++it)
            out[it.key().toStdString()] = it.value().toDouble();

        return ToolResult::ToolOk;
    }

    return ToolResult::ToolError;
}

void ScriptTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void ScriptTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string ScriptTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["code"] = QString::fromStdString(m_code);
    o["sourcePath"] = QString::fromStdString(m_sourcePath);
    o["inputs"] = QString::fromStdString(m_inputs);
    o["outputs"] = QString::fromStdString(m_outputs);
    o["timeoutMs"] = m_timeoutMs;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void ScriptTool::LoadParamsFromJson(const std::string& json)
{
    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_code = o["code"].toString(QString::fromStdString(m_code)).toStdString();
    m_sourcePath = o["sourcePath"].toString(QString::fromStdString(m_sourcePath)).toStdString();
    // 旧工程只有 scriptPath：当作来源文件，执行时会读一次并缓存进 m_code
    if (m_code.empty() && o.contains("scriptPath"))
        m_sourcePath = o["scriptPath"].toString().toStdString();
    m_inputs = o["inputs"].toString(QString::fromStdString(m_inputs)).toStdString();
    m_outputs = o["outputs"].toString(QString::fromStdString(m_outputs)).toStdString();
    m_timeoutMs = o["timeoutMs"].toInt(m_timeoutMs);
}

VF_REGISTER_TOOL_ICON(ScriptTool, "ScriptTool", "C# 脚本", "逻辑", "script");
