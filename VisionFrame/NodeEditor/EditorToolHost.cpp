#include "EditorToolHost.h"

#include <QUuid>

#include "TaskItem.h"
#include "Graph/NodeTerminals.h"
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

    // 终端集合统一由 NodeTerminals 产出（工具声明 + 用户自定义，已过滤隐藏项）
    const std::vector<FTerminal> ports = nodeTerminals(*node);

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
    if (!n || (!n->tool && !n->subGraph))
        return out;

    for (const FTerminal& p : nodeTerminals(*n))
    {
        PortInfo info;
        info.id = terminalKeyOf(p);
        info.name = p.name;
        info.label = portDisplayName(p, n->portConfig).toStdString();
        info.description = p.description;
        info.type = static_cast<int>(p.type);
        info.isInput = p.isInput;
        info.optional = p.optional;
        info.removed = false;
        info.visible = true;
        info.owner = p.owner.empty() ? std::string("tool") : p.owner;
        out.push_back(info);
    }
    return out;
}

std::vector<PortInfo> EditorToolHost::allPorts() const
{
    GraphNodeData* n = node();
    if (!n)
        return {};
    return collectAllPorts(*n);
}

bool EditorToolHost::setPortRemoved(const std::string& pinName, bool removed)
{
    // 旧接口保留为 shim：等价于 setTerminalVisible(pinName, !removed)
    return setTerminalVisible(pinName, !removed);
}

bool EditorToolHost::addExtraPort(const std::string& pinName, int pinType)
{
    // 旧接口保留为 shim：转成 TerminalOp::Add（名称留空则自动取 D0/D1/...）
    std::string name = pinName;
    if (name.empty())
    {
        GraphNodeData* n = node();
        if (!n)
            return false;
        const QString auto1 = addExtraTerminal(*n, pinType);
        if (auto1.isEmpty())
            return false;
        notifyTerminalsChanged();
        return true;
    }
    return addTerminal(name, pinType, true, std::string(), nullptr);
}

bool EditorToolHost::renamePort(const std::string& pinName, const std::string& label)
{
    // 旧接口保留为 shim
    return renameTerminal(pinName, label);
}

bool EditorToolHost::supportsCustomPorts() const
{
    // 旧接口：等价 supportsUserTerminals()（只有 ToolBlock 允许自定义终端）
    return supportsUserTerminals();
}

// =============================================================================
// 终端模型 v2
// =============================================================================

std::vector<PortInfo> EditorToolHost::terminals() const
{
    GraphNodeData* n = node();
    if (!n || (!n->tool && !n->subGraph))
        return {};
    return collectAllPorts(*n);
}

bool EditorToolHost::supportsUserTerminals() const
{
    GraphNodeData* n = node();
    return n && n->subGraph != nullptr;
}

void EditorToolHost::setTerminalsChangedCallback(std::function<void(const std::string&)> cb)
{
    m_terminalsChangedCb = std::move(cb);
}

void EditorToolHost::notifyTerminalsChanged()
{
    // 终端集合变过：先通知旧回调（面板侧），再通知宿主注入的 terminalsChanged 回调
    if (m_onTerminalsChanged)
        m_onTerminalsChanged();
    if (m_terminalsChangedCb)
        m_terminalsChangedCb(m_nodeId.toStdString());
}

bool EditorToolHost::applyTerminalOp(const TerminalOp& op)
{
    m_terminalError.clear();
    GraphNodeData* n = node();
    if (!n)
    {
        m_terminalError = "节点不存在";
        return false;
    }
    // 防呆：老工程/新节点可能还没归一化，操作前先补一次（幂等）
    normalizePortConfig(*n);

    NodeTerminalStore store(m_task->graph(), m_nodeId.toStdString());
    std::string why;
    if (!store.apply(op, &why))
    {
        m_terminalError = why.empty() ? std::string("终端操作失败") : why;
        return false;
    }
    notifyTerminalsChanged();
    return true;
}

bool EditorToolHost::setTerminalVisible(const std::string& idOrName, bool visible)
{
    TerminalOp op;
    op.kind = visible ? TerminalOpKind::Show : TerminalOpKind::Hide;
    op.id = idOrName;
    op.name = idOrName;
    return applyTerminalOp(op);
}

bool EditorToolHost::renameTerminal(const std::string& idOrName, const std::string& label)
{
    TerminalOp op;
    op.kind = TerminalOpKind::Rename;
    op.id = idOrName;
    op.name = idOrName;
    op.text = label;
    return applyTerminalOp(op);
}

bool EditorToolHost::setTerminalType(const std::string& idOrName, int type)
{
    TerminalOp op;
    op.kind = TerminalOpKind::SetType;
    op.id = idOrName;
    op.name = idOrName;
    op.type = type;
    return applyTerminalOp(op);
}

bool EditorToolHost::setTerminalValue(const std::string& idOrName, const std::string& text)
{
    TerminalOp op;
    op.kind = TerminalOpKind::SetValue;
    op.id = idOrName;
    op.name = idOrName;
    op.text = text;
    return applyTerminalOp(op);
}

bool EditorToolHost::addTerminal(const std::string& name, int type, bool isInput,
                                 const std::string& description, std::string* idOut)
{
    TerminalOp op;
    op.kind = TerminalOpKind::Add;
    op.name = name;
    op.type = type;
    op.isInput = isInput;
    op.text = description;

    m_terminalError.clear();
    GraphNodeData* n = node();
    if (!n)
    {
        m_terminalError = "节点不存在";
        return false;
    }
    normalizePortConfig(*n);

    NodeTerminalStore store(m_task->graph(), m_nodeId.toStdString());
    std::string why;
    TerminalRecord rec;
    if (!TerminalOps::apply(store, op, &why))
    {
        m_terminalError = why.empty() ? std::string("新增终端失败") : why;
        return false;
    }
    if (idOut)
        *idOut = rec.id;
    notifyTerminalsChanged();
    return true;
}

bool EditorToolHost::removeTerminal(const std::string& idOrName)
{
    TerminalOp op;
    op.kind = TerminalOpKind::Remove;
    op.id = idOrName;
    op.name = idOrName;
    return applyTerminalOp(op);
}

std::string EditorToolHost::recordValue(const std::string& idOrName) const
{
    // Record 体系（批次 C）接入前：只有 ToolBlock 用户终端的常量值可读
    GraphNodeData* n = node();
    if (!n)
        return std::string();
    const QString key = QString::fromStdString(idOrName);
    for (const ExtraTerminal& e : n->portConfig.extraTerminals)
        if (e.id == key || e.name == key)
            return e.value.toStdString();
    return std::string();
}
