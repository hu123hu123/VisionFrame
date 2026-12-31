#include "Graph/NodeTerminals.h"

#include <QUuid>

#include <algorithm>

#include "Graph/PortConfig.h"
#include "Graph/TaskGraph.h"
#include "Graph/ToolBlock.h"
#include "ToolEditorHost.h" // PortInfo（collectAllPorts 返回）

namespace
{

// 用户自定义终端 → FTerminal（owner="block"，可增删改类型）
FTerminal makeUserTerminal(const ExtraTerminal& e)
{
    FTerminal t;
    t.id = e.id.toStdString();
    t.name = e.name.toStdString();
    if (t.id.empty())
        t.id = t.name;
    t.label = e.label.toStdString();
    t.description = e.description.toStdString();
    t.type = static_cast<PinType>(e.type);
    t.isInput = e.isInput;
    t.optional = true; // 自定义终端一律可缺省，避免把流程卡死
    t.visibleByDefault = true; // 用户主动加的终端默认就显示（可否显示由 hiddenIds 决定）
    t.owner = "block";
    return t;
}

} // namespace

std::vector<FTerminal> allNodeTerminals(const GraphNodeData& node)
{
    std::vector<FTerminal> out;

    // 1) 自动部分：容器按子图推导，普通工具按 GetTerminals()
    if (node.subGraph)
    {
        out = blockPortsAll(node);
    }
    else if (node.tool)
    {
        node.tool->GetTerminals(out);
        for (FTerminal& t : out)
        {
            if (t.id.empty())
                t.id = t.name;
            t.owner = "tool";
        }
    }

    // 2) 用户自定义终端：重名时用户定义优先（替换掉同名的自动终端）
    for (const ExtraTerminal& e : node.portConfig.extraTerminals)
    {
        if (e.name.isEmpty())
            continue;
        const FTerminal ut = makeUserTerminal(e);
        auto it = std::find_if(out.begin(), out.end(), [&ut](const FTerminal& t) {
            return t.name == ut.name;
        });
        if (it != out.end())
            *it = ut;
        else
            out.push_back(ut);
    }
    return out;
}

std::vector<FTerminal> buildNodeTerminals(const GraphNodeData& node)
{
    std::vector<FTerminal> out;
    for (const FTerminal& t : allNodeTerminals(node))
        if (isTerminalShown(t, node.portConfig))
            out.push_back(t);
    return out;
}

// =============================================================================
// NodeTerminalStore：TerminalOp → GraphNodeData/PortConfig
// =============================================================================

NodeTerminalStore::NodeTerminalStore(TaskGraph& graph, const std::string& nodeId)
    : m_graph(&graph)
    , m_nodeId(nodeId)
{
}

GraphNodeData* NodeTerminalStore::node() const
{
    if (!m_graph)
        return nullptr;
    return m_graph->findNode(QString::fromStdString(m_nodeId));
}

std::vector<TerminalRecord> NodeTerminalStore::terminals() const
{
    std::vector<TerminalRecord> out;
    const GraphNodeData* n = node();
    if (!n)
        return out;

    for (const PortInfo& p : collectAllPorts(*n))
    {
        TerminalRecord r;
        r.id = p.id;
        r.name = p.name;
        r.label = p.label;
        r.description = p.description;
        r.type = p.type;
        r.isInput = p.isInput;
        r.optional = p.optional;
        r.visible = p.visible;
        r.owner = p.owner;
        out.push_back(r);
    }
    return out;
}

bool NodeTerminalStore::supportsUserTerminals() const
{
    const GraphNodeData* n = node();
    return n && n->subGraph != nullptr; // 只有 ToolBlock 容器允许自定义终端
}

bool NodeTerminalStore::apply(const TerminalOp& op, std::string* why)
{
    return TerminalOps::apply(*this, op, why);
}

namespace
{

// 在自定义终端里按 id 或 name 定位，返回下标（-1 = 没找到）
int findExtraIndex(const PortConfig& cfg, const QString& key)
{
    for (int i = 0; i < cfg.extraTerminals.size(); ++i)
    {
        const ExtraTerminal& e = cfg.extraTerminals[i];
        if (e.id == key || e.name == key)
            return i;
    }
    return -1;
}

// 目标终端的稳定键：先按 id 找，再按 name 找；都找不到返回空
QString resolveKey(const GraphNodeData& node, const std::string& id, const std::string& name)
{
    const std::vector<FTerminal> all = allNodeTerminals(node);
    if (!id.empty())
        for (const FTerminal& t : all)
            if (terminalKeyOf(t) == id || (t.id.empty() && t.name == id))
                return terminalKey(t);
    if (!name.empty())
        for (const FTerminal& t : all)
            if (t.name == name)
                return terminalKey(t);
    return QString();
}

} // namespace

