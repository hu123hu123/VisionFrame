#include "NodeEditorScene.h"
#include <set>
#include <QGraphicsSceneContextMenuEvent>
#include "Graph/ToolBlock.h"
#include "NodeGraphicsItem.h"
#include "PinItem.h"
#include "WireItem.h"
#include "ToolFactory.h"
#include <QDebug>
#include "FrameLog.h"

NodeEditorScene::NodeEditorScene(QObject* parent)
    : QGraphicsScene(parent)
{
    setItemIndexMethod(QGraphicsScene::NoIndex);
    setSceneRect(-10000, -10000, 20000, 20000);
}

void NodeEditorScene::setGraph(TaskGraph* g)
{
    m_graph = g;
    rebuild();
}

void NodeEditorScene::setEditEnabled(bool b)
{
    m_editEnabled = b;
    // 运行中仍然可以看、可以选，但不能拖动节点改变布局
    for (NodeGraphicsItem* item : m_nodeItems)
        if (item)
            item->setFlag(QGraphicsItem::ItemIsMovable, b);
}

void NodeEditorScene::rebuild()
{
    clear();
    m_nodeItems.clear();
    m_wireSource = nullptr;
    m_tempWire = nullptr;

    if (!m_graph)
        return;

    for (auto& n : m_graph->nodes)
    {
        auto* item = new NodeGraphicsItem(&n);
        connect(item, &NodeGraphicsItem::editRequested, this, &NodeEditorScene::nodeEditRequested);
        addItem(item);
        m_nodeItems.insert(n.id, item);

        const QList<PinItem*> pins = item->pinItems();
        for (PinItem* pin : pins)
        {
            connect(pin, &PinItem::wireDragStarted, this, &NodeEditorScene::onWireDragStarted);
            connect(pin, &PinItem::wireDragMoved, this, &NodeEditorScene::onWireDragMoved);
            connect(pin, &PinItem::wireDragEnded, this, &NodeEditorScene::onWireDragEnded);
        }
    }

    for (const auto& e : m_graph->edges)
        addWireItem(e);
}

void NodeEditorScene::updateNodeValues(const QString& nodeId,
                                       const std::map<std::string, NodeData>& outputs)
{
    if (NodeGraphicsItem* item = m_nodeItems.value(nodeId))
        item->setValueSnapshot(outputs);
}

void NodeEditorScene::refreshNodePins(const QString& nodeId)
{
    if (!m_graph)
        return;

    GraphNodeData* node = m_graph->findNode(nodeId);
    if (!node || (!node->tool && !node->subGraph))
        return;

    // 1) 按当前 GetTerminals() 清理引用了已消失终端的边
    std::set<QString> inPins, outPins;
    const std::vector<FTerminal> ports = nodeTerminals(*node);
    for (const FTerminal& p : ports)
        (p.isInput ? inPins : outPins).insert(QString::fromStdString(p.name));

    bool edgeRemoved = false;
    for (int i = m_graph->edges.size() - 1; i >= 0; --i)
    {
        const GraphEdgeData& e = m_graph->edges[i];
        const bool badFrom = (e.fromNode == nodeId && outPins.find(e.fromPin) == outPins.end());
        const bool badTo = (e.toNode == nodeId && inPins.find(e.toPin) == inPins.end());
        if (badFrom || badTo)
        {
            // 静默删边最坑：参数驱动终端集合变化（如 numberToFind 调小后 Result* 不再声明）会走到这里，
            // 用户只看到线没了，留条日志方便定位「连线自己消失」
            VFL_WARN("graph") << "drop edge " << e.fromNode.toStdString() << "." << e.fromPin.toStdString()
                              << " -> " << e.toNode.toStdString() << "." << e.toPin.toStdString();
            m_graph->edges.removeAt(i);
            edgeRemoved = true;
        }
    }

    // 2) 记住选中项，整场景重建后恢复
    QSet<QString> selected;
    for (QGraphicsItem* item : selectedItems())
        if (auto* ni = dynamic_cast<NodeGraphicsItem*>(item))
            selected.insert(ni->nodeId());

    rebuild();

    for (const QString& id : selected)
        if (auto* ni = m_nodeItems.value(id))
            ni->setSelected(true);

    if (edgeRemoved)
        emit graphChanged();
}

void NodeEditorScene::addNode(const QString& typeId, const QPointF& scenePos)
{
    if (!m_graph)
        return;
    FrameToolBase* tool = ToolFactory::instance().create(typeId.toStdString());
    if (!tool)
        return;

    GraphNodeData n;
    n.id = m_graph->newId();
    n.toolTypeId = typeId;
    n.title = QString::fromStdString(ToolFactory::instance().displayName(typeId.toStdString()));
    n.pos = scenePos;
    n.tool.reset(tool);
    normalizePortConfig(n); // 终端模型 v2：补 GUID / 迁移 v1 removed·added（默认隐藏项按 visibleByDefault 判定）
    m_graph->nodes.append(n);

    rebuild();
    emit graphChanged();
}

