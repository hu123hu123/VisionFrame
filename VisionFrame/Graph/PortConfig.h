#pragma once

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include <vector>

#include "FrameToolBase.h"

// -----------------------------------------------------------------------------
// 终端（= 终端）的用户级配置 —— v2（终端模型 v2，架构 D2）。
//
// 工具本身用 GetTerminals() 声明它有哪些终端；这里记录用户在终端页上做的调整：
//   - hiddenIds：不显示在节点上的终端（按稳定键 id 记）
//   - shownIds：visibleByDefault=false 的终端里被用户显式显示出来的（按稳定键 id 记）
//   - extraTerminals：用户在 ToolBlock 上自定义的输入/输出（仅容器可用）
//   - labels：改显示名（id -> 显示名；终端 name 不变，所以连线/记录不断链）
//
// 可见性规则（v2，批次 F 起）：
//   visibleByDefault == true   → visible = !hiddenIds.contains(id)
//   visibleByDefault == false  → visible = shownIds.contains(id)
// 两条规则互不依赖，所以「终端集合随参数变化」的工具（如 3D PatMax 的 Count/Result{i}.*）新声明的
// 默认隐藏终端不会一出现就冒到节点上，也不用把默认隐藏项预先写进 hiddenIds。
//
// 配置挂在 GraphNodeData 上而不是工具上：同一工具在不同节点可以有不同终端布局。
// -----------------------------------------------------------------------------

// 用户自定义终端（仅 ToolBlock 容器节点会产生）。
// id 为 GUID 稳定键（改名/改显示名都不变），name 是连线与执行的 key。
struct ExtraTerminal
{
    QString id;             // 稳定键（GUID）
    QString name;           // 标识名（唯一，连线/执行都用它）
    QString label;          // 显示名
    QString description;    // 说明
    int     type{ 3 };      // PinType；3 = Double
    bool    isInput{ true };
    QString value;          // 常量值文本（终端页「值」列，占位；后续接 RecordStore）
    QString bindingNodeId;  // 绑定子图内的节点（binding.nodeId）
    QString bindingPin;     // 绑定到该节点的终端名（binding.pin）
};

struct PortConfig
{
    QStringList                hiddenIds;       // 隐藏的终端 id（只对默认显示的终端生效）
    QStringList                shownIds;        // 显式显示的默认隐藏终端 id
    QVector<ExtraTerminal>     extraTerminals;  // 用户自定义终端（仅 ToolBlock）
    QHash<QString, QString>    labels;          // id -> 显示名

    // 迁移暂存：从 v1 工程读出的 removed/added（由 normalizePortConfig 一次性转换后清空，
    // 不参与 v2 写盘）。仅用于「旧工程打开后状态一致」。
    QStringList legacyRemoved;
    QStringList legacyAdded;

    // 迁移暂存：读到的 v2 配置里没有 shownIds 键（批次 F 之前的文件，那时「显示默认隐藏终端」
    // 靠从 hiddenIds 里移除来表达）→ normalizePortConfig 一次性把「默认隐藏且不在 hiddenIds」
    // 的终端补进 shownIds，随后清空。
    bool                       legacyNoShownIds{ false };
};

struct GraphNodeData;
struct PortInfo;

// 终端的稳定键（id 为空的历史工具按 name 兜底）
QString terminalKey(const FTerminal& t);

// 某个终端当前是否显示在节点上（规则见文件头：默认显示看 hiddenIds，默认隐藏看 shownIds）
bool isTerminalShown(const FTerminal& t, const PortConfig& cfg);

// 工具声明的终端 + 用户配置 → 实际生效（显示在节点上）的终端列表（不含自定义终端，
// 自定义终端由 NodeTerminals 合成）。保留给仍按「工具 + 配置」查询的调用点。
std::vector<FTerminal> effectivePorts(FrameToolBase* tool, const PortConfig& cfg);

// 终端的显示名：有重命名用重命名，否则用终端名
QString portDisplayName(const QString& id, const PortConfig& cfg);
QString portDisplayName(const FTerminal& t, const PortConfig& cfg);

// 归一化（幂等）：
//   1) 把 v1 的 legacyRemoved/legacyAdded 映射成 hiddenIds/shownIds 并清空暂存字段；
//   2) 给缺 id 的自定义终端补 GUID、给缺 label 的补 name；
//   3) 批次 F 之前的 v2 文件（无 shownIds 键）一次性把「默认隐藏且不在 hiddenIds」的补进 shownIds。
void normalizePortConfig(GraphNodeData& node);

// v1 → v2 迁移（removed/added → hiddenIds，extra 原样搬运并生成 GUID，labels 按 name→id 重键）。
void migratePortConfigV1(const QJsonObject& pc, GraphNodeData& node);

// JSON 读写（一律写 v2；v1/无版本按迁移规则读）。
QJsonObject portConfigToJson(const PortConfig& cfg);
void portConfigFromJson(const QJsonObject& pc, PortConfig& cfg);

// 配置是否为空（决定 toJson 是否写 portConfig 字段）
bool isPortConfigEmpty(const PortConfig& cfg);

// 追加一个基础数据终端，自动取不冲突的名字（D0/D1/...）；返回新终端名，失败返回空
QString addExtraTerminal(GraphNodeData& node, int pinType);

// 删除 / 恢复一个终端（旧接口，等价于 setTerminalVisible）：
//   - 用户自定义终端 → 隐藏记录在 hiddenIds；容器专用
//   - 工具自带的终端 → 只能隐藏（记进 hiddenIds）
bool setNodeTerminalRemoved(GraphNodeData& node, const QString& pinName, bool removed);

// 收集该节点的全量终端（工具声明/容器推导 + 用户自定义），removed 标记哪些当前被隐藏
std::vector<PortInfo> collectAllPorts(const GraphNodeData& node);
