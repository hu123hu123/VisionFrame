#include "Graph/NodeTerminals.h"

#include <algorithm>

#include "Graph/PortConfig.h"
#include "Graph/TaskGraph.h"
#include "Graph/ToolBlock.h"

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
