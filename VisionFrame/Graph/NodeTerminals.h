#pragma once

#include <string>
#include <vector>

#include "FrameToolBase.h"

struct GraphNodeData;

// -----------------------------------------------------------------------------
// 节点终端合成（终端模型 v2，架构 §1.5）。
//
// 一个节点对外的终端集合统一由这里产出，宿主侧所有需要终端的地方都走它：
//   - 普通工具节点：工具 GetTerminals() 声明（只读）+ 老工程遗留的自定义终端
//   - ToolBlock 容器：子图自动推导（未接上游的输入 / 未接下游的输出）
//                     + 用户自定义终端（owner="block"，重名时用户定义优先）
//
// 可见性统一为 visible = !hiddenIds.contains(id)（见 PortConfig.h）。
// -----------------------------------------------------------------------------

// 全量候选终端（含被隐藏的），顺序：工具/容器推导在前，用户自定义在后。
// 重名时用户定义覆盖自动推导。
std::vector<FTerminal> allNodeTerminals(const GraphNodeData& node);

// 生效终端（= allNodeTerminals 过滤掉隐藏项）。等价于旧的 nodeTerminals()。
std::vector<FTerminal> buildNodeTerminals(const GraphNodeData& node);
