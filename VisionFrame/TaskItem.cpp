#include "TaskItem.h"
#include "Graph/ToolBlock.h"
#include "Graph/PortConfig.h"
#include "FrameDataQueueRegistry.h"
#include "FrameLog.h"

TaskItem::TaskItem(QObject *parent)
	: QThread(parent)
{
	m_dataQueue = std::make_shared<FrameDataQueue>();
}

TaskItem::~TaskItem()
{
	StopTask();
}

void TaskItem::StartTask()
{
	m_stop = false;
	VFL_INFO("task") << "块[" << m_taskName.toStdString() << "] 启动";
	if (m_dataQueue)
		m_dataQueue->reset(); // 清除可能的 stop 标志，允许复用
	if (!this->isRunning())
		this->start();
}

void TaskItem::StopTask()
{
	m_stop = true;
	VFL_INFO("task") << "块[" << m_taskName.toStdString() << "] 停止";
	// 唤醒所有阻塞在 DeQueueTool::execute() 中的等待者，让线程优雅退出。
	if (m_dataQueue)
		m_dataQueue->stop();
	this->requestInterruption();
	this->wait();
	{
		QMutexLocker lock(&m_outputMutex);
		m_currentNodeId.clear();
		m_nodeStates.clear();
	}
}

void TaskItem::run()
{
	while (!m_stop)
	{
		doTask();
		if (!m_stop)
			QThread::msleep(m_frameIntervalMs.load());
	}
	// 停止后各节点最后一帧输出不再被引用：统一释放，避免图像常驻内存
	releaseGraphOutputs();
}

void TaskItem::releaseGraphOutputs()
{
	// 注意：clearNodeOutputs() 内部已经加锁。
	// 这里绝对不能再包一层 QMutexLocker —— 非递归锁，同线程重复加锁会把自己锁死，
	// 表现为「点停止后整个界面卡住」（主线程 wait() 永远等不到工作线程退出）。
	clearNodeOutputs();
}

void TaskItem::doTask()
{
	if (!m_graph.nodes.isEmpty())
	{
		executeGraphOnce();
	}
	else if (!m_tools.isEmpty())
	{
		const std::string tn = m_taskName.toStdString();
		// 兼容旧线性执行（无图任务）
		for (FrameToolBase* tool : m_tools)
		{
			if (m_stop)
				return;
			const std::string name = tool->ToolName();
			VFL_DEBUG("task") << "块[" << tn << "] 工具[" << name << "] 进入";
			{
				QMutexLocker lock(&m_outputMutex);
				m_toolStates[tool] = NodeRunState::Running;
			}
			const ToolResult r = tool->execute();
			{
				QMutexLocker lock(&m_outputMutex);
				m_toolStates[tool] = (r == ToolResult::ToolOk) ? NodeRunState::Success : NodeRunState::Failed;
			}
			if (r == ToolResult::ToolOk)
				VFL_DEBUG("task") << "块[" << tn << "] 工具[" << name << "] 结束";
			else if (r == ToolResult::ToolError)
			{
				const std::string why = tool->LastError();
				if (!why.empty())
					VFL_ERROR("task") << "块[" << tn << "] 工具[" << name << "] 失败：" << why;
				else
					VFL_ERROR("task") << "块[" << tn << "] 工具[" << name << "] 失败";
			}
			else
				VFL_WARN("task") << "块[" << tn << "] 工具[" << name << "] 中断";
			if (m_stop)
				return;
		}
	}
}

void TaskItem::executeGraphOnce()
{
	QHash<QString, NodeData> noExternal;
	const ToolResult r = runGraph(m_graph, noExternal, nullptr);
	if (r == ToolResult::ToolOk)
		m_frameCounter.fetch_add(1);
}

std::vector<FTerminal> TaskItem::blockTerminals() const
{
	return graphTerminals(m_graph);
}

