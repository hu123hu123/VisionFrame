#include "EditorToolHost.h"

#include "TaskItem.h"
#include "Graph/ToolBlock.h"
#include "ToolFactory.h"
#include "Graph/TaskGraph.h"

EditorToolHost::EditorToolHost(TaskItem* task, const QString& nodeId, FrameToolBase* editTool,
                               std::function<void()> onTerminalsChanged)
    : m_task(task)
    , m_nodeId(nodeId)
    , m_editTool(editTool)
    , m_onTerminalsChanged(std::move(onTerminalsChanged))
{
}

std::map<std::string, NodeData> EditorToolHost::collectInputs(bool* complete)
{
    std::map<std::string, NodeData> inputs;
    if (complete)
        *complete = true;
    if (!m_task)
    {
        if (complete)
            *complete = false;
        return inputs;
    }

    TaskGraph& graph = m_task->graph();
    GraphNodeData* node = graph.findNode(m_nodeId);
    if (!node || !m_editTool)
    {
        if (complete)
            *complete = false;
        return inputs;
    }

    const std::vector<FTerminal> ports = effectivePorts(m_editTool, node->portConfig);

    for (const FTerminal& p : ports)
    {
        if (!p.isInput)
            continue;

        const GraphEdgeData* edge = graph.inputEdge(m_nodeId, QString::fromStdString(p.name));
        if (!edge)
        {
            if (!p.optional && complete)
                *complete = false;
            continue;
        }

        std::map<std::string, NodeData> upstream;
        m_task->snapshotNodeOutputs(edge->fromNode, upstream);
        auto it = upstream.find(edge->fromPin.toStdString());
        if (it == upstream.end())
        {
            if (!p.optional && complete)
                *complete = false;
            continue;
        }
        inputs[p.name] = it->second;
    }

    return inputs;
}

bool EditorToolHost::fetchInput(const std::string& pinName, NodeData* out)
{
    if (!out || !m_task)
        return false;

    TaskGraph& graph = m_task->graph();
    const GraphEdgeData* edge = graph.inputEdge(m_nodeId, QString::fromStdString(pinName));
    if (!edge)
        return false;

    std::map<std::string, NodeData> upstream;
    m_task->snapshotNodeOutputs(edge->fromNode, upstream);
    auto it = upstream.find(edge->fromPin.toStdString());
    if (it == upstream.end())
        return false;

    *out = it->second;
    return true;
}

bool EditorToolHost::inputsReady()
{
    bool complete = false;
    collectInputs(&complete);
    return complete;
}

ToolResult EditorToolHost::runOnce()
{
    m_error.clear();
    if (!m_task)
    {
        m_error = "任务不可用";
        return ToolResult::ToolError;
    }
    if (m_task->isRunning())
    {
        m_error = "任务正在运行，请先停止任务再执行";
        return ToolResult::ToolError;
    }

    bool complete = false;
    const std::map<std::string, NodeData> inputs = collectInputs(&complete);

    // 用编辑副本执行：不碰执行线程的实例，也不写执行数据缓存
    std::map<std::string, NodeData> outputs;
    const ToolResult r = m_editTool ? m_editTool->execute(inputs, outputs)
                                    : ToolResult::ToolError;
    m_outputs = std::move(outputs);

    if (r == ToolResult::ToolError)
        m_error = complete ? "执行失败（工具返回错误）" : "输入缺失：请先把图像输入终端连到上游并运行";
    return r;
}

bool EditorToolHost::fetchOutput(const std::string& pinName, NodeData* out)
{
    if (!out)
        return false;
    auto it = m_outputs.find(pinName);
    if (it == m_outputs.end())
        return false;
    *out = it->second;
    return true;
}

