#include "Graph/PortConfig.h"

#include <QJsonArray>
#include <QJsonValue>
#include <QSet>
#include <QUuid>

#include <algorithm>

#include "Graph/NodeTerminals.h"
#include "Graph/TaskGraph.h"
#include "ToolEditorHost.h" // PortInfo

// =============================================================================
// 终端可见性 / 显示名
// =============================================================================

QString terminalKey(const FTerminal& t)
{
    return QString::fromStdString(terminalKeyOf(t));
}

bool isTerminalShown(const FTerminal& t, const PortConfig& cfg)
{
    // v2 语义：可见性只看 hiddenIds（默认隐藏的终端已在 normalize 时补进去）
    return !cfg.hiddenIds.contains(terminalKey(t));
}

std::vector<FTerminal> effectivePorts(FrameToolBase* tool, const PortConfig& cfg)
{
    std::vector<FTerminal> ports;
    if (tool)
        tool->GetTerminals(ports);

    // 补齐稳定键：工具声明的终端 id == name
    for (FTerminal& t : ports)
        if (t.id.empty())
            t.id = t.name;

    ports.erase(std::remove_if(ports.begin(), ports.end(), [&cfg](const FTerminal& p) {
                    return !isTerminalShown(p, cfg);
                }),
                ports.end());
    return ports;
}

QString portDisplayName(const QString& id, const PortConfig& cfg)
{
    const auto it = cfg.labels.constFind(id);
    return (it != cfg.labels.constEnd() && !it.value().isEmpty()) ? it.value() : id;
}

QString portDisplayName(const FTerminal& t, const PortConfig& cfg)
{
    const QString key = terminalKey(t);
    QString name = portDisplayName(key, cfg);
    if (name == key)
    {
        // 没有重命名：自定义终端优先用自己的 label，其次 name
        if (!t.label.empty())
            name = QString::fromStdString(t.label);
        else if (!t.name.empty())
            name = QString::fromStdString(t.name);
    }
    return name;
}

bool isPortConfigEmpty(const PortConfig& cfg)
{
    return cfg.hiddenIds.isEmpty() && cfg.extraTerminals.isEmpty() && cfg.labels.isEmpty()
           && cfg.legacyRemoved.isEmpty() && cfg.legacyAdded.isEmpty();
}

// =============================================================================
// 归一化 / 迁移
// =============================================================================

namespace
{

// v1 的 removed/added 用「终端名」记录，这里按 name 或 id 都能命中
bool legacyContains(const QStringList& list, const FTerminal& t)
{
    const QString name = QString::fromStdString(t.name);
    const QString key = terminalKey(t);
    return list.contains(name) || list.contains(key);
}

void hideKey(PortConfig& cfg, const QString& key)
{
    if (!key.isEmpty() && !cfg.hiddenIds.contains(key))
        cfg.hiddenIds.append(key);
}

} // namespace

void normalizePortConfig(GraphNodeData& node)
{
    PortConfig& cfg = node.portConfig;
    QSet<QString> legacyShownKeys; // v1 里被用户显式加回来的默认隐藏终端

    // 1) v1 → v2：removed/added 映射到 hiddenIds（每个终端只算一次，之后清空暂存）
    if (!cfg.legacyRemoved.isEmpty() || !cfg.legacyAdded.isEmpty())
    {
        const std::vector<FTerminal> all = allNodeTerminals(node);
        for (const FTerminal& t : all)
        {
            const bool removed = legacyContains(cfg.legacyRemoved, t);
            const bool added = legacyContains(cfg.legacyAdded, t);
            if (added)
                legacyShownKeys.insert(terminalKey(t));
            if (removed)
                hideKey(cfg, terminalKey(t));
            else if (!t.visibleByDefault && !added)
                hideKey(cfg, terminalKey(t)); // 默认隐藏且用户没加回来 → 隐藏
        }
        cfg.legacyRemoved.clear();
        cfg.legacyAdded.clear();
    }

    // 2) 自定义终端补齐 id / name / label
    for (ExtraTerminal& e : cfg.extraTerminals)
    {
        if (e.name.isEmpty())
            e.name = e.label;
        if (e.label.isEmpty())
            e.label = e.name;
        if (e.id.isEmpty())
            e.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }

    // 3) labels 按稳定键重键：旧格式里按 name 记的重命名搬到对应自定义终端上
    for (ExtraTerminal& e : cfg.extraTerminals)
    {
        const auto it = cfg.labels.constFind(e.name);
        if (it == cfg.labels.constEnd())
            continue;
        if (e.label.isEmpty() || e.label == e.name)
            e.label = it.value();
        cfg.labels.remove(e.name);
    }
    // 自定义终端的显示名在终端本体里；同步一份到 labels 便于统一查询
    for (const ExtraTerminal& e : cfg.extraTerminals)
        if (!e.label.isEmpty() && e.label != e.name)
            cfg.labels.insert(e.id, e.label);

    // 4) 默认隐藏的终端补进 hiddenIds（只做一次，normalized 之后不再重复）
    if (!cfg.normalized)
    {
        const std::vector<FTerminal> all = allNodeTerminals(node);
        for (const FTerminal& t : all)
            if (!t.visibleByDefault && !legacyShownKeys.contains(terminalKey(t)))
                hideKey(cfg, terminalKey(t));
        cfg.normalized = true;
    }
}

