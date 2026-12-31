#pragma once

#include <QString>

#include <functional>
#include <map>
#include <string>

#include "ToolEditorHost.h" // IToolEditorHost（v4 契约）
#include "TerminalOps.h"    // TerminalOp / TerminalOps（终端模型 v2）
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

    // ---- 终端模型 v2（统一走 TerminalOps + NodeTerminalStore） ----
    std::vector<PortInfo> terminals() const override;
    bool supportsUserTerminals() const override;
    void setTerminalsChangedCallback(std::function<void(const std::string&)> cb) override;
    bool setTerminalVisible(const std::string& idOrName, bool visible) override;
    bool renameTerminal(const std::string& idOrName, const std::string& label) override;
    bool setTerminalType(const std::string& idOrName, int type) override;
    bool setTerminalValue(const std::string& idOrName, const std::string& text) override;
    bool addTerminal(const std::string& name, int type, bool isInput,
                     const std::string& description, std::string* idOut) override;
    bool removeTerminal(const std::string& idOrName) override;
    std::string recordValue(const std::string& idOrName) const override;
    std::string recordPath(const std::string& pinName) const override;
    std::string lastTerminalError() const override { return m_terminalError; }

    // ---- Record 体系（批次 C）----
    // 试运行「确定」：把预览记录提交为 LastRun；「取消/关闭」：回滚到进入前快照。
    void commitRecords();
    void restoreRecords();

private:
    // 按工具声明收集输入终端数据；complete 表示非 optional 终端是否都取到了值。
    std::map<std::string, NodeData> collectInputs(bool* complete);

    // 校验 + 落地一次终端操作；成功后置 m_portsChanged 并回调宿主
    bool applyTerminalOp(const TerminalOp& op);
    // 终端集合变更后通知宿主（置 portsChanged + 两个回调）
    void notifyTerminalsChanged();

    // 记录 path 前缀：块名.节点标题
    QString recordPrefix() const;
    // 把一次试运行的输入/输出写成预览记录（preview=true，可被 restore 回滚）
    void writePreviewRecord(const std::map<std::string, NodeData>& inputs,
                            const std::map<std::string, NodeData>& outputs);

    TaskItem*      m_task{ nullptr };
    QString        m_nodeId;
    FrameToolBase* m_editTool{ nullptr }; // 编辑副本，不归本类所有
    std::map<std::string, NodeData> m_outputs; // 最近一次 runOnce 的输出
    std::string m_error;
    std::string m_terminalError;               // 最近一次终端操作失败原因
    std::function<void()> m_onTerminalsChanged;
    std::function<void(const std::string&)> m_terminalsChangedCb; // 宿主注入的终端变更回调

    // 改完 PortConfig 后统一通知宿主（重建终端由编辑器经 takePortsChanged 触发）
    GraphNodeData* node() const;
};
