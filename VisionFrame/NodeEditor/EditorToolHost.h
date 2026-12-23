#pragma once

#include <QString>

#include <functional>
#include <map>
#include <string>

#include "ToolEditorHost.h" // IToolEditorHost（v4 契约）
#include "FrameToolBase.h"

class TaskItem;
struct GraphNodeData;

// 宿主侧实现：把「某节点在流程中的位置」包装成参数面板能用的服务。
// 生命周期与参数对话框一致（栈上创建，对话框销毁即失效）。
//
// 数据来源约定：
//   - 输入取自上游节点的 outputs 缓存（即最近一次运行的结果）；
//   - 面板点「执行」时若上游还没有数据，可调 runUpstream() 把链路先跑通。
class EditorToolHost : public IToolEditorHost
{
public:
    // onTerminalsChanged：终端列表变动时通知宿主刷新结果面板（可为空）
    // editTool：正在编辑的工具副本（与执行线程手上的实例不是同一个）。
    // 面板的改参数、试运行都作用于副本，对话框关闭后由宿主整体替换。
    EditorToolHost(TaskItem* task, const QString& nodeId, FrameToolBase* editTool,
                   std::function<void()> onTerminalsChanged = nullptr);

    bool fetchInput(const std::string& pinName, NodeData* out) override;
    bool inputsReady() override;
    ToolResult runOnce() override;
    bool fetchOutput(const std::string& pinName, NodeData* out) override;
    std::string lastError() const override { return m_error; }
    ToolResult runUpstream() override;

    // 终端（终端）编辑：直接改节点上的 PortConfig
    std::vector<PortInfo> ports() const override;
    std::vector<PortInfo> allPorts() const override;
    bool setPortRemoved(const std::string& pinName, bool removed) override;
    bool addExtraPort(const std::string& pinName, int pinType) override;
    bool renamePort(const std::string& pinName, const std::string& label) override;
    bool supportsCustomPorts() const override;

private:
    // 按工具声明收集输入终端数据；complete 表示非 optional 终端是否都取到了值。
    std::map<std::string, NodeData> collectInputs(bool* complete);

    TaskItem*      m_task{ nullptr };
    QString        m_nodeId;
    FrameToolBase* m_editTool{ nullptr }; // 编辑副本，不归本类所有
    std::map<std::string, NodeData> m_outputs; // 最近一次 runOnce 的输出
    std::string m_error;
    std::function<void()> m_onTerminalsChanged;

    // 改完 PortConfig 后统一通知宿主（重建终端由编辑器经 takePortsChanged 触发）
    GraphNodeData* node() const;
};
