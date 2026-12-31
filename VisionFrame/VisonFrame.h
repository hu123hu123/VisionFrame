#pragma once

#include <QMainWindow>
#include <QJsonObject>

class NodeEditorScene;
class QTimer;
class QAction;
class QDockWidget;
class TaskItem;
class LogPanelWidget;
class TaskStatusPanel;
class BlockTerminalPanel;
class MultiDisplayWidget;
class QTabWidget;
class CommDialog;

namespace Ui {
class VisionFrame;
}

// 主窗口：左侧工具面板 + 中央蓝图编辑器 + 右侧图像显示，支持编辑/运行切换与 dock 收放。
// 页面布局（dock + 工具栏）在 VisonFrame.ui 中定义，这里只保留运行逻辑相关成员。
class VisionFrame : public QMainWindow
{
    Q_OBJECT
public:
    explicit VisionFrame(QWidget* parent = nullptr);
    ~VisionFrame() override;

public:
    // 命令行/文件关联直接打开工程（GUI 模式）
    bool openProjectFile(const QString& path);
    // 启动即运行全部块（对应命令行 --run，产线开机自启用）
    void startAllBlocks();

    // 在指定位置新建一个 ToolBlock 容器节点（工具树拖拽 / 右键菜单 / 双击都走这里）
    void addToolBlockAt(const QPointF& scenePos);

    // 界面设置随工程保存/恢复：主窗口布局、停靠面板状态、3D 显示偏好
    QJsonObject collectUiState() const;
    void applyUiState(const QJsonObject& ui);

private slots:
    void onAddTask();
    void onRemoveTask();
    void onTaskSelectionChanged(int idx);
    void onRunToggle();
    void onStepRun();
    void onToolActivated(const QString& typeId);
    void onToolDropped(const QString& typeId, const QPointF& scenePos);
    void onNodeEditRequested(const QString& nodeId);
    void onNodeContextMenu(const QString& nodeId, const QPoint& screenPos);
    void onHighlightTick();
    void onDiagTick();
    void onOpenProject();
    void onSaveProject();
    void onNewProject();
    void onTaskRename();

private:
    void applyMode(bool editMode);
    void bindToTask(TaskItem* task);
    void refreshTaskCombo(TaskItem* selectTask = nullptr);
    TaskItem* addTaskInternal(const QString& name);
    QVector<TaskItem*> allTasks() const;
    void updateWindowTitle();
    QString uniqueTaskName(const QString& base) const;
    // 终端集合变更（TerminalOps 落地后回调）：重建节点引脚、清失效连线、刷新显示下拉。
    // 运行中只提示「停止后重建连线」，不动图结构。
    void onTerminalsChanged(const QString& nodeId);
    // 把各 TaskItem 里待写入的记录快照 drain 进 RecordStore（GUI 线程，30ms 一次）
    void drainPendingRecords();

    Ui::VisionFrame* ui{ nullptr };
    NodeEditorScene*  m_editorScene{ nullptr };
    QTimer*           m_highlightTimer{ nullptr };
    TaskItem*         m_currentTask{ nullptr };
    QString           m_projectFilePath;
    bool              m_running{ false };

    MultiDisplayWidget* m_multiDisplay{ nullptr }; // 多个图像显示窗口
    LogPanelWidget*   m_logPanel{ nullptr };
    BlockTerminalPanel* m_blockTermPanel{ nullptr }; // 顶层块对外终端
    QTabWidget*       m_bottomTabs{ nullptr };       // 底部：日志 / 块终端

    TaskStatusPanel*  m_statusPanel{ nullptr };
    QDockWidget*      m_statusDock{ nullptr };
    QAction*          m_statusToggleAction{ nullptr };
    QTimer*           m_statusTimer{ nullptr };
    QDialog*          m_statusDialog{ nullptr }; // 运行状态：非模态弹窗，不再占右侧 dock
    QTimer*           m_diagTimer{ nullptr };   // 内存/工具实例诊断采样（10s）

    CommDialog*       m_commDialog{ nullptr };  // 通信设置与测试：非模态弹窗，首次点「通信」时创建
};