ToolResult EditorToolHost::runUpstream()
{
    m_error.clear();
    if (!m_task)
    {
        m_error = "任务不可用";
        return ToolResult::ToolError;
    }
    if (m_task->isRunning())
    {
        m_error = "任务正在运行，请先停止任务再执行";
        return ToolResult::ToolError;
    }

    const ToolResult r = m_task->runChainUpTo(m_nodeId);
    if (r == ToolResult::ToolError)
        m_error = "上游链路执行失败，请检查连线与上游工具参数";
    return r;
}

GraphNodeData* EditorToolHost::node() const
{
    if (!m_task)
        return nullptr;
    return m_task->graph().findNode(m_nodeId);
}

std::vector<PortInfo> EditorToolHost::ports() const
{
    std::vector<PortInfo> out;
    GraphNodeData* n = node();
    if (!n || !n->tool)
        return out;

    for (const FTerminal& p : nodeTerminals(*n))
    {
        PortInfo info;
        info.name = p.name;
        info.label = portDisplayName(QString::fromStdString(p.name), n->portConfig).toStdString();
        info.type = static_cast<int>(p.type);
        info.isInput = p.isInput;
        info.optional = p.optional;
        info.removed = false;
        out.push_back(info);
    }
    return out;
}

std::vector<PortInfo> EditorToolHost::allPorts() const
{
    std::vector<PortInfo> out;
    GraphNodeData* n = node();
    if (!n || !n->tool)
        return out;

    // 工具声明的全量终端，标注哪些被删了
    std::vector<FTerminal> base;
    n->tool->GetTerminals(base);
    for (const FTerminal& p : base)
    {
        PortInfo info;
        info.name = p.name;
        info.label = portDisplayName(QString::fromStdString(p.name), n->portConfig).toStdString();
        info.type = static_cast<int>(p.type);
        info.isInput = p.isInput;
        info.optional = p.optional;
        info.removed = !isTerminalShown(p, n->portConfig);
        out.push_back(info);
    }

    // 追加的自定义终端
    for (const ExtraPort& e : n->portConfig.extra)
    {
        PortInfo info;
        info.name = e.name.toStdString();
        info.label = portDisplayName(e.name, n->portConfig).toStdString();
        info.type = e.type;
        info.isInput = e.isInput;
        info.optional = true;
        info.removed = false;
        out.push_back(info);
    }
    return out;
}

bool EditorToolHost::setPortRemoved(const std::string& pinName, bool removed)
{
    GraphNodeData* n = node();
    if (!n)
        return false;
    return setNodeTerminalRemoved(*n, QString::fromStdString(pinName), removed);
}

bool EditorToolHost::addExtraPort(const std::string& pinName, int pinType)
{
    GraphNodeData* n = node();
    if (!n || !n->tool)
        return false;

    // 给了名字就按名字加（要查重），没给就自动取 D0/D1/...
    if (pinName.empty())
        return !addExtraTerminal(*n, pinType).isEmpty();

    const QString name = QString::fromStdString(pinName);
    std::vector<FTerminal> base;
    n->tool->GetTerminals(base);
    for (const FTerminal& p : base)
        if (QString::fromStdString(p.name) == name)
            return false;
    for (const ExtraPort& e : n->portConfig.extra)
        if (e.name == name)
            return false;

    ExtraPort e;
    e.name = name;
    e.label = name;
    e.type = pinType;
    e.isInput = true;
    n->portConfig.extra.append(e);
    return true;
}

bool EditorToolHost::renamePort(const std::string& pinName, const std::string& label)
{
    GraphNodeData* n = node();
    if (!n)
        return false;

    const QString pin = QString::fromStdString(pinName);

    // 自定义终端直接改 label
    for (ExtraPort& e : n->portConfig.extra)
        if (e.name == pin)
        {
            e.label = QString::fromStdString(label);
            return true;
        }

    n->portConfig.labels.insert(pin, QString::fromStdString(label));
    return true;
}

bool EditorToolHost::supportsCustomPorts() const
{
    // 所有工具都允许追加基础数据终端（用户可在终端页/右键菜单里加）
    return node() != nullptr;
}
