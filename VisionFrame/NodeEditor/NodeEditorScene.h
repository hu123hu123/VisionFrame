#pragma once

#include <QGraphicsScene>
#include <QHash>
#include "Graph/TaskGraph.h"

class NodeGraphicsItem;
class PinItem;
class WireItem;

// 蓝图编辑器场景：维护 TaskGraph 与图形项的同步，处理节点增删、连线。
class NodeEditorScene : public QGraphicsScene
{
    Q_OBJECT
public:
    explicit NodeEditorScene(QObject* parent = nullptr);

    void setGraph(TaskGraph* g);
    TaskGraph* graph() const { return m_graph; }

    void rebuild();
    // 工具的终端集合变了（如终端数量增减）：清理失效连线并重建节点图元。
    // 节点位置由 GraphNodeData::pos 保存，重建后不会跑位。
    void refreshNodePins(const QString& nodeId);
    void addNode(const QString& typeId, const QPointF& scenePos);

    void applyRunStates(const QHash<QString, NodeRunState>& states);
    // 把某节点加锁取到的 outputs 快照交给节点缓存并重绘（由宿主定时器驱动）
    void updateNodeValues(const QString& nodeId, const std::map<std::string, NodeData>& outputs);

    bool editEnabled() const { return m_editEnabled; }
    void setEditEnabled(bool b); // 定义在 cpp：还要同步节点的可拖动标志

signals:
    void graphChanged();
    void nodeEditRequested(const QString& nodeId);
    // 右键某个节点：请求弹出上下文菜单（由宿主装配，场景不关心菜单内容）
    void nodeContextMenuRequested(const QString& nodeId, const QPoint& screenPos);
    // 右键空白处：请求弹出"添加节点"菜单
    void blankContextMenuRequested(const QPoint& screenPos, const QPointF& scenePos);

public slots:
    void deleteSelection();

protected:
    void contextMenuEvent(QGraphicsSceneContextMenuEvent* event) override;

private slots:
    void onWireDragStarted(PinItem* pin);
    void onWireDragMoved(PinItem* pin, const QPointF& scenePos);
    void onWireDragEnded(PinItem* pin, const QPointF& scenePos);

private:
    void addWireItem(const GraphEdgeData& e);
    void tryConnect(PinItem* from, PinItem* to);

    TaskGraph* m_graph{ nullptr };
    QHash<QString, NodeGraphicsItem*> m_nodeItems;
    PinItem* m_wireSource{ nullptr };
    WireItem* m_tempWire{ nullptr };
    bool m_editEnabled{ true };
};