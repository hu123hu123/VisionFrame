#pragma once

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

#include <vector>

#include "FrameToolBase.h"

// -----------------------------------------------------------------------------
// 终端（= 终端）的用户级配置。
//
// 工具本身用 GetTerminals() 声明它有哪些终端；这里记录用户在终端页上做的调整：
//   - removed：删掉不用的既有终端（例如某工具 6 个输入只接 2 个）
//   - extra：追加的终端（仅数据处理类工具允许，且只能选基础数据类型）
//   - labels：重命名（只改显示名，终端名仍是连线/执行的 key）
//
// 配置挂在 GraphNodeData 上而不是工具上：同一工具在不同节点可以有不同终端布局。
// -----------------------------------------------------------------------------

struct ExtraPort
{
    QString name;             // 终端名（唯一，连线与执行都用它）
    QString label;            // 显示名
    int     type{ 3 };        // PinType；3 = Double（基础数据类型）
    bool    isInput{ true };
};

struct PortConfig
{
    QStringList             removed; // 默认显示、被用户删掉的终端
    QStringList             added;   // 默认隐藏、被用户加回来的终端
    QVector<ExtraPort>      extra;   // 历史字段（旧工程兼容），当前 UI 不再产生
    QHash<QString, QString> labels;  // 重命名：终端名 -> 显示名
};

// 工具声明的终端 + 用户配置 → 实际生效（显示在节点上）的终端列表。
// 规则（对应 VisionPro 的 Terminal Visibility + 手动覆盖）：
//   默认可见的终端：不在 removed 里才显示
//   默认隐藏的终端：在 added 里才显示
std::vector<FTerminal> effectivePorts(FrameToolBase* tool, const PortConfig& cfg);

// 某个终端当前是否显示
bool isTerminalShown(const FTerminal& t, const PortConfig& cfg);

// 终端的显示名：有重命名用重命名，否则用终端名
QString portDisplayName(const QString& pinName, const PortConfig& cfg);

struct GraphNodeData;
struct PortInfo;

// 追加一个基础数据终端，自动取不冲突的名字（D0/D1/...）；返回新终端名，失败返回空
QString addExtraTerminal(GraphNodeData& node, int pinType);

// 删除 / 恢复一个终端：
//   - 工具自带的终端 → 记进 removed，之后可恢复
//   - 手动追加的终端 → 直接从 extra 移除（它本来就是手动加的，删了就是没了）
bool setNodeTerminalRemoved(GraphNodeData& node, const QString& pinName, bool removed);

// 收集该节点的全量终端（工具声明 + 追加），removed 标记哪些当前没显示
std::vector<PortInfo> collectAllPorts(const GraphNodeData& node);
