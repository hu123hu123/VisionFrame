#include "NodeGraphicsItem.h"
#include "Plane3D.h"
#include "PointCloud.h"
#include "Graph/ToolBlock.h"
#include "PinItem.h"
#include "NodeEditor/Style.h"
#include <opencv2/core.hpp>
#include <any>
#include "ToolFactory.h"
#include <QPainter>
#include <QFontMetrics>
#include <QGraphicsSceneMouseEvent>

NodeGraphicsItem::NodeGraphicsItem(GraphNodeData* node, QGraphicsItem* parent)
    : QGraphicsObject(parent), m_node(node), m_id(node ? node->id : QString())
{
    setFlag(ItemIsMovable, true);
    setFlag(ItemIsSelectable, true);
    setFlag(ItemSendsGeometryChanges, true);

    QString title;
    if (node && (node->tool || node->subGraph)) // 容器节点没有 tool，但同样要建终端
    {
        const std::vector<FTerminal> ports = nodeTerminals(*node);
        for (const auto& p : ports)
        {
            if (p.isInput)
                m_inputs.push_back(p);
            else
                m_outputs.push_back(p);
        }

        if (node->subGraph)
        {
            // ToolBlock 容器：独立配色 + ▣ 标记，和普通工具区分开
            m_category = QStringLiteral("容器");
        }
        else
        {
            const ToolEntry* e = ToolFactory::instance().find(node->toolTypeId.toStdString());
            m_category = e ? QString::fromStdString(e->category) : QString();
        }

        title = node->title;
        if (node->subGraph && !title.isEmpty())
            title = QString::fromUtf8("\u25A3 ") + title; // ▣
    }

    m_width = computeBodyWidth(title);

    setPos(node ? node->pos : QPointF());
    layoutPins();
}

double NodeGraphicsItem::computeBodyWidth(const QString& title) const
{
    const QFontMetrics fm{ QFont() };
    QFont bold = QFont();
    bold.setBold(true);
    const QFontMetrics bfm{ bold };

    double maxIn = 0.0;
    for (const auto& p : m_inputs)
        maxIn = qMax(maxIn, double(fm.horizontalAdvance(QString::fromStdString(p.name))));
    double maxOut = 0.0;
    for (const auto& p : m_outputs)
        maxOut = qMax(maxOut, double(fm.horizontalAdvance(QString::fromStdString(p.name))));

    // 左右两栏，分别保证最长的输入/输出终端名有足够空间，并额外留余量避免贴边。
    double w = 2.0 * maxIn + 48.0;
    w = qMax(w, 2.0 * maxOut + 40.0);
    w = qMax(w, double(bfm.horizontalAdvance(title)) + 32.0);
    w = qMax(w, 160.0);
    return w;
}

void NodeGraphicsItem::setRunState(NodeRunState s)
{
    if (m_runState == s)
        return;
    m_runState = s;
    update();
}

namespace {

QString formatTerminalValue(const NodeData& data)
{
    if (const auto* c = std::any_cast<FPointCloudPtr>(&data))
        return (!c || !*c || (*c)->empty()) ? QString::fromUtf8("空点云")
                                            : QString::fromUtf8("%1 点").arg(qulonglong((*c)->size()));
    if (const auto* p = std::any_cast<FPlane3DPtr>(&data))
    {
        if (!p || !*p)
            return QString::fromUtf8("空平面");
        return QString::fromUtf8("n=(%1, %2, %3) d=%4")
            .arg((*p)->nx, 0, 'f', 3).arg((*p)->ny, 0, 'f', 3).arg((*p)->nz, 0, 'f', 3)
            .arg((*p)->offset, 0, 'f', 4);
    }
    if (const auto* m = std::any_cast<cv::Mat>(&data))
        return m->empty() ? QString::fromUtf8("空")
                          : QStringLiteral("%1x%2").arg(m->cols).arg(m->rows);
    if (const auto* d = std::any_cast<double>(&data))
        return QString::number(*d, 'f', 2);
    if (const auto* i = std::any_cast<int>(&data))
        return QString::number(*i);
    if (const auto* b = std::any_cast<bool>(&data))
        return *b ? QStringLiteral("true") : QStringLiteral("false");
    if (const auto* str = std::any_cast<std::string>(&data))
    {
        QString t = QString::fromStdString(*str);
        if (t.size() > 14)
            t = t.left(13) + QString::fromUtf8("…");
        return t;
    }
    return QString();
}

} // namespace

int NodeGraphicsItem::valueRows() const
{
    return qMin(m_valueTexts.size(), 3); // 最多 3 行，避免节点过高
}

void NodeGraphicsItem::setValueSnapshot(const std::map<std::string, NodeData>& outputs)
{
    QVector<QPair<QString, QString>> next;
    if (!outputs.empty())
    {
        for (const auto& pin : m_outputs)
        {
            auto it = outputs.find(pin.name);
            if (it == outputs.end())
                continue;
            const QString val = formatTerminalValue(it->second);
            if (val.isEmpty())
                continue;
            next.append(qMakePair(QString::fromStdString(pin.name), val));
            if (next.size() >= 3)
                break;
        }
    }

    if (next.size() == m_valueTexts.size())
    {
        bool same = true;
        for (int i = 0; i < next.size(); ++i)
            if (next[i] != m_valueTexts[i])
            {
                same = false;
                break;
            }
        if (same)
            return; // 值没变就不重绘
    }

    m_valueTexts = next;
    prepareGeometryChange(); // 高度可能变了
    update();
}

