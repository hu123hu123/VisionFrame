#pragma once

#include <QString>
#include <vector>

#include "FrameToolBase.h"
#include "Graph/TaskGraph.h"

// -----------------------------------------------------------------------------
// ToolBlock 容器节点（对标 VisionPro 的 ToolBlock / VisionMaster 的「模块」）
//
// 一个容器节点内部是一张子图（GraphNodeData::subGraph），它自己不是工具。
// 对外终端**自动推导**，不需要手工配映射：
//   - 子图里某输入终端没有上游连线  → 成为容器的输入终端
//   - 子图里某输出终端没有下游消费  → 成为容器的输出终端
// 终端名规则：`内部节点标题.终端名`（重名时补 #2），便于阅读；内部映射用 nodeId 精确对应。
//
// 用户仍可在终端页删减这些自动推导出来的终端（复用 portConfig.removed）。
// -----------------------------------------------------------------------------

// 容器节点的 toolTypeId
constexpr const char* kToolBlockTypeId = "__ToolBlock";

bool isToolBlock(const GraphNodeData& node);

// 容器对外终端的全量候选（未按可见性过滤）：由子图推导出来的输入/输出，
// 不包含用户自定义终端（那部分在 NodeTerminals 里合成）。
std::vector<FTerminal> blockPortsAll(const GraphNodeData& block);

// 容器对外终端（已按 portConfig 过滤），不含"节点未接"的判断细节
std::vector<FTerminal> blockPorts(const GraphNodeData& block);

// 容器终端的内部映射：对外终端名 → 子图里的 (nodeId, pinName)
struct BlockPortBinding
{
    std::string terminalName; // 对外终端名
    QString     nodeId;       // 子图内节点
    QString     pinName;      // 该节点的终端名
    bool        isInput{ true };
};
std::vector<BlockPortBinding> blockPortBindings(const GraphNodeData& block);

// 一张图作为「一个块」时的对外终端：没有被上游喂的输入 / 没有被下游消费的输出。
// 顶层 ToolBlock（取代原来的 Task）与嵌套 ToolBlock 用的是同一套推导规则。
std::vector<FTerminal> graphTerminals(const TaskGraph& graph);

// 顶层块终端的内部映射（终端名 → 图内节点 + 终端），用于从节点输出缓存里取值
std::vector<BlockPortBinding> graphPortBindings(const TaskGraph& graph);

// 统一入口：任意节点（普通工具 / 容器）当前生效的终端列表。
// 宿主侧所有需要终端的地方都应该用它，而不是直接调工具 GetTerminals。
std::vector<FTerminal> nodeTerminals(const GraphNodeData& node);
