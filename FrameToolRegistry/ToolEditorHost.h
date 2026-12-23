#pragma once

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
struct PortInfo
{
    std::string name;      // 终端名（连线/执行用的 key）
    std::string label;     // 显示名（重命名后）
    int         type{ 0 }; // PinType
    bool        isInput{ true };
    bool        optional{ false };
    bool        removed{ false }; // 被用户删除（不在生效终端里）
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

    // 生效的终端列表（工具声明 + 用户删减/追加）。
    virtual std::vector<PortInfo> ports() const { return {}; }

    // 工具声明的全量终端，removed 标记该项是否被用户删掉（用于“恢复”菜单）。
    virtual std::vector<PortInfo> allPorts() const { return {}; }

    // 删除 / 恢复一个既有终端。
    virtual bool setPortRemoved(const std::string& /*pinName*/, bool /*removed*/) { return false; }

    // 追加一个基础数据类型的终端（仅 supportsCustomPorts() 为真的工具可用）。
    virtual bool addExtraPort(const std::string& /*pinName*/, int /*pinType*/) { return false; }

    // 重命名终端（只改显示名，终端名不变）。
    virtual bool renamePort(const std::string& /*pinName*/, const std::string& /*label*/) { return false; }

    // 该工具是否允许追加基础数据终端（现在所有工具都允许，接口保留以便将来收紧）。
    virtual bool supportsCustomPorts() const { return true; }

protected:
    IToolEditorHost() = default;
};
