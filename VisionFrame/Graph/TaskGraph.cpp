#include "Graph/ToolBlock.h"
#include "TaskGraph.h"
#include "AppPath.h"
#include <QJsonDocument>
#include <QHash>
#include <QQueue>
#include <QUuid>

namespace
{
// 工具参数里的路径字段（工程 JSON 存相对软件目录的写法，工具运行只接收绝对路径）：
// 加载工程时相对→绝对交给工具；保存工程时绝对→相对写回 .vfproj。
// 这一步只在 UI/宿主层做，算法工具本体不感知相对路径（只按传入路径读写）。
const char* const kPathParamKeys[] = {
    "imagePath", "savePath", "path", "templatePath", "sourcePath", "scriptPath",
    "trainVisionDataPath", "depthPath", "colorPath"
};

void convertPathParams(QJsonObject& params, bool toAbsolute)
{
    for (const char* key : kPathParamKeys)
    {
        const QString k = QString::fromLatin1(key);
        if (!params.contains(k) || !params.value(k).isString())
            continue;
        const QString v = params.value(k).toString();
        if (v.trimmed().isEmpty())
            continue;
        const QString converted = toAbsolute ? vfpath::toAbsolute(v) : vfpath::toRelative(v);
        if (converted != v)
            params.insert(k, converted);
    }
}
} // namespace

QString TaskGraph::newId() const
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

const GraphNodeData* TaskGraph::findNode(const QString& id) const
{
    for (const auto& n : nodes)
        if (n.id == id)
            return &n;
    return nullptr;
}

GraphNodeData* TaskGraph::findNode(const QString& id)
{
    for (auto& n : nodes)
        if (n.id == id)
            return &n;
    return nullptr;
}

const GraphEdgeData* TaskGraph::inputEdge(const QString& toNode, const QString& toPin) const
{
    for (const auto& e : edges)
        if (e.toNode == toNode && e.toPin == toPin)
            return &e;
    return nullptr;
}

int TaskGraph::dropDanglingEdges()
{
    int removed = 0;
    for (int i = edges.size() - 1; i >= 0; --i)
    {
        const GraphEdgeData& e = edges.at(i);
        const GraphNodeData* fn = findNode(e.fromNode);
        const GraphNodeData* tn = findNode(e.toNode);
        bool bad = (!fn || !tn);
        if (!bad)
        {
            // 两端终端都必须仍存在且显示在节点上
            bool hasFrom = false;
            for (const FTerminal& t : nodeTerminals(*fn))
                if (!t.isInput && QString::fromStdString(t.name) == e.fromPin)
                {
                    hasFrom = true;
                    break;
                }
            bool hasTo = false;
            for (const FTerminal& t : nodeTerminals(*tn))
                if (t.isInput && QString::fromStdString(t.name) == e.toPin)
                {
                    hasTo = true;
                    break;
                }
            bad = (!hasFrom || !hasTo);
        }
        if (bad)
        {
            edges.removeAt(i);
            ++removed;
        }
    }
    return removed;
}

static bool getPort(const GraphNodeData& n, const QString& name, bool isInput, FTerminal& out)
{
    if (!n.tool)
        return false;
    const std::vector<FTerminal> ports = nodeTerminals(n);
    for (const auto& p : ports)
    {
        if (p.isInput == isInput && QString::fromStdString(p.name) == name)
        {
            out = p;
            return true;
        }
    }
    return false;
}

bool TaskGraph::canConnect(const QString& fromNode, const QString& fromPin,
                           const QString& toNode, const QString& toPin,
                           QString* why) const
{
    if (why) why->clear();
    const GraphNodeData* fn = findNode(fromNode);
    const GraphNodeData* tn = findNode(toNode);
    if (!fn || !tn)
    {
        if (why) *why = QString::fromUtf8("节点不存在");
        return false;
    }
    if (fromNode == toNode)
    {
        if (why) *why = QString::fromUtf8("不能连接自身");
        return false;
    }
    FTerminal fp, tp;
    if (!getPort(*fn, fromPin, false, fp))
    {
        if (why) *why = QString::fromUtf8("输出终端不存在");
        return false;
    }
    if (!getPort(*tn, toPin, true, tp))
    {
        if (why) *why = QString::fromUtf8("输入终端不存在");
        return false;
    }
    if (inputEdge(toNode, toPin))
    {
        if (why) *why = QString::fromUtf8("输入终端已有连线");
        return false;
    }
    if (fp.type != tp.type && fp.type != PinType::Any && tp.type != PinType::Any)
    {
        if (why) *why = QString::fromUtf8("终端类型不匹配");
        return false;
    }
    // 环检测：临时加入该边，若无法拓扑排序则有环。
    TaskGraph tmp = *this;
    GraphEdgeData e;
    e.id = "tmp";
    e.fromNode = fromNode;
    e.fromPin = fromPin;
    e.toNode = toNode;
    e.toPin = toPin;
    tmp.edges.append(e);
    QStringList order;
    if (!tmp.topoOrder(order, nullptr))
    {
        if (why) *why = QString::fromUtf8("会形成环");
        return false;
    }
    return true;
}

