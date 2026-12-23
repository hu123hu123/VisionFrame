#include "Graph/PortConfig.h"
#include "Graph/TaskGraph.h"
#include "Graph/ToolBlock.h"
#include "ToolEditorHost.h"

#include <algorithm>

bool isTerminalShown(const FTerminal& t, const PortConfig& cfg)
{
    const QString name = QString::fromStdString(t.name);
    if (t.visibleByDefault)
        return !cfg.removed.contains(name);
    return cfg.added.contains(name);
}

std::vector<FTerminal> effectivePorts(FrameToolBase* tool, const PortConfig& cfg)
{
    std::vector<FTerminal> ports;
    if (tool)
        tool->GetTerminals(ports);

    // 1) 按可见性策略过滤（默认显示 - 被删 + 被加回）
    ports.erase(std::remove_if(ports.begin(), ports.end(), [&cfg](const FTerminal& p) {
                    return !isTerminalShown(p, cfg);
                }),
                ports.end());

    // 2) 追加自定义终端（保持插入顺序）
    for (const ExtraPort& e : cfg.extra)
    {
        if (cfg.removed.contains(e.name)) // 兜底：被标记删除的不再追加回来
            continue;
        const bool exists = std::any_of(ports.begin(), ports.end(), [&e](const FTerminal& p) {
            return QString::fromStdString(p.name) == e.name;
        });
        if (exists)
            continue;

        FTerminal p;
        p.name = e.name.toStdString();
        p.type = static_cast<PinType>(e.type);
        p.isInput = e.isInput;
        p.optional = true; // 自定义终端一律可缺省，避免把流程卡死
        ports.push_back(p);
    }

    return ports;
}

QString portDisplayName(const QString& pinName, const PortConfig& cfg)
{
    const auto it = cfg.labels.constFind(pinName);
    return (it != cfg.labels.constEnd() && !it.value().isEmpty()) ? it.value() : pinName;
}

QString addExtraTerminal(GraphNodeData& node, int pinType)
{
    if (!node.tool)
        return QString();

    // 与工具自带终端、已追加终端都不能重名
    std::vector<FTerminal> base;
    node.tool->GetTerminals(base);

    int n = 0;
    QString name;
    while (true)
    {
        name = QStringLiteral("D%1").arg(n++);
        bool used = false;
        for (const FTerminal& p : base)
            if (QString::fromStdString(p.name) == name)
            {
                used = true;
                break;
            }
        if (!used)
            for (const ExtraPort& e : node.portConfig.extra)
                if (e.name == name)
                {
                    used = true;
                    break;
                }
        if (!used)
            break;
    }

    ExtraPort e;
    e.name = name;
    e.label = name;
    e.type = pinType;
    e.isInput = true;
    node.portConfig.extra.append(e);
    return name;
}

bool setNodeTerminalRemoved(GraphNodeData& node, const QString& pinName, bool removed)
{
    if (pinName.isEmpty())
        return false;

    // 1) 手动追加的终端：直接从 extra 里去掉
    for (int i = 0; i < node.portConfig.extra.size(); ++i)
    {
        if (node.portConfig.extra[i].name != pinName)
            continue;
        if (removed)
            node.portConfig.extra.remove(i);
        return true; // 取消删除时它本来就在，无需处理
    }

    // 2) 工具自带的终端：按默认可见性决定记到哪
    bool visibleByDefault = true;
    if (node.tool)
    {
        std::vector<FTerminal> base;
        node.tool->GetTerminals(base);
        for (const FTerminal& t : base)
            if (QString::fromStdString(t.name) == pinName)
            {
                visibleByDefault = t.visibleByDefault;
                break;
            }
    }

    if (visibleByDefault)
    {
        // 默认显示的：删除 → removed；恢复 → 从 removed 去掉
        if (removed)
        {
            if (!node.portConfig.removed.contains(pinName))
                node.portConfig.removed.append(pinName);
        }
        else
        {
            node.portConfig.removed.removeAll(pinName);
        }
    }
    else
    {
        // 默认隐藏的：添加 → added；删除 → 从 added 去掉
        if (removed)
            node.portConfig.added.removeAll(pinName);
        else if (!node.portConfig.added.contains(pinName))
            node.portConfig.added.append(pinName);
    }
    return true;
}

std::vector<PortInfo> collectAllPorts(const GraphNodeData& node)
{
    std::vector<PortInfo> out;

    // ToolBlock 容器：对外终端由子图推导，不支持逐项恢复
    if (node.subGraph)
    {
        for (const FTerminal& t : blockPorts(node))
        {
            PortInfo i;
            i.name = t.name;
            i.label = portDisplayName(QString::fromStdString(t.name), node.portConfig).toStdString();
            i.type = static_cast<int>(t.type);
            i.isInput = t.isInput;
            i.optional = t.optional;
            i.removed = false;
            out.push_back(i);
        }
        return out;
    }

    if (!node.tool)
        return out;

    std::vector<FTerminal> base;
    node.tool->GetTerminals(base);
    for (const FTerminal& p : base)
    {
        PortInfo i;
        i.name = p.name;
        i.label = portDisplayName(QString::fromStdString(p.name), node.portConfig).toStdString();
        i.type = static_cast<int>(p.type);
        i.isInput = p.isInput;
        i.optional = p.optional;
        i.removed = !isTerminalShown(p, node.portConfig);
        out.push_back(i);
    }

    for (const ExtraPort& e : node.portConfig.extra)
    {
        PortInfo i;
        i.name = e.name.toStdString();
        i.label = portDisplayName(e.name, node.portConfig).toStdString();
        i.type = e.type;
        i.isInput = e.isInput;
        i.optional = true;
        i.removed = false;
        out.push_back(i);
    }
    return out;
}