ToolResult TaskItem::runGraph(TaskGraph& graph,
                              const QHash<QString, NodeData>& externalIn,
                              QHash<QString, NodeData>* externalOut)
{
	// ---- 结构快照 ----
	// graph.nodes / graph.edges 是界面在改的数据，执行期间不能直接遍历：
	// 界面上删个节点、加条连线就可能让 vector 重分配，遍历到一半就是野指针。
	// 这里在锁内拍一份拷贝，本轮执行全程只看快照。
	struct NodeSnap
	{
		QString                        id;
		QString                        title;    // 显示标题（记录 path 用）
		std::shared_ptr<FrameToolBase> tool;
		std::shared_ptr<TaskGraph>     subGraph;
		PortConfig                     portConfig; // 容器终端过滤要用
	};
	std::vector<NodeSnap> nodes;
	QVector<GraphEdgeData> edges;
	QStringList order;
	{
		QMutexLocker lock(&m_nodeMutex);

		for (const GraphNodeData& n : graph.nodes)
			nodes.push_back({ n.id, n.title, n.tool, n.subGraph, n.portConfig });
		edges = graph.edges;

		QString cycle;
		if (!graph.topoOrder(order, &cycle))
		{
			m_currentNodeId = cycle;
			return ToolResult::ToolError;
		}
	}

	// 按 id 从快照里找节点
	const auto findSnap = [&nodes](const QString& id) -> const NodeSnap* {
		for (const NodeSnap& n : nodes)
			if (n.id == id)
				return &n;
		return nullptr;
	};

	const std::string tn = m_taskName.toStdString();
	ToolResult overall = ToolResult::ToolOk;

	for (const QString& id : order)
	{
		if (m_stop)
			return ToolResult::ToolInterrupted;

		const NodeSnap* node = findSnap(id);
		if (!node || (!node->tool && !node->subGraph))
			continue;

		// 终端类型查表（记录里要带 PinType，界面按类型过滤显示下拉）
		GraphNodeData typeProbe; // 只读探查：不外传、不改图
		typeProbe.id = node->id;
		typeProbe.title = node->title;
		typeProbe.tool = node->tool;
		typeProbe.subGraph = node->subGraph;
		typeProbe.portConfig = node->portConfig;
		const std::vector<FTerminal> terms = nodeTerminals(typeProbe);
		const auto typeOf = [&terms](bool isInput, const QString& pin) -> int {
			for (const FTerminal& t : terms)
				if (t.isInput == isInput && QString::fromStdString(t.name) == pin)
					return static_cast<int>(t.type);
			return static_cast<int>(PinType::Any);
		};

		// 1) 图内连线来的输入
		std::map<std::string, NodeData> inputs;
		std::vector<PendingRecordInput> patchInputs;
		for (const auto& e : edges)
		{
			if (e.toNode != id)
				continue;
			NodeData value;
			bool hasValue = false;
			{
				QMutexLocker lock(&m_outputMutex);
				const auto nodeIt = m_nodeOutputs.constFind(e.fromNode);
				if (nodeIt == m_nodeOutputs.constEnd())
					continue;
				const auto pinIt = nodeIt->find(e.fromPin.toStdString());
				if (pinIt == nodeIt->end())
					continue;
				value = pinIt->second;
				hasValue = true;
			}
			if (!hasValue)
				continue;
			inputs[e.toPin.toStdString()] = value;

			PendingRecordInput pi;
			pi.name = e.toPin;
			pi.fromNodeId = e.fromNode;
			pi.fromPin = e.fromPin;
			pi.type = typeOf(true, e.toPin);
			pi.value = value;
			patchInputs.push_back(pi);
		}

		// 2) 容器外部喂进来的输入（key = "nodeId.pinName"）
		for (auto it = externalIn.constBegin(); it != externalIn.constEnd(); ++it)
		{
			const QString key = it.key();
			const int dot = key.indexOf(QLatin1Char('.'));
			if (dot <= 0)
				continue;
			if (key.left(dot) != id)
				continue;
			const QString pin = key.mid(dot + 1);
			inputs[pin.toStdString()] = it.value();

			PendingRecordInput pi;
			pi.name = pin;
			pi.type = typeOf(true, pin);
			pi.value = it.value();
			patchInputs.push_back(pi);
		}

		{
			QMutexLocker lock(&m_outputMutex);
			m_currentNodeId = id;
			m_nodeStates[id] = NodeRunState::Running;
		}

		std::map<std::string, NodeData> outputs;
		ToolResult r = ToolResult::ToolError;
		const std::string name = node->subGraph ? std::string("ToolBlock") : node->tool->ToolName();
		if (node->subGraph)
		{
			// ToolBlock：把对外输入按映射喂进子图，递归执行
			GraphNodeData snapNode;      // blockPortBindings 需要 GraphNodeData
			snapNode.id = node->id;
			snapNode.subGraph = node->subGraph;
			snapNode.portConfig = node->portConfig;

			QHash<QString, NodeData> subIn;
			for (const BlockPortBinding& b : blockPortBindings(snapNode))
			{
				if (!b.isInput)
					continue;
				auto it = inputs.find(b.terminalName);
				if (it != inputs.end())
					subIn.insert(b.nodeId + QLatin1Char('.') + b.pinName, it->second);
			}

			QHash<QString, NodeData> subOut;
			r = runGraph(*node->subGraph, subIn, &subOut);

			if (r == ToolResult::ToolOk)
			{
				for (const BlockPortBinding& b : blockPortBindings(snapNode))
				{
					if (b.isInput)
						continue;
					auto it = subOut.constFind(b.nodeId + QLatin1Char('.') + b.pinName);
					if (it != subOut.constEnd())
						outputs[b.terminalName] = it.value();
				}
			}
		}
		else
		{
			// 快照里已经持有一份 shared_ptr：界面替换实例后，这份仍然有效
			r = node->tool ? node->tool->execute(inputs, outputs) : ToolResult::ToolError;
		}

		// 记录快照入队（成功才写：失败保留上一轮的好结果，界面不会闪空）
		if (r == ToolResult::ToolOk)
		{
			PendingNodeRecord patch;
			patch.nodeId = id;
			const QString nodeTitle = node->title.isEmpty()
				? (node->tool ? QString::fromStdString(node->tool->ToolName()) : id)
				: node->title;
			patch.title = m_taskName.isEmpty() ? nodeTitle
			                                   : (m_taskName + QLatin1Char('.') + nodeTitle);
			patch.inputs = std::move(patchInputs);
			for (const auto& kv : outputs)
			{
				PendingRecordOutput po;
				po.name = QString::fromStdString(kv.first);
				po.type = typeOf(false, po.name);
				po.value = kv.second;
				po.byRef = (node->tool && !node->subGraph)
					&& node->tool->outputByReference(kv.first);
				patch.outputs.push_back(po);
			}
			QMutexLocker rlock(&m_recordMutex);
			m_pendingRecords.insert(id, patch); // 每节点只留最新一条
		}

		{
			QMutexLocker lock(&m_outputMutex);
			m_nodeOutputs[id] = std::move(outputs);
			m_nodeStates[id] = (r == ToolResult::ToolOk) ? NodeRunState::Success : NodeRunState::Failed;
		}

		if (r == ToolResult::ToolOk)
			VFL_DEBUG("task") << "块[" << tn << "] 节点[" << id.toStdString() << "] 工具[" << name << "] 结束";
		else if (r == ToolResult::ToolError)
		{
			{
				const std::string why = (!node->subGraph && node->tool) ? node->tool->LastError() : std::string();
				if (!why.empty())
					VFL_ERROR("task") << "块[" << tn << "] 节点[" << id.toStdString() << "] 工具[" << name << "] 失败：" << why;
				else
					VFL_ERROR("task") << "块[" << tn << "] 节点[" << id.toStdString() << "] 工具[" << name << "] 失败";
			}
			overall = ToolResult::ToolError;
		}
		else
			VFL_WARN("task") << "块[" << tn << "] 节点[" << id.toStdString() << "] 工具[" << name << "] 中断";
	}

	// 把子图里所有节点的输出带出去，供外层按映射取
	if (externalOut)
	{
		QMutexLocker lock(&m_outputMutex);
		for (const NodeSnap& n : nodes)
		{
			const auto it = m_nodeOutputs.constFind(n.id);
			if (it == m_nodeOutputs.constEnd())
				continue;
			for (const auto& kv : it.value())
				externalOut->insert(n.id + QLatin1Char('.') + QString::fromStdString(kv.first), kv.second);
		}
	}

	return overall;
}

