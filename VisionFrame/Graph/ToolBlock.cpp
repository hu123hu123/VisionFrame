#include "Graph/ToolBlock.h"

#include <QSet>

#include <algorithm>

#include "Graph/NodeTerminals.h"

bool isToolBlock(const GraphNodeData& node)
{
    return node.subGraph != nullptr;
}

namespace {

// 对外终端名的唯一化：同一标题下同名的终端补 #2、#3
QString uniqueName(QString base, QSet<QString>& used)
{
    QString name = base;
    int n = 2;
    while (used.contains(name))
        name = QStringLiteral("%1#%2").arg(base).arg(n++);
    used.insert(name);
    return name;
}

// 内部实现：推导容器终端并给出映射，可递归（容器里套容器）
struct Derived
{
    std::vector<FTerminal> ports;
    std::vector<BlockPortBinding> bindings;
};

Derived derive(const TaskGraph& g)
{
    Derived d;

    // 子图里已被连线占用的终端（"nodeId.pin"）
    QSet<QString> wiredInputs;
    QSet<QString> wiredOutputs;
    for (const GraphEdgeData& e : g.edges)
    {
        wiredInputs.insert(e.toNode + QLatin1Char('.') + e.toPin);
        wiredOutputs.insert(e.fromNode + QLatin1Char('.') + e.fromPin);
    }

    QSet<QString> usedNames;
    for (const GraphNodeData& n : g.nodes)
    {
        if (!n.tool && !n.subGraph)
            continue;

        const QString title = n.title.isEmpty() ? n.id : n.title;
        for (const FTerminal& t : nodeTerminals(n))
        {
            const QString pin = QString::fromStdString(t.name);
            const QString key = n.id + QLatin1Char('.') + pin;

            const bool exposed = t.isInput ? !wiredInputs.contains(key) : !wiredOutputs.contains(key);
            if (!exposed)
                continue;

            FTerminal bt = t;
            bt.optional = true; // 容器对外终端一律可缺省
            bt.visibleByDefault = true;
            bt.name = uniqueName(QStringLiteral("%1.%2").arg(title, pin), usedNames).toStdString();
            bt.id = bt.name;      // 容器终端的稳定键 = 对外终端名（唯一）
            bt.label.clear();     // 显示名由容器的 portConfig.labels 决定，不继承子节点改名
            bt.owner = "tool";    // 推导出来的终端只读：只能隐藏/改名，不能删/改类型

            BlockPortBinding b;
            b.terminalName = bt.name;
            b.nodeId = n.id;
            b.pinName = pin;
            b.isInput = t.isInput;

            d.ports.push_back(bt);
            d.bindings.push_back(b);
        }
    }
    return d;
}

} // namespace

std::vector<FTerminal> blockPortsAll(const GraphNodeData& block)
{
    if (!block.subGraph)
        return {};
    return derive(*block.subGraph).ports;
}

std::vector<FTerminal> blockPorts(const GraphNodeData& block)
{
    if (!block.subGraph)
        return {};
    Derived d = derive(*block.subGraph);
    if (d.ports.empty())
        return d.ports;

    // 用户隐藏的（hiddenIds）
    d.ports.erase(std::remove_if(d.ports.begin(), d.ports.end(), [&block](const FTerminal& t) {
                      return !isTerminalShown(t, block.portConfig);
                  }),
                  d.ports.end());
    return d.ports;
}

std::vector<BlockPortBinding> blockPortBindings(const GraphNodeData& block)
{
    if (!block.subGraph)
        return {};
    Derived d = derive(*block.subGraph);
    // 同样只保留当前显示的终端，与 blockPorts 保持一致
    std::vector<BlockPortBinding> out;
    for (const BlockPortBinding& b : d.bindings)
    {
        const bool shown = std::any_of(d.ports.begin(), d.ports.end(), [&b](const FTerminal& t) {
            return t.name == b.terminalName;
        });
        // d.ports 未过滤，这里按 portConfig 判断
        FTerminal probe;
        probe.name = b.terminalName;
        probe.isInput = b.isInput;
        Q_UNUSED(shown);
        if (isTerminalShown(probe, block.portConfig))
            out.push_back(b);
    }
    return out;
}

std::vector<FTerminal> graphTerminals(const TaskGraph& graph)
{
    // 顶层块没有 portConfig，直接返回推导结果
    return derive(graph).ports;
}

std::vector<BlockPortBinding> graphPortBindings(const TaskGraph& graph)
{
    // 顶层块没有 portConfig，全部终端对外可见
    return derive(graph).bindings;
}

std::vector<FTerminal> nodeTerminals(const GraphNodeData& node)
{
    // 统一走 NodeTerminals：普通工具 + 容器自动推导 + 用户自定义终端
    return buildNodeTerminals(node);
}