void migratePortConfigV1(const QJsonObject& pc, GraphNodeData& node)
{
    portConfigFromJson(pc, node.portConfig);
    normalizePortConfig(node);
}

// =============================================================================
// JSON 读写（写盘一律 v2）
// =============================================================================

QJsonObject portConfigToJson(const PortConfig& cfg)
{
    QJsonObject pc;
    pc["v"] = 2;
    if (!cfg.hiddenIds.isEmpty())
        pc["hiddenIds"] = QJsonArray::fromStringList(cfg.hiddenIds);

    if (!cfg.extraTerminals.isEmpty())
    {
        QJsonArray arr;
        for (const ExtraTerminal& e : cfg.extraTerminals)
        {
            QJsonObject eo;
            eo["id"] = e.id;
            eo["name"] = e.name;
            eo["label"] = e.label;
            if (!e.description.isEmpty())
                eo["description"] = e.description;
            eo["type"] = e.type;
            eo["isInput"] = e.isInput;
            if (!e.value.isEmpty())
                eo["value"] = e.value;
            if (!e.bindingNodeId.isEmpty() || !e.bindingPin.isEmpty())
            {
                QJsonObject bo;
                bo["nodeId"] = e.bindingNodeId;
                bo["pin"] = e.bindingPin;
                eo["binding"] = bo;
            }
            arr.append(eo);
        }
        pc["extraTerminals"] = arr;
    }

    if (!cfg.labels.isEmpty())
    {
        QJsonObject lo;
        for (auto it = cfg.labels.constBegin(); it != cfg.labels.constEnd(); ++it)
            if (!it.key().isEmpty() && !it.value().isEmpty())
                lo[it.key()] = it.value();
        if (!lo.isEmpty())
            pc["labels"] = lo;
    }
    return pc;
}