void TaskItem::runOnce()
{
	m_stop = false;
	doTask();
}

ToolResult TaskItem::runNodeOnce(const QString& nodeId, const std::map<std::string, NodeData>& inputs,
	std::map<std::string, NodeData>* outputs)
{
	// 任务在跑的时候，工作线程会并发调同一批工具实例（工具不保证可重入），
	// 面板的「执行」直接放弃，由界面提示用户先停止任务。
	if (isRunning())
		return ToolResult::ToolError;

	GraphNodeData* node = m_graph.findNode(nodeId);
	if (!node || !node->tool)
		return ToolResult::ToolError;

	{
		QMutexLocker lock(&m_outputMutex);
		m_currentNodeId = nodeId;
		m_nodeStates[nodeId] = NodeRunState::Running;
	}

	std::map<std::string, NodeData> outs;
	const ToolResult r = node->tool->execute(inputs, outs);

	{
		QMutexLocker lock(&m_outputMutex);
		m_nodeOutputs[nodeId] = outs;
		m_nodeStates[nodeId] = (r == ToolResult::ToolOk) ? NodeRunState::Success : NodeRunState::Failed;
	}

	if (outputs)
		*outputs = std::move(outs);
	return r;
}

ToolResult TaskItem::runChainUpTo(const QString& targetNodeId)
{
	if (isRunning())
		return ToolResult::ToolError;

	QStringList order;
	if (!m_graph.topoOrder(order))
		return ToolResult::ToolError;

	for (const QString& id : order)
	{
		GraphNodeData* node = m_graph.findNode(id);
		if (!node || !node->tool)
			continue;

		std::map<std::string, NodeData> inputs;
		for (const auto& e : m_graph.edges)
		{
			if (e.toNode != id)
				continue;
			const GraphNodeData* up = m_graph.findNode(e.fromNode);
			if (!up)
				continue;
			auto it = up->outputs.find(e.fromPin.toStdString());
			if (it != up->outputs.end())
				inputs[e.toPin.toStdString()] = it->second;
		}

		const ToolResult r = runNodeOnce(id, inputs, nullptr);
		if (id == targetNodeId)
			return r;
		// 上游失败不阻断：下游可能仍有默认行为，失败交由目标节点的结果体现
	}
	return ToolResult::ToolError; // 目标节点不在图里
}

