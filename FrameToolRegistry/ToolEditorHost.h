#pragma once

#include <functional>
#include <string>
#include <map>
#include <vector>
#include <QString>

#include "FrameToolBase.h"
#include "FrameToolRegistryExport.h"

// =============================================================================
// 参数编辑器可用的宿主服务（v4 新增）。
//
// 目的：让参数面板能像 VisionMaster 的模块界面那样，直接拿「上游节点的实时图」
// 跑一次看结果，而不是只能载入本地图片试。
//
// 生命周期：宿主在每次打开参数对话框时创建，对话框关闭即销毁；
// 编辑器只在 setHost() 之后、widget 存活期间持有该指针，不得保存到控件之外。
//
// 线程约定：所有方法都在 GUI 线程调用；宿主内部自行加锁读取执行结果缓存。
// =============================================================================
// 终端（终端）信息，供参数面板的「终端」页展示与编辑。
//
// v9（终端模型 v2）原地扩展：新增 id / description / visible / owner，
// 旧字段（name/label/type/isInput/optional/removed）全部保留，老面板代码不受影响。
struct PortInfo
{
    std::string id;              // 稳定键（工具终端 == name；ToolBlock 用户终端 == GUID）
    std::string name;            // 终端名（连线/执行用的 key）
    std::string label;           // 显示名（重命名后）
    std::string description;     // 终端说明
    int         type{ 0 };       // PinType
    bool        isInput{ true };
    bool        optional{ false };
    bool        removed{ false }; // 被用户隐藏（不在生效终端里）——等价于 !visible
    bool        visible{ true };  // 当前是否显示在节点上
    std::string owner{ "tool" };  // "tool"（工具声明/容器推导，只读）| "block"（用户自定义，可增删改）
};

class FRAMETOOLREGISTRY_API IToolEditorHost
{
public:
    virtual ~IToolEditorHost();

    IToolEditorHost(const IToolEditorHost&) = delete;
    IToolEditorHost& operator=(const IToolEditorHost&) = delete;

    // 取本工具某输入终端上的上游数据。pinName 为 FTerminal::name。
    // 无连线或上游尚未产出数据时返回 false（out 不变）。
    virtual bool fetchInput(const std::string& pinName, NodeData* out) = 0;

    // 是否所有（非 optional）图像输入终端都能取到数据——面板据此启用「执行」按钮。
    virtual bool inputsReady() = 0;

    // 用当前参数执行本工具一次：宿主组装输入、调用 execute()、把输出写回节点缓存。
    // 返回 ToolResult；失败原因可用 lastError() 取。
    virtual ToolResult runOnce() = 0;

    // 取本工具最近一次执行输出的某终端数据（runOnce 成功后有效）。
    virtual bool fetchOutput(const std::string& pinName, NodeData* out) = 0;

    // 最近一次 runOnce() 的失败原因（utf-8）。
    virtual std::string lastError() const = 0;

    // 依次执行本节点的全部上游节点，再执行本节点。
    // 用于「上游还没跑过」时一键把链路跑到当前节点。
    virtual ToolResult runUpstream() = 0;

    // ---- 终端（= 终端）编辑：以下默认实现都不支持，旧宿主不受影响 ----

    // 生效的终端列表（工具声明 + 用户自定义，已过滤隐藏项）。
    virtual std::vector<PortInfo> ports() const { return {}; }

    // 全量终端（含被隐藏项，removed 标记是否隐藏），用于终端树「添加终端」。
    virtual std::vector<PortInfo> allPorts() const { return {}; }

    // 删除 / 恢复一个既有终端（旧契约，等价于 setTerminalVisible(name, !removed)）。
    virtual bool setPortRemoved(const std::string& /*pinName*/, bool /*removed*/) { return false; }

    // 追加一个基础数据类型的终端（仅 supportsCustomPorts() 为真的工具可用）。
    virtual bool addExtraPort(const std::string& /*pinName*/, int /*pinType*/) { return false; }

    // 重命名终端（只改显示名，终端名不变）。
    virtual bool renamePort(const std::string& /*pinName*/, const std::string& /*label*/) { return false; }

    // 该工具是否允许追加基础数据终端（旧契约：等价 supportsUserTerminals()）。
    virtual bool supportsCustomPorts() const { return true; }

    // ---- 终端模型 v2（带默认实现，旧宿主/旧面板不受影响） ----

    // 全量终端（id/visible/description/owner 都填好）。
    // 默认回落到 allPorts()，老宿主也能用。
    virtual std::vector<PortInfo> terminals() const { return allPorts(); }

    // 是否支持用户自定义终端（只有 ToolBlock 为真：可 Add/Remove/SetType）。
    virtual bool supportsUserTerminals() const { return false; }

    // 注册「终端集合已变」回调：宿主用它把变更广播到蓝图节点/显示下拉。
    // 回调参数是节点 id。
    virtual void setTerminalsChangedCallback(std::function<void(const std::string&)> /*cb*/) {}

    // 终端操作统一入口（终端页 / 终端树 / 节点右键都走这里）。
    // idOrName：终端稳定键（id）或终端名（name），两者都可定位。
    virtual bool setTerminalVisible(const std::string& /*idOrName*/, bool /*visible*/) { return false; }
    virtual bool renameTerminal(const std::string& /*idOrName*/, const std::string& /*label*/) { return false; }
    virtual bool setTerminalType(const std::string& /*idOrName*/, int /*type*/) { return false; }
    virtual bool setTerminalValue(const std::string& /*idOrName*/, const std::string& /*text*/) { return false; }

    // 新增用户自定义终端；成功时 idOut 回填新终端的 id。仅 supportsUserTerminals() 为真可用。
    virtual bool addTerminal(const std::string& /*name*/, int /*type*/, bool /*isInput*/,
                             const std::string& /*description*/, std::string* /*idOut*/)
    {
        return false;
    }

    // 删除用户自定义终端（工具声明/容器推导的终端只能隐藏，不能删）。
    virtual bool removeTerminal(const std::string& /*idOrName*/) { return false; }

    // 终端页「值」列：取该终端当前记录的值文本（Record 未接入时返回空串）。
    virtual std::string recordValue(const std::string& /*idOrName*/) const { return std::string(); }

    // 记录路径：块名.节点标题.终端名（RecordStore 的 path）。空 = 未知，
    // 面板据此回落旧的 fetchInput/fetchOutput 取值逻辑。
    virtual std::string recordPath(const std::string& /*pinName*/) const { return std::string(); }

    // 最近一次终端操作失败原因（供面板提示）。
    virtual std::string lastTerminalError() const { return std::string(); }

protected:
    IToolEditorHost() = default;
};