void NodeEditorScene::applyRunStates(const QHash<QString, NodeRunState>& states)
{
    for (auto it = m_nodeItems.begin(); it != m_nodeItems.end(); ++it)
        it.value()->setRunState(states.value(it.key(), NodeRunState::Idle));
}

void NodeEditorScene::contextMenuEvent(QGraphicsSceneContextMenuEvent* event)
{
    if (auto* item = dynamic_cast<NodeGraphicsItem*>(itemAt(event->scenePos(), QTransform())))
    {
        emit nodeContextMenuRequested(item->nodeId(), event->screenPos());
        event->accept();
        return;
    }
    // 空白处：交给宿主弹"添加节点"菜单
    emit blankContextMenuRequested(event->screenPos(), event->scenePos());
    event->accept();
}

void NodeEditorScene::deleteSelection()
{
    if (!m_editEnabled || !m_graph)
        return;

    bool changed = false;
    const QList<QGraphicsItem*> sel = selectedItems();
    for (QGraphicsItem* it : sel)
    {
        if (auto* ni = dynamic_cast<NodeGraphicsItem*>(it))
        {
            const QString id = ni->nodeId();
            if (ni->nodeData())
                ni->nodeData()->tool = nullptr; // 归还所有权（shared_ptr 自动释放）
            for (int i = m_graph->edges.size() - 1; i >= 0; --i)
                if (m_graph->edges[i].fromNode == id || m_graph->edges[i].toNode == id)
                    m_graph->edges.removeAt(i);
            for (int i = m_graph->nodes.size() - 1; i >= 0; --i)
                if (m_graph->nodes[i].id == id)
                    m_graph->nodes.removeAt(i);
            changed = true;
        }
        else if (auto* wi = dynamic_cast<WireItem*>(it))
        {
            const QString eid = wi->edgeId();
            if (!eid.isEmpty())
            {
                for (int i = m_graph->edges.size() - 1; i >= 0; --i)
                    if (m_graph->edges[i].id == eid)
                    {
                        m_graph->edges.removeAt(i);
                        changed = true;
                        break;
                    }
            }
        }
    }

    if (changed)
    {
        rebuild();
        emit graphChanged();
    }
}

void NodeEditorScene::onWireDragStarted(PinItem* pin)
{
    if (!m_editEnabled || !m_graph)
        return;
    m_wireSource = pin;
    m_tempWire = new WireItem(pin, pin->centerScenePos());
    addItem(m_tempWire);
}

void NodeEditorScene::onWireDragMoved(PinItem* pin, const QPointF& scenePos)
{
    Q_UNUSED(pin);
    if (m_tempWire)
        m_tempWire->setEndPoint(scenePos);
}

void NodeEditorScene::onWireDragEnded(PinItem* pin, const QPointF& scenePos)
{
    Q_UNUSED(pin);
    if (m_tempWire)
    {
        removeItem(m_tempWire);
        delete m_tempWire;
        m_tempWire = nullptr;
    }

    PinItem* target = dynamic_cast<PinItem*>(itemAt(scenePos, QTransform()));
    if (m_wireSource && target && target != m_wireSource && target->isInput())
        tryConnect(m_wireSource, target);

    m_wireSource = nullptr;
}

void NodeEditorScene::tryConnect(PinItem* from, PinItem* to)
{
    if (!m_graph || from->isInput() || !to->isInput())
        return;

    QString why;
    if (!m_graph->canConnect(from->nodeId(), from->name(), to->nodeId(), to->name(), &why))
    {
        qDebug().noquote() << "连线被拒绝:" << why;
        return;
    }

    GraphEdgeData e;
    e.id = m_graph->newId();
    e.fromNode = from->nodeId();
    e.fromPin = from->name();
    e.toNode = to->nodeId();
    e.toPin = to->name();
    m_graph->edges.append(e);

    addWireItem(e);
    emit graphChanged();
}

void NodeEditorScene::addWireItem(const GraphEdgeData& e)
{
    NodeGraphicsItem* fn = m_nodeItems.value(e.fromNode);
    NodeGraphicsItem* tn = m_nodeItems.value(e.toNode);
    if (!fn || !tn)
        return;
    PinItem* fp = fn->outputPin(e.fromPin);
    PinItem* tp = tn->inputPin(e.toPin);
    if (!fp || !tp)
        return;

    auto* w = new WireItem(fp, tp);
    w->setEdgeId(e.id);
    addItem(w);
}