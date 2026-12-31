#include "EditorToolHost.h"

#include <QUuid>

#include <opencv2/core.hpp>

#include "FrameToolBase.h"
#include "Plane3D.h"
#include "PointCloud.h"
#include "RecordStore.h"
#include "TaskItem.h"
#include "Graph/NodeTerminals.h"
#include "Graph/ToolBlock.h"
#include "ToolFactory.h"
#include "Graph/TaskGraph.h"

namespace {

// 记录值的文本形式（终端页「值」列）：格式与 2D/3D 面板原有显示保持一致
QString formatRecordValue(const NodeData& data)
{
    if (!data.has_value())
        return QString();
    if (const auto* c = std::any_cast<FPointCloudPtr>(&data))
        return (!c || !*c || (*c)->empty()) ? QString::fromUtf8("空点云")
                                            : QString::fromUtf8("%1 点").arg(qulonglong((*c)->size()));
    if (const auto* p = std::any_cast<FPlane3DPtr>(&data))
    {
        if (!p || !*p)
            return QString::fromUtf8("空平面");
        return QString::fromUtf8("n=(%1, %2, %3) d=%4")
            .arg((*p)->nx, 0, 'f', 3).arg((*p)->ny, 0, 'f', 3).arg((*p)->nz, 0, 'f', 3)
            .arg((*p)->offset, 0, 'f', 4);
    }
    if (const auto* m = std::any_cast<cv::Mat>(&data))
        return (m && !m->empty())
                   ? QString::fromUtf8("%1×%2 · %3ch").arg(m->cols).arg(m->rows).arg(m->channels())
                   : QString::fromUtf8("空图像");
    if (const auto* d = std::any_cast<double>(&data))
        return QString::number(*d, 'f', 4);
    if (const auto* i = std::any_cast<int>(&data))
        return QString::number(*i);
    if (const auto* b = std::any_cast<bool>(&data))
        return *b ? QStringLiteral("true") : QStringLiteral("false");
    if (const auto* s = std::any_cast<std::string>(&data))
        return QString::fromStdString(*s);
    return QStringLiteral("—");
}

} // namespace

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

    // 试运行记录：写进 RecordStore 并标记 preview（面板关闭时确定提交 / 取消回滚）
    if (r == ToolResult::ToolOk)
        writePreviewRecord(inputs, m_outputs);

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
    GraphNodeData* n = node();
    if (!n)
        return std::string();

    // idOrName 可能是稳定键（id）也可能是终端名（name）
    QString name = QString::fromStdString(idOrName);
    for (const FTerminal& t : nodeTerminals(*n))
        if (terminalKeyOf(t) == idOrName)
        {
            name = QString::fromStdString(t.name);
            break;
        }

    if (FRecordPtr rec = RecordStore::instance().terminalRecord(m_nodeId.toStdString(),
                                                                name.toStdString()))
        return formatRecordValue(rec->value).toStdString();

    // Record 里还没有该终端（尚未运行）：ToolBlock 用户终端的常量值兜底
    for (const ExtraTerminal& e : n->portConfig.extraTerminals)
        if (e.id == name || e.name == name)
            return e.value.toStdString();
    return std::string();
}

std::string EditorToolHost::recordPath(const std::string& pinName) const
{
    const QString prefix = recordPrefix();
    if (prefix.isEmpty() || pinName.empty())
        return std::string();
    return (prefix + QLatin1Char('.') + QString::fromStdString(pinName)).toStdString();
}

QString EditorToolHost::recordPrefix() const
{
    if (!m_task)
        return QString();
    GraphNodeData* n = node();
    if (!n)
        return QString();
    QString title = n->title;
    if (title.isEmpty())
        title = n->tool ? QString::fromStdString(n->tool->ToolName()) : n->id;
    const QString block = m_task->taskName();
    return block.isEmpty() ? title : (block + QLatin1Char('.') + title);
}

void EditorToolHost::writePreviewRecord(const std::map<std::string, NodeData>& inputs,
                                        const std::map<std::string, NodeData>& outputs)
{
    GraphNodeData* n = node();
    if (!n)
        return;
    const QString prefix = recordPrefix();
    if (prefix.isEmpty())
        return;

    const std::vector<FTerminal> ports = nodeTerminals(*n);
    const auto typeOf = [&ports](bool isInput, const std::string& name) -> PinType {
        for (const FTerminal& t : ports)
            if (t.isInput == isInput && t.name == name)
                return t.type;
        return PinType::Any;
    };

    // 输入：带值 + 上游记录指针（有连线时）
    std::vector<RecordInput> recIns;
    recIns.reserve(inputs.size());
    for (const auto& kv : inputs)
    {
        RecordInput ri;
        ri.name = kv.first;
        ri.type = typeOf(true, kv.first);
        ri.value = kv.second;
        if (m_task)
        {
            const GraphEdgeData* edge = m_task->graph().inputEdge(
                m_nodeId, QString::fromStdString(kv.first));
            if (edge)
                ri.src = RecordStore::instance().terminalRecord(edge->fromNode.toStdString(),
                                                                edge->fromPin.toStdString());
        }
        recIns.push_back(ri);
    }

    std::vector<RecordOutput> recOuts;
    recOuts.reserve(outputs.size());
    for (const auto& kv : outputs)
    {
        RecordOutput ro;
        ro.name = kv.first;
        ro.type = typeOf(false, kv.first);
        ro.value = kv.second;
        recOuts.push_back(ro);
    }

    const FrameToolBase* tool = m_editTool;
    const std::function<bool(const std::string&)> byRef = [tool](const std::string& pin) {
        return tool && tool->outputByReference(pin);
    };

    RecordStore::instance().nodeRan(m_nodeId.toStdString(), prefix.toStdString(),
                                    recIns, recOuts, byRef, /*preview*/true);
}

void EditorToolHost::commitRecords()
{
    RecordStore::instance().commit(m_nodeId.toStdString());
}

void EditorToolHost::restoreRecords()
{
    RecordStore::instance().restore(m_nodeId.toStdString());
}