void portConfigFromJson(const QJsonObject& pc, PortConfig& cfg)
{
    if (pc.isEmpty())
        return;

    const int v = pc.value("v").toInt(1);

    if (v >= 2)
    {
        // v2：结构即真理，不再补默认隐藏项（normalized = true）
        cfg.normalized = true;

        const QJsonArray ha = pc.value("hiddenIds").toArray();
        for (const QJsonValue& hv : ha)
        {
            const QString id = hv.toString();
            if (!id.isEmpty() && !cfg.hiddenIds.contains(id))
                cfg.hiddenIds.append(id);
        }

        const QJsonArray ea = pc.value("extraTerminals").toArray();
        for (const QJsonValue& ev : ea)
        {
            const QJsonObject eo = ev.toObject();
            ExtraTerminal e;
            e.name = eo.value("name").toString();
            if (e.name.isEmpty())
                continue;
            e.id = eo.value("id").toString();
            e.label = eo.value("label").toString();
            e.description = eo.value("description").toString();
            e.type = eo.value("type").toInt(static_cast<int>(PinType::Double));
            e.isInput = eo.value("isInput").toBool(true);
            e.value = eo.value("value").toString();
            const QJsonObject bo = eo.value("binding").toObject();
            e.bindingNodeId = bo.value("nodeId").toString();
            e.bindingPin = bo.value("pin").toString();
            cfg.extraTerminals.append(e);
        }

        const QJsonObject lo = pc.value("labels").toObject();
        for (auto it = lo.constBegin(); it != lo.constEnd(); ++it)
            if (!it.key().isEmpty())
                cfg.labels.insert(it.key(), it.value().toString());
        return;
    }

    // v1（或无版本号）：removed / added / extra / labels → v2
    cfg.normalized = false;

    const QJsonArray ra = pc.value("removed").toArray();
    for (const QJsonValue& rv : ra)
    {
        const QString name = rv.toString();
        if (!name.isEmpty() && !cfg.legacyRemoved.contains(name))
            cfg.legacyRemoved.append(name);
    }

    const QJsonArray aa = pc.value("added").toArray();
    for (const QJsonValue& av : aa)
    {
        const QString name = av.toString();
        if (!name.isEmpty() && !cfg.legacyAdded.contains(name))
            cfg.legacyAdded.append(name);
    }

    // 历史追加终端（普通工具已不允许，老工程仍要能打开）：搬运成自定义终端并补 GUID
    const QJsonArray exa = pc.value("extra").toArray();
    for (const QJsonValue& ev : exa)
    {
        const QJsonObject eo = ev.toObject();
        ExtraTerminal e;
        e.name = eo.value("name").toString();
        if (e.name.isEmpty())
            continue;
        e.id = eo.value("id").toString();
        if (e.id.isEmpty())
            e.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        e.label = eo.value("label").toString();
        if (e.label.isEmpty())
            e.label = e.name;
        e.type = eo.value("type").toInt(static_cast<int>(PinType::Double));
        e.isInput = eo.value("isInput").toBool(true);
        cfg.extraTerminals.append(e);
    }

    // labels 仍按「终端名」为键读入（同名即 id；自定义终端的重命名在 normalize 里搬走）
    const QJsonObject lo = pc.value("labels").toObject();
    for (auto it = lo.constBegin(); it != lo.constEnd(); ++it)
        if (!it.key().isEmpty())
            cfg.labels.insert(it.key(), it.value().toString());
}

// =============================================================================
// 旧接口（兼容保留）
// =============================================================================

QString addExtraTerminal(GraphNodeData& node, int pinType)
{
    // 与工具自带终端、已追加终端都不能重名
    const std::vector<FTerminal> base = allNodeTerminals(node);

    int n = 0;
    QString name;
    while (true)
    {
        name = QStringLiteral("D%1").arg(n++);
        bool used = false;
        for (const FTerminal& p : base)
            if (QString::fromStdString(p.name) == name)
            {
                used = true;
                break;
            }
        if (!used)
            break;
    }

    ExtraTerminal e;
    e.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    e.name = name;
    e.label = name;
    e.type = pinType;
    e.isInput = true;
    node.portConfig.extraTerminals.append(e);
    return name;
}

bool setNodeTerminalRemoved(GraphNodeData& node, const QString& pinName, bool removed)
{
    if (pinName.isEmpty())
        return false;

    PortConfig& cfg = node.portConfig;

    // 自定义终端按 id 或 name 定位
    for (const ExtraTerminal& e : cfg.extraTerminals)
    {
        if (e.name == pinName || e.id == pinName)
        {
            if (removed)
                hideKey(cfg, e.id);
            else
                cfg.hiddenIds.removeAll(e.id);
            return true;
        }
    }

    // 工具声明 / 容器推导的终端：只切 hiddenIds
    const std::vector<FTerminal> base = allNodeTerminals(node);
    for (const FTerminal& t : base)
    {
        if (QString::fromStdString(t.name) != pinName && terminalKey(t) != pinName)
            continue;
        const QString key = terminalKey(t);
        if (removed)
            hideKey(cfg, key);
        else
            cfg.hiddenIds.removeAll(key);
        return true;
    }
    return false;
}

std::vector<PortInfo> collectAllPorts(const GraphNodeData& node)
{
    std::vector<PortInfo> out;
    for (const FTerminal& t : allNodeTerminals(node))
    {
        PortInfo i;
        i.id = terminalKeyOf(t);
        i.name = t.name;
        i.label = portDisplayName(t, node.portConfig).toStdString();
        if (i.label.empty())
            i.label = t.name;
        i.description = t.description;
        i.type = static_cast<int>(t.type);
        i.isInput = t.isInput;
        i.optional = t.optional;
        i.visible = isTerminalShown(t, node.portConfig);
        i.removed = !i.visible;
        i.owner = t.owner.empty() ? std::string("tool") : t.owner;
        out.push_back(i);
    }
    return out;
}
