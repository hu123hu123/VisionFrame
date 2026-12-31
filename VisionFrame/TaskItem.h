#pragma once

#include <QThread>
#include <QString>
#include <QHash>
#include <QMutex>
#include "FrameToolBase.h"
#include "FrameCameraBase.h"
#include "FrameDataQueue.h"
#include "Graph/TaskGraph.h"
#include "opencv2/opencv.hpp"
#include <any>
#include <memory>
#include <atomic>

#ifdef _MSC_VER
#pragma comment(lib, "FrameToolBase.lib")
#pragma comment(lib, "FrameCameraBase.lib")
#endif
// FrameQueueTool.lib 通过 VisionFrame.vcxproj 的 ProjectReference 链接，
// 该 lib 不在 Include\lib 中，故不在此用 #pragma。

// 一个 TaskItem = 一个任务 = 一个线程(QThread)。
// 内部维护工具列表 m_tools，doTask() 顺序执行每个工具。
// 跨线程数据传递：本任务队列 m_dataQueue 以任务名注册到 FrameDataQueueRegistry，
// 上游任务的 FrameEnQueueTool 指定本任务名即可把数据投递过来；
// 本任务的 FrameDeQueueTool 在 doTask() 中阻塞出队，作为线程启用条件。

// ---- Record 体系（批次 C）：执行线程 → GUI 线程的记录快照 ----
// RecordStore 只在 GUI 线程写；执行线程把本轮每个节点的输入/输出快照塞进加锁队列，
// 由 VisionFrame::onHighlightTick（30ms）drain 后调 RecordStore::nodeRan(preview=false)。
struct PendingRecordInput
{
	QString  name;        // 本节点输入终端名
	QString  fromNodeId;  // 上游节点 id（空 = 无连线 / 容器外部喂入）
	QString  fromPin;     // 上游终端名
	int      type{ 0 };   // PinType
	NodeData value;
};

struct PendingRecordOutput
{
	QString  name;
	int      type{ 0 };   // PinType
	NodeData value;
	bool     byRef{ false }; // 工具声明 outputByReference(pin) == true
};

struct PendingNodeRecord
{
	QString nodeId;
	QString title;        // 「块名.节点标题」（RecordStore 的 path 前缀）
	std::vector<PendingRecordInput>  inputs;
	std::vector<PendingRecordOutput> outputs;
};

class TaskItem : public QThread
{
	Q_OBJECT

public:
	TaskItem(QObject *parent = nullptr);
	~TaskItem();

	void StartTask();
	void StopTask();

	// 任务名，同时是本任务队列在注册表中的键。
	QString taskName() const;
	void    setTaskName(const QString& name);

	// 工具列表管理（public，便于外部装配任务链）。
	void addTool(FrameToolBase* tool);
	void addToolAt(int index, FrameToolBase* tool);
	void removeToolAt(int index);
	void removeTool(QString toolName);
	FrameToolBase* getTool(QString toolName);
	FrameToolBase* getToolAt(int index);
	QVector<FrameToolBase*> getTools();
	void setTools(QVector<FrameToolBase*> tools);
	void clearTools();

	void addCamera(FrameCameraBase* camera);
	void addCameraAt(int index, FrameCameraBase* camera);
	void removeCameraAt(int index);

	// 任务级数据入队/出队（线程安全，委托给 m_dataQueue）。
	// 上游 FrameEnQueueTool 跨线程调用 enqueueData 即可把数据送入本任务。
	template<typename T>
	void enqueueData(T&& data);
	std::any dequeueData();

	// 暴露本任务队列（shared_ptr 共享所有权）。
	std::shared_ptr<FrameDataQueue> dataQueue() const;

	// —— 蓝图式任务流图（数据流驱动执行） ——
	TaskGraph& graph();
	void setGraph(const TaskGraph& g);

	// 同步执行一轮拓扑通行（供“单步”使用，仅在任务未运行时调用）。
	void runOnce();

	// —— 参数面板「执行」用（v4）——
	// 用给定输入执行图中某个节点一次，并把输出写回该节点的缓存（线程安全）。
	// 任务正在运行时直接返回 ToolError，避免与工作线程抢占同一组工具实例。
	ToolResult runNodeOnce(const QString& nodeId, const std::map<std::string, NodeData>& inputs,
		std::map<std::string, NodeData>* outputs = nullptr);

