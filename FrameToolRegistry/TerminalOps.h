#pragma once

#include <string>
#include <vector>

#include "FrameToolBase.h"
#include "FrameToolRegistryExport.h"

// =============================================================================
// 终端单一入口（终端模型 v2，架构 D3）。
//
// 所有终端变更——隐藏/显示、改显示名、增删用户终端、改类型、改值——都走
//   TerminalOps::apply(ITerminalStore&, TerminalOp)
// 由宿主（NodeTerminalStore）落地到 GraphNodeData/PortConfig，再广播
// terminalsChanged(nodeId)。面板、终端树、节点右键因此共用同一套校验与语义。
//
// 依赖约束：本文件只用 std（不依赖 Qt Widgets/VTK），FrameToolRegistry 仅链 Qt5::Core。
// =============================================================================

// 终端的当前快照（与 FTerminal 一一对应，供校验与界面使用）。
struct TerminalRecord
{
    std::string id;           // 稳定键
    std::string name;         // 标识名（连线/记录 key）
    std::string label;        // 显示名
    std::string description;  // 说明
    int         type{ 0 };    // PinType
    bool        isInput{ true };
    bool        optional{ false };
    bool        visible{ true };
    std::string owner{ "tool" };  // "tool"（只读）| "block"（用户自定义，可增删改）
};

// 终端操作种类。
enum class TerminalOpKind
{
    Show,     // 显示到节点上
    Hide,     // 从节点上隐藏（终端本身仍在终端树里）
    Rename,   // 改显示名（text）
    Add,      // 新增用户终端（name/type/isInput）
    Remove,   // 删除用户终端
    SetType,  // 改用户终端类型（type）
    SetValue, // 改用户终端的值文本（text）
    Reset     // 恢复默认（清空用户配置）
};

struct TerminalOp
{
    TerminalOpKind kind{ TerminalOpKind::Show };
    std::string    id;            // 目标终端 id（与 name 二选一）
    std::string    name;          // 目标终端 name（新增时为新终端名）
    std::string    text;          // 新显示名（Rename）/ 说明（Add）/ 值文本（SetValue）
    int            type{ 0 };     // PinType（Add/SetType）
    bool           isInput{ true };
};

// 宿主实现：一个节点一份，负责把 TerminalOp 落到 GraphNodeData。
class FRAMETOOLREGISTRY_API ITerminalStore
{
public:
    virtual ~ITerminalStore();

    ITerminalStore(const ITerminalStore&) = delete;
    ITerminalStore& operator=(const ITerminalStore&) = delete;

    // 当前全量终端（含隐藏项）。
    virtual std::vector<TerminalRecord> terminals() const = 0;

    // 是否允许用户自定义终端（只有 ToolBlock 为真）。
    virtual bool supportsUserTerminals() const = 0;

    // 落地一次已通过校验的操作；失败时写 why。
    virtual bool applyRaw(const TerminalOp& op, TerminalRecord* out, std::string* why) = 0;

    // 所属节点 id（用于广播 terminalsChanged(nodeId)）。
    virtual std::string nodeId() const = 0;

protected:
    ITerminalStore() = default;
};

// 终端操作入口：校验 + 委托给 ITerminalStore。
class FRAMETOOLREGISTRY_API TerminalOps
{
public:
    // 校验并执行；失败返回 false 并写 why（可为 nullptr）。
    static bool apply(ITerminalStore& store, const TerminalOp& op, std::string* why = nullptr);

    // 合法标识符：非空、长度 <= 64、首字符字母或下划线、其余字母/数字/下划线。
    static bool validIdentifier(const std::string& name);

    // 终端类型是否在已知取值范围内（PinType 枚举区间）。
    static bool validType(int type);

    // 业务可读的 PinType 名字（给日志/提示用）。
    static std::string typeName(int type);
};
