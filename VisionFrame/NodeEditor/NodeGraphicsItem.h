#pragma once

#include <QGraphicsObject>
#include <QPair>
#include <QHash>
#include <QList>
#include <vector>
#include "FrameToolBase.h"
#include "Graph/TaskGraph.h"

class PinItem;

// 蓝图式节点：圆角矩形 + 分类着色标题栏 + 左右终端。
class NodeGraphicsItem : public QGraphicsObject
{
    Q_OBJECT
public:
    NodeGraphicsItem(GraphNodeData* node, QGraphicsItem* parent = nullptr);

    QRectF boundingRect() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

    QString nodeId() const { return m_id; }
    GraphNodeData* nodeData() { return m_node; }

    PinItem* inputPin(const QString& name);
    PinItem* outputPin(const QString& name);
    PinItem* findPin(const QString& name);
    QList<PinItem*> pinItems() const;

    void setRunState(NodeRunState s);

    // 由主线程在加锁取到 outputs 快照后调用；节点只缓存格式化好的文本，
    // 绝不在 paint 里直接读 node->outputs（那是工作线程在写的，会竞争崩溃）。
    void setValueSnapshot(const std::map<std::string, NodeData>& outputs);

signals:
    void editRequested(const QString& nodeId);
    void positionChanged();

protected:
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent* e) override;
    QVariant itemChange(GraphicsItemChange change, const QVariant& value) override;

private:
    void layoutPins();
    // 节点底部要显示几行「终端当前值」（最多 3 行，只算有值的输出终端）
    int valueRows() const;
    static double valueRowHeight() { return 14.0; }
    QRectF bodyRect() const;
    double computeBodyWidth(const QString& title) const;

    GraphNodeData* m_node;
    QString m_id;
    QString m_category;
    std::vector<FTerminal> m_inputs;
    std::vector<FTerminal> m_outputs;
    QHash<QString, PinItem*> m_inputPins;
    QHash<QString, PinItem*> m_outputPins;
    NodeRunState m_runState{ NodeRunState::Idle };
    QVector<QPair<QString, QString>> m_valueTexts; // (终端名, 值文本)

    double m_width{ 180.0 };
    double m_titleH{ 22.0 };
    double m_pinH{ 20.0 };
};