bool TaskGraph::topoOrder(QStringList& order, QString* cycleNode) const
{
    order.clear();
    QHash<QString, int> indeg;
    for (const auto& n : nodes)
        indeg[n.id] = 0;
    for (const auto& e : edges)
        if (indeg.contains(e.toNode))
            indeg[e.toNode]++;

    QQueue<QString> q;
    for (const auto& n : nodes)
        if (indeg.value(n.id) == 0)
            q.enqueue(n.id);

    int count = 0;
    while (!q.isEmpty())
    {
        QString id = q.dequeue();
        order.append(id);
        count++;
        for (const auto& e : edges)
        {
            if (e.fromNode == id && indeg.contains(e.toNode))
            {
                if (--indeg[e.toNode] == 0)
                    q.enqueue(e.toNode);
            }
        }
    }

    if (count < nodes.size())
    {
        if (cycleNode)
        {
            for (const auto& n : nodes)
                if (indeg.value(n.id) > 0)
                {
                    *cycleNode = n.id;
                    break;
                }
        }
        return false;
    }
    return true;
}

QJsonObject TaskGraph::toJson() const
{
    QJsonObject root;
    QJsonArray na;
    for (const auto& n : nodes)
    {
        QJsonObject o;
        o["id"] = n.id;
        o["type"] = n.toolTypeId;
        o["title"] = n.title;
        o["x"] = n.pos.x();
        o["y"] = n.pos.y();
        // 终端布局调整（v2：hiddenIds/shownIds/extraTerminals/labels），空配置不写
        if (!isPortConfigEmpty(n.portConfig))
            o["portConfig"] = portConfigToJson(n.portConfig);

        // ToolBlock：递归保存子图
        if (n.subGraph)
            o["subGraph"] = n.subGraph->toJson();

        if (n.tool)
        {
            const std::string ps = n.tool->SaveParamsToJson();
            if (!ps.empty())
            {
                QJsonDocument d = QJsonDocument::fromJson(QByteArray::fromStdString(ps));
                if (d.isObject())
                {
                    QJsonObject po = d.object();
                    convertPathParams(po, false); // 绝对路径 → 相对软件目录
                    o["params"] = po;
                }
            }
        }
        na.append(o);
    }
    QJsonArray ea;
    for (const auto& e : edges)
    {
        QJsonObject o;
        o["id"] = e.id;
        o["fromNode"] = e.fromNode;
        o["fromPin"] = e.fromPin;
        o["toNode"] = e.toNode;
        o["toPin"] = e.toPin;
        ea.append(o);
    }
    root["nodes"] = na;
    root["edges"] = ea;
    return root;
}

void TaskGraph::fromJson(const QJsonObject& obj, const std::function<FrameToolBase*(const QString&)>& factory)
{
    nodes.clear();
    edges.clear();
    const QJsonArray na = obj["nodes"].toArray();
    for (const auto& v : na)
    {
        const QJsonObject o = v.toObject();
        GraphNodeData n;
        n.id = o["id"].toString();
        if (n.id.isEmpty())
            n.id = newId();
        n.toolTypeId = o["type"].toString();
        n.title = o["title"].toString();
        n.pos = QPointF(o["x"].toDouble(), o["y"].toDouble());

        const QJsonObject pc = o["portConfig"].toObject();
        if (!pc.isEmpty())
            portConfigFromJson(pc, n.portConfig); // v2 直读；v1（removed/added/extra/labels）先暂存
        // ToolBlock：递归还原子图（此时 tool 仍为空）
        const QJsonObject sub = o["subGraph"].toObject();
        if (!sub.isEmpty())
        {
            n.subGraph = std::make_shared<TaskGraph>();
            n.subGraph->fromJson(sub, factory);
        }
        else if (factory)
        {
            n.tool.reset(factory(n.toolTypeId));
        }
        // 终端模型 v2：工具/子图就位后归一化（v1 迁移 hiddenIds/shownIds + 旧 v2 文件补 shownIds）
        normalizePortConfig(n);
        QJsonObject po = o["params"].toObject();
        if (!po.isEmpty() && n.tool)
        {
            convertPathParams(po, true); // 相对软件目录 → 绝对路径
            const std::string ps = QJsonDocument(po).toJson(QJsonDocument::Compact).toStdString();
            n.tool->LoadParamsFromJson(ps);
        }
        nodes.append(n);
    }
    const QJsonArray ea = obj["edges"].toArray();
    for (const auto& v : ea)
    {
        const QJsonObject o = v.toObject();
        GraphEdgeData e;
        e.id = o["id"].toString();
        if (e.id.isEmpty())
            e.id = newId();
        e.fromNode = o["fromNode"].toString();
        e.fromPin = o["fromPin"].toString();
        e.toNode = o["toNode"].toString();
        e.toPin = o["toPin"].toString();
        edges.append(e);
    }
}