QRectF NodeGraphicsItem::bodyRect() const
{
    int rows = qMax<int>(m_inputs.size(), m_outputs.size());
    if (rows < 1)
        rows = 1;
    double h = m_titleH + rows * m_pinH + 8.0;
    const int vr = valueRows();
    if (vr > 0)
        h += vr * valueRowHeight() + 4.0;
    return QRectF(0, 0, m_width, h);
}

QRectF NodeGraphicsItem::boundingRect() const
{
    // 外扩 margin 覆盖选中/运行态描边，避免拖动时旧描边残留在 boundingRect 外形成拖影。
    return bodyRect().adjusted(-5.0, -5.0, 5.0, 5.0);
}

void NodeGraphicsItem::layoutPins()
{
    for (size_t i = 0; i < m_inputs.size(); ++i)
    {
        auto* pin = new PinItem(m_inputs[i], true, this);
        double y = m_titleH + i * m_pinH + m_pinH / 2.0;
        pin->setPos(0, y);
        m_inputPins.insert(pin->name(), pin);
    }
    for (size_t i = 0; i < m_outputs.size(); ++i)
    {
        auto* pin = new PinItem(m_outputs[i], false, this);
        double y = m_titleH + i * m_pinH + m_pinH / 2.0;
        pin->setPos(m_width, y);
        m_outputPins.insert(pin->name(), pin);
    }
}

PinItem* NodeGraphicsItem::findPin(const QString& name)
{
    PinItem* p = m_inputPins.value(name, nullptr);
    if (p)
        return p;
    return m_outputPins.value(name, nullptr);
}

PinItem* NodeGraphicsItem::inputPin(const QString& name)
{
    return m_inputPins.value(name, nullptr);
}

PinItem* NodeGraphicsItem::outputPin(const QString& name)
{
    return m_outputPins.value(name, nullptr);
}

QList<PinItem*> NodeGraphicsItem::pinItems() const
{
    QList<PinItem*> list = m_inputPins.values();
    list.append(m_outputPins.values());
    return list;
}

void NodeGraphicsItem::paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*)
{
    p->setRenderHint(QPainter::Antialiasing);
    QRectF r = bodyRect();

    // 主体
    p->setPen(QPen(NodeStyle::nodeBorder(), 1));
    p->setBrush(NodeStyle::nodeBody());
    p->drawRoundedRect(r, 5, 5);

    // 标题栏
    QRectF titleRect(r.left(), r.top(), r.width(), m_titleH);
    p->setPen(Qt::NoPen);
    p->setBrush(NodeStyle::categoryColor(m_category));
    p->drawRoundedRect(titleRect, 5, 5);
    p->drawRect(QRectF(titleRect.left(), titleRect.top() + 4.0, titleRect.width(), titleRect.height() - 4.0));

    p->setPen(NodeStyle::titleBarText());
    QFont f = p->font();
    f.setBold(true);
    p->setFont(f);
    p->drawText(titleRect, Qt::AlignCenter, m_node ? m_node->title : QString());
    p->setFont(QFont());

    // 终端名称
    const QList<PinItem*> pins = pinItems();
    for (PinItem* pin : pins)
    {
        double y = pin->y();
        p->setPen(NodeStyle::text());
        if (pin->isInput())
            p->drawText(QRectF(14.0, y - 8.0, m_width / 2.0 - 18.0, 16.0),
                Qt::AlignLeft | Qt::AlignVCenter, pin->name());
        else
            p->drawText(QRectF(m_width / 2.0, y - 8.0, m_width / 2.0 - 14.0, 16.0),
                Qt::AlignRight | Qt::AlignVCenter, pin->name());
    }

    // 底部：输出终端的当前值（只读缓存快照，不碰工作线程数据）
    if (!m_valueTexts.isEmpty())
    {
        QFont small = p->font();
        small.setPointSizeF(qMax(6.5, small.pointSizeF() - 2.0));
        p->setFont(small);
        p->setPen(QColor(0x7f, 0xc8, 0x7f));

        double y = m_titleH + qMax<double>(m_inputs.size(), m_outputs.size()) * m_pinH + 4.0;
        for (const auto& kv : m_valueTexts)
        {
            const QString line = kv.first + QLatin1Char(' ') + kv.second;
            p->drawText(QRectF(10.0, y, m_width - 20.0, valueRowHeight()),
                Qt::AlignLeft | Qt::AlignVCenter, line);
            y += valueRowHeight();
        }
        p->setFont(QFont());
    }

    // 运行态高亮描边：执行中=绿、失败=红，否则仅保留选中描边
    if (m_runState == NodeRunState::Running)
    {
        p->setPen(QPen(NodeStyle::activeBorder(), 2.5));
        p->setBrush(Qt::NoBrush);
        p->drawRoundedRect(r.adjusted(-3, -3, 3, 3), 7, 7);
    }
    else if (m_runState == NodeRunState::Failed)
    {
        p->setPen(QPen(NodeStyle::failBorder(), 2.5));
        p->setBrush(Qt::NoBrush);
        p->drawRoundedRect(r.adjusted(-3, -3, 3, 3), 7, 7);
    }
    else if (isSelected())
    {
        p->setPen(QPen(NodeStyle::selectBorder(), 2));
        p->setBrush(Qt::NoBrush);
        p->drawRoundedRect(r.adjusted(-2, -2, 2, 2), 6, 6);
    }
}

void NodeGraphicsItem::mouseDoubleClickEvent(QGraphicsSceneMouseEvent* e)
{
    emit editRequested(m_id);
    QGraphicsObject::mouseDoubleClickEvent(e);
}

QVariant NodeGraphicsItem::itemChange(GraphicsItemChange change, const QVariant& value)
{
    if (change == ItemPositionHasChanged)
    {
        if (m_node)
            m_node->pos = pos();
        emit positionChanged();
    }
    return QGraphicsObject::itemChange(change, value);
}