	// 从图的起点按拓扑序执行到 targetNode（含目标节点），用于「参数面板里一键把链路跑通」。
	ToolResult runChainUpTo(const QString& targetNodeId);

	// 线程安全读取某节点最近输出（供图像显示）。
	bool snapshotNodeOutputs(const QString& nodeId, std::map<std::string, NodeData>& out) const;

	// 取走并清空「待写入 RecordStore 的节点记录快照」（GUI 线程调用；每节点只留最新一条）。
	QHash<QString, PendingNodeRecord> takePendingRecords();

	// ---- 执行数据与界面分离 ----
	// 输出不再写进 GraphNodeData::outputs（那是界面在画的同一份数据），
	// 而是存在 TaskItem 内部的 m_nodeOutputs，界面只能通过 snapshotNodeOutputs 加锁读快照。
	void clearNodeOutputs();

	// 取工具实例的引用（加锁拷贝 shared_ptr）：
	// 界面替换实例后，执行线程手上这份仍然有效，本轮跑完自然释放。
	std::shared_ptr<FrameToolBase> acquireTool(const QString& nodeId) const;
	// 界面改完参数后整体替换实例（原子替换 node->tool）
	bool replaceTool(const QString& nodeId, std::shared_ptr<FrameToolBase> tool);

	// 释放全部节点输出图像（停止运行后图像不再被引用，避免常驻内存）。
	void releaseGraphOutputs();

	// 线程安全读取各节点运行态（执行中=绿 / 成功复原 / 失败=红）。
	QHash<QString, NodeRunState> nodeRunStates() const;

	// 工具运行态快照（供“运行状态”面板）：每个元素对应一个工具的名称与当前状态。
	struct ToolRunState
	{
		QString      name;
		NodeRunState state{ NodeRunState::Idle };
	};
	// 线程安全读取各工具运行态（图路径取节点，线性路径取 m_tools）。
	QVector<ToolRunState> toolRunStates() const;

	int     frameCounter() const;
	QString currentNodeId() const;
	void    setFrameIntervalMs(int ms);
	int     frameIntervalMs() const;

private:
	void run() override;
	void doTask();
	void executeGraphOnce();

	// 执行一张图（可递归：图里有 ToolBlock 容器时递归进去）
	//   externalIn：容器外部喂进子图的输入，key = "nodeId.pinName"
	//   externalOut：执行完把子图各节点的输出按 key 带出去（顶层传 nullptr）
	// 这个顶层块的对外终端（= 图里没被上游喂的输入 / 没被下游消费的输出）。
	// 顶层块和嵌套块用的是同一套推导，区别只在执行单元：顶层块独占线程。
	std::vector<FTerminal> blockTerminals() const;

	ToolResult runGraph(TaskGraph& graph,
	                    const QHash<QString, NodeData>& externalIn,
	                    QHash<QString, NodeData>* externalOut);
	void registerQueue();

private:
	QString                                   m_taskName;
	QVector<FrameToolBase*>                    m_tools;
	QVector<FrameCameraBase*>                  m_cameras;
	QVector<cv::Mat>                           m_imgs;
	std::shared_ptr<FrameDataQueue>            m_dataQueue;
	std::atomic<bool>                          m_stop{ false };

	TaskGraph                                 m_graph;
	mutable QMutex                            m_outputMutex;  // 保护 m_nodeOutputs 与 m_currentNodeId
	mutable QMutex                            m_nodeMutex;    // 保护 node->tool 的取用与替换
	// 执行结果存在这里，不写进 GraphNodeData::outputs（那份是界面在用的）
	QHash<QString, std::map<std::string, NodeData>> m_nodeOutputs;
	std::atomic<int>                          m_frameCounter{ 0 };
	QString                                   m_currentNodeId; // 运行态高亮节点
	QHash<QString, NodeRunState>              m_nodeStates;    // 各节点运行态
	QHash<FrameToolBase*, NodeRunState>       m_toolStates;    // 线性路径各工具运行态
	std::atomic<int>                          m_frameIntervalMs{ 33 };

	// 记录快照队列：执行线程写、GUI 线程 drain（各节点只留最新一条）
	mutable QMutex                            m_recordMutex;
	QHash<QString, PendingNodeRecord>         m_pendingRecords;
};


template<typename T>
inline void TaskItem::enqueueData(T&& data)
{
	if (m_dataQueue)
		m_dataQueue->enqueue(std::any(std::forward<T>(data)));
}