bool NodeTerminalStore::applyRaw(const TerminalOp& op, TerminalRecord* out, std::string* why)
{
    // 只有 Show/Hide/Rename/Reset 对普通工具可用，其余由 TerminalOps 先行拦截
    GraphNodeData* n = node();
    if (!n)
    {
        if (why)
            *why = "节点不存在";
        return false;
    }

    PortConfig& cfg = n->portConfig;

    switch (op.kind)
    {
    case TerminalOpKind::Show:
    case TerminalOpKind::Hide:
    {
        const QString key = resolveKey(*n, op.id, op.name);
        if (key.isEmpty())
        {
            if (why)
                *why = "终端不存在";
            return false;
        }
        // 默认显示的终端用 hiddenIds 表达「隐藏」，默认隐藏的终端用 shownIds 表达「显示」
        // （两条规则互不依赖，见 isTerminalShown）。
        bool byDefault = true;
        for (const FTerminal& t : allNodeTerminals(*n))
            if (terminalKey(t) == key)
            {
                byDefault = t.visibleByDefault;
                break;
            }
        if (op.kind == TerminalOpKind::Hide)
        {
            if (!cfg.hiddenIds.contains(key))
                cfg.hiddenIds.append(key);
            cfg.shownIds.removeAll(key);
        }
        else
        {
            cfg.hiddenIds.removeAll(key);
            if (!byDefault && !cfg.shownIds.contains(key))
                cfg.shownIds.append(key);
        }
        break;
    }

    case TerminalOpKind::Rename:
    {
        const QString key = resolveKey(*n, op.id, op.name);
        if (key.isEmpty())
        {
            if (why)
                *why = "终端不存在";
            return false;
        }
        const QString text = QString::fromStdString(op.text).trimmed();
        const int idx = findExtraIndex(cfg, key);
        if (idx >= 0)
        {
            // 用户自定义终端：显示名存在终端本体上，同时同步一份到 labels
            ExtraTerminal& e = cfg.extraTerminals[idx];
            e.label = text.isEmpty() ? e.name : text;
            if (e.label == e.name)
                cfg.labels.remove(e.id);
            else
                cfg.labels.insert(e.id, e.label);
        }
        else if (text.isEmpty())
        {
            cfg.labels.remove(key); // 清空 = 恢复原名
        }
        else
        {
            cfg.labels.insert(key, text);
        }
        break;
    }

    case TerminalOpKind::Add:
    {
        if (!n->subGraph)
        {
            if (why)
                *why = "只有 ToolBlock 容器可以新增终端";
            return false;
        }
        ExtraTerminal e;
        e.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        e.name = QString::fromStdString(op.name);
        e.label = e.name;
        e.description = QString::fromStdString(op.text);
        e.type = op.type;
        e.isInput = op.isInput;
        cfg.extraTerminals.append(e);
        if (out)
        {
            *out = TerminalRecord();
            out->id = e.id.toStdString();
            out->name = e.name.toStdString();
            out->label = e.label.toStdString();
            out->description = e.description.toStdString();
            out->type = e.type;
            out->isInput = e.isInput;
            out->optional = true;
            out->visible = true;
            out->owner = "block";
        }
        return true;
    }

    case TerminalOpKind::Remove:
    {
        const QString key = resolveKey(*n, op.id, op.name);
        const int idx = key.isEmpty() ? -1 : findExtraIndex(cfg, key);
        if (idx < 0)
        {
            if (why)
                *why = "只有用户自定义终端可以删除";
            return false;
        }
        cfg.hiddenIds.removeAll(cfg.extraTerminals[idx].id);
        cfg.shownIds.removeAll(cfg.extraTerminals[idx].id); // 与 Hidden 侧对称，避免残留 id 复用到新终端
        cfg.labels.remove(cfg.extraTerminals[idx].id);
        cfg.extraTerminals.remove(idx);
        break;
    }

    case TerminalOpKind::SetType:
    {
        const QString key = resolveKey(*n, op.id, op.name);
        const int idx = key.isEmpty() ? -1 : findExtraIndex(cfg, key);
        if (idx < 0)
        {
            if (why)
                *why = "只有用户自定义终端可以改类型";
            return false;
        }
        cfg.extraTerminals[idx].type = op.type;
        break;
    }

    case TerminalOpKind::SetValue:
    {
        const QString key = resolveKey(*n, op.id, op.name);
        const int idx = key.isEmpty() ? -1 : findExtraIndex(cfg, key);
        if (idx < 0)
        {
            if (why)
                *why = "只有用户自定义终端可以设置值";
            return false;
        }
        cfg.extraTerminals[idx].value = QString::fromStdString(op.text);
        break;
    }

    case TerminalOpKind::Reset:
    {
        n->portConfig = PortConfig{};
        normalizePortConfig(*n);
        return true;
    }
    }

    return true;
}
