#pragma once
#include <QString>
#include <QMap>
#include <functional>
#include "FrameToolRegistryExport.h"

class QWidget;
class FrameToolBase;
class IToolEditorHost;

// =============================================================================
// 参数编辑器 UI 契约：界面程序集与宿主之间唯一的抽象边界。
//
// 工具程序集（FrameImageTools 等）不依赖本文件、不链接 Qt Widgets；
// 界面程序集（FrameImageToolsUI 等）实现本接口并按 typeId 注册到 ToolEditorFactory。
// 宿主只经 ToolEditorFactory + IFrameToolEditor 取界面，不认识任何具体工具/控件类型。
//
// 实现约定（必须遵守）：
//   1. 实现类必须同时继承 QWidget，widget() 返回 this（编辑器即控件）；
//   2. 构造时由实现类自行完成绑定：工具值 -> 控件、控件信号 -> 工具值；
//   3. 控件生命周期归容器（对话框/面板）：宿主只 addWidget(widget())，
//      **不 delete 编辑器**；容器销毁时控件一并销毁。
// =============================================================================
class FRAMETOOLREGISTRY_API IFrameToolEditor
{
public:
    IFrameToolEditor();
    virtual ~IFrameToolEditor();

    IFrameToolEditor(const IFrameToolEditor&) = delete;
    IFrameToolEditor& operator=(const IFrameToolEditor&) = delete;

    // 编辑器控件本体（实现类即控件，返回 this）。
    virtual QWidget* widget() = 0;

    // 宿主注入的服务（v4）：取上游输入、用当前参数执行一次、读输出。
    // 默认空实现，v3 的编辑器无需改动即可继续工作（只是用不了「运行」）。
    // 调用时机：宿主 create() 之后、显示对话框之前；指针在对话框存续期内有效。
    virtual void setHost(IToolEditorHost* host) { (void)host; }

    // 只读模式（流程运行中打开参数面板时用）：参数页置灰，仍可查看。
    // 默认空实现，不支持的编辑器不受影响。
    virtual void setReadOnly(bool /*readOnly*/) {}

    // 编辑器里改了「终端数量」之类的参数时置位；宿主在对话框关闭后取一次，
    // 返回 true 说明工具的 GetTerminals() 结果已变，需要重建节点终端并清理失效连线。
    // 默认 false：不涉及动态终端的编辑器无需关心。
    virtual bool takePortsChanged() { return false; }
};

// 编辑器工厂注册表（单例）。
// 与 ToolFactory 同在 FrameToolRegistry.dll，保证宿主与界面程序集共享同一实例。
// 注册项：typeId -> (工具实例) -> 新编辑器实例；每次调用必须返回新对象。
class FRAMETOOLREGISTRY_API ToolEditorFactory
{
public:
    static ToolEditorFactory& instance();

    void registerEditor(const QString& typeId,
                        std::function<IFrameToolEditor*(FrameToolBase*)> create);

    // 该 typeId 是否有可用界面（无界面工具返回 false）。
    bool has(const QString& typeId) const;

    // 按 typeId 创建编辑器；未注册或工具为空时返回 nullptr。
    IFrameToolEditor* create(const QString& typeId, FrameToolBase* tool) const;

    // 已注册的界面数量（诊断日志用）。
    int count() const;

private:
    ToolEditorFactory() = default;
    ToolEditorFactory(const ToolEditorFactory&) = delete;
    ToolEditorFactory& operator=(const ToolEditorFactory&) = delete;

    QMap<QString, std::function<IFrameToolEditor*(FrameToolBase*)>> m_editors;
};