void TaskItem::clearNodeOutputs()
{
	QMutexLocker lock(&m_outputMutex);
	m_nodeOutputs.clear();
}

std::shared_ptr<FrameToolBase> TaskItem::acquireTool(const QString& nodeId) const
{
	QMutexLocker lock(&m_nodeMutex);
	const GraphNodeData* n = m_graph.findNode(nodeId);
	return n ? n->tool : nullptr;
}

bool TaskItem::replaceTool(const QString& nodeId, std::shared_ptr<FrameToolBase> tool)
{
	QMutexLocker lock(&m_nodeMutex);
	GraphNodeData* n = m_graph.findNode(nodeId);
	if (!n)
		return false;
	n->tool = std::move(tool);
	return true;
}

bool TaskItem::snapshotNodeOutputs(const QString& nodeId, std::map<std::string, NodeData>& out) const
{
	QMutexLocker lock(&m_outputMutex);
	const auto it = m_nodeOutputs.constFind(nodeId);
	if (it == m_nodeOutputs.constEnd())
		return false;
	out = it.value();
	return true;
}

QHash<QString, PendingNodeRecord> TaskItem::takePendingRecords()
{
	QMutexLocker lock(&m_recordMutex);
	QHash<QString, PendingNodeRecord> out;
	out.swap(m_pendingRecords);
	return out;
}

int TaskItem::frameCounter() const
{
	return m_frameCounter.load();
}

QString TaskItem::currentNodeId() const
{
	QMutexLocker lock(&m_outputMutex);
	return m_currentNodeId;
}

QHash<QString, NodeRunState> TaskItem::nodeRunStates() const
{
	QMutexLocker lock(&m_outputMutex);
	return m_nodeStates;
}

QVector<TaskItem::ToolRunState> TaskItem::toolRunStates() const
{
	QVector<ToolRunState> result;
	QMutexLocker lock(&m_outputMutex);
	if (!m_graph.nodes.isEmpty())
	{
		for (const auto& n : m_graph.nodes)
		{
			ToolRunState ts;
			if (!n.title.isEmpty())
				ts.name = n.title;
			else if (n.tool)
				ts.name = QString::fromStdString(n.tool->ToolName());
			else
				ts.name = n.id;
			ts.state = m_nodeStates.value(n.id, NodeRunState::Idle);
			result.append(ts);
		}
	}
	else
	{
		for (FrameToolBase* tool : m_tools)
		{
			ToolRunState ts;
			ts.name = QString::fromStdString(tool->ToolName());
			ts.state = m_toolStates.value(tool, NodeRunState::Idle);
			result.append(ts);
		}
	}
	return result;
}

void TaskItem::setFrameIntervalMs(int ms)
{
	if (ms < 1)
		ms = 1;
	m_frameIntervalMs.store(ms);
}

int TaskItem::frameIntervalMs() const
{
	return m_frameIntervalMs.load();
}

TaskGraph& TaskItem::graph()
{
	return m_graph;
}

void TaskItem::setGraph(const TaskGraph& g)
{
	m_graph = g;
}

void TaskItem::registerQueue()
{
	if (!m_dataQueue || m_taskName.isEmpty())
		return;
	FrameDataQueueRegistry::instance().registerQueue(
		m_taskName.toStdString(), m_dataQueue);
}

// —— 任务名 ——
QString TaskItem::taskName() const
{
	return m_taskName;
}

void TaskItem::setTaskName(const QString& name)
{
	if (m_taskName == name)
		return;
	m_taskName = name;
	registerQueue();
	// 回填到所有工具（FrameDeQueueTool 据此默认从本任务队列读取）
	for (FrameToolBase* tool : m_tools)
		tool->setOwnerQueueName(m_taskName.toStdString());
}

// —— 工具列表 ——
void TaskItem::addTool(FrameToolBase* tool)
{
	if (!tool)
		return;
	m_tools.append(tool);
	if (!m_taskName.isEmpty())
		tool->setOwnerQueueName(m_taskName.toStdString());
}

void TaskItem::addToolAt(int index, FrameToolBase* tool)
{
	if (!tool)
		return;
	m_tools.insert(index, tool);
	if (!m_taskName.isEmpty())
		tool->setOwnerQueueName(m_taskName.toStdString());
}

void TaskItem::removeToolAt(int index)
{
	if (index < 0 || index >= m_tools.size())
		return;
	m_tools.removeAt(index);
}

void TaskItem::removeTool(QString toolName)
{
	for (int i = 0; i < m_tools.size(); ++i)
	{
		if (m_tools[i]->ToolName() == toolName.toStdString())
		{
			m_tools.removeAt(i);
			return;
		}
	}
}

FrameToolBase* TaskItem::getTool(QString toolName)
{
	for (FrameToolBase* tool : m_tools)
	{
		if (tool->ToolName() == toolName.toStdString())
			return tool;
	}
	return nullptr;
}

FrameToolBase* TaskItem::getToolAt(int index)
{
	if (index < 0 || index >= m_tools.size())
		return nullptr;
	return m_tools[index];
}

QVector<FrameToolBase*> TaskItem::getTools()
{
	return m_tools;
}

void TaskItem::setTools(QVector<FrameToolBase*> tools)
{
	m_tools = tools;
	if (!m_taskName.isEmpty())
	{
		for (FrameToolBase* tool : m_tools)
			tool->setOwnerQueueName(m_taskName.toStdString());
	}
}

void TaskItem::clearTools()
{
	m_tools.clear();
}

// —— 相机 ——
void TaskItem::addCamera(FrameCameraBase* camera)
{
	if (camera)
		m_cameras.append(camera);
}

void TaskItem::addCameraAt(int index, FrameCameraBase* camera)
{
	if (camera)
		m_cameras.insert(index, camera);
}

void TaskItem::removeCameraAt(int index)
{
	if (index < 0 || index >= m_cameras.size())
		return;
	m_cameras.removeAt(index);
}

// —— 队列 ——
std::any TaskItem::dequeueData()
{
	if (!m_dataQueue)
		return {};
	std::any out;
	m_dataQueue->dequeue(out);
	return out;
}

std::shared_ptr<FrameDataQueue> TaskItem::dataQueue() const
{
	return m_dataQueue;
}
