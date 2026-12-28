#include "ProjectConfig.h"
#include <QMetaProperty>
#include <QVariantMap>
#include <QFileInfo>   // 文件信息头文件
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include "ToolFactory.h"
#include "FrameToolBase.h"

#ifdef VF_HAS_COMM
#include "CommManager.h"
#endif

void ProjectConfig::serialize(QDataStream& out) const
{
    QVariantMap map;
    const QMetaObject* meta = metaObject();
    for (int i = meta->propertyOffset(); i < meta->propertyCount(); ++i) {
        QMetaProperty prop = meta->property(i);
        QString name = QString::fromUtf8(prop.name());
        QVariant value = prop.read(this);
        map.insert(name, value);
    }
    out << map;
}

void ProjectConfig::deserialize(QDataStream& in)
{
    QVariantMap map;
    in >> map;
    if (in.status() != QDataStream::Ok) {
        qWarning() << "Failed to deserialize data stream";
        return;
    }

    const QMetaObject* meta = metaObject();
    for (int i = meta->propertyOffset(); i < meta->propertyCount(); ++i) {
        QMetaProperty prop = meta->property(i);
        QString name = QString::fromUtf8(prop.name());
        if (map.contains(name)) {
            QVariant value = map.value(name);
            if (value.canConvert(prop.userType())) {
                prop.write(this, value);
            }
            else {
                qWarning() << "Type mismatch for property" << name
                    << "expected" << prop.typeName();
            }
        }
    }
}

// 从配置文件加载
void ProjectConfig::loadConfig(const QString& configFilePath)
{
    // 检查并安全添加后缀
    QString filePath = configFilePath;
    QFileInfo info(filePath);
    if (info.suffix().isEmpty()) {
        filePath += m_prefix;   
    }

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "Cannot open config file for reading:" << filePath;
        return;
    }

    QDataStream in(&file);
    in.setVersion(QDataStream::Qt_5_14);

    deserialize(in);

    file.close();
    qDebug() << "Config loaded from" << filePath;
}

// 保存为配置文件
void ProjectConfig::saveConfig(const QString& configFilePath) const
{
    // 检查并安全添加后缀
    QString filePath = configFilePath;
    QFileInfo info(filePath);
    if (info.suffix().isEmpty()) {
        filePath += m_prefix;
    }

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        qWarning() << "Cannot open config file for writing:" << filePath;
        return;
    }

    QDataStream out(&file);
    out.setVersion(QDataStream::Qt_5_14);

    serialize(out);

    file.close();
    qDebug() << "Config saved to" << filePath;
}

QString ProjectConfig::normPath(QString p) const
{
    if (QFileInfo(p).suffix().isEmpty())
        p += QString(".%1").arg(m_prefix);
    return p;
}

bool ProjectConfig::saveProject(const QString& filePath) const
{
    QJsonObject root;
    root["version"] = 2; // v2：顶层容器由 tasks 改为 blocks（ToolBlock）
    root["projectName"] = m_projectName;

    QJsonArray arr;
    for (TaskItem* t : taskItems)
    {
        QJsonObject bo;
        bo["blockName"] = t->taskName();
        bo["graph"] = t->graph().toJson();
        arr.append(bo);
    }
    root["blocks"] = arr;

#ifdef VF_HAS_COMM
    // 全局通信设置随工程走：通道表（含参数与自动连接开关）
    root["comm"] = CommManager::instance().toJson();
#endif

    QFile f(normPath(filePath));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    // 工程目录变化后，相对路径按新位置解析
    FrameToolBase::setProjectDir(QFileInfo(normPath(filePath)).absolutePath().toStdString());
    QJsonDocument doc(root);
    f.write(doc.toJson(QJsonDocument::Indented));   // 稳定后改为 doc.toBinaryData()
    return true;
}

bool ProjectConfig::loadProject(const QString& filePath)
{
    QFile f(normPath(filePath));
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QJsonDocument doc = QJsonDocument::fromJson(f.readAll());  // 稳定后改为 fromBinaryData
    if (!doc.isObject())
        return false;
    const QJsonObject root = doc.object();
    // 工具里的相对路径（输入素材、保存结果）都相对工程文件所在目录解析
    FrameToolBase::setProjectDir(QFileInfo(normPath(filePath)).absolutePath().toStdString());

    for (TaskItem* t : taskItems)
    {
        t->StopTask();
        delete t;
    }
    taskItems.clear();

    m_projectName = root["projectName"].toString();
    // v2 起只认 blocks（ToolBlock）；旧的 tasks 结构不再兼容
    const QJsonArray arr = root["blocks"].toArray();
    for (const QJsonValue& v : arr)
    {
        const QJsonObject bo = v.toObject();
        auto* t = new TaskItem();
        t->setTaskName(bo["blockName"].toString(QStringLiteral("Block")));
        t->graph().fromJson(bo["graph"].toObject(),
            [&](const QString& tid) { return ToolFactory::instance().create(tid.toStdString()); });
        taskItems.append(t);
    }

#ifdef VF_HAS_COMM
    // 通道先落表再按「自动连接」开链路：工具执行时才找得到通道
    CommManager::instance().fromJson(root["comm"].toObject());
    CommManager::instance().openAutoChannels();
#endif
    return true;
}

bool ProjectConfig::saveBlock(const TaskItem* block, const QString& filePath) const
{
    if (!block)
        return false;

    // TaskGraph::toJson() 是 const 的，这里只需常量访问
    const TaskGraph& g = const_cast<TaskItem*>(block)->graph();

    QJsonObject root;
    root["version"] = 2;
    root["kind"] = QStringLiteral("vfblock");
    root["blockName"] = block->taskName();
    root["graph"] = g.toJson();

    QFile f(normPath(filePath));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return true;
}

TaskItem* ProjectConfig::loadBlock(const QString& filePath)
{
    QFile f(normPath(filePath));
    if (!f.open(QIODevice::ReadOnly))
        return nullptr;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject())
        return nullptr;

    const QJsonObject root = doc.object();
    const QJsonObject graphObj = root["graph"].toObject();
    if (graphObj.isEmpty())
        return nullptr;

    auto* t = new TaskItem();
    t->setTaskName(root["blockName"].toString(QFileInfo(filePath).completeBaseName()));
    t->graph().fromJson(graphObj,
        [](const QString& tid) { return ToolFactory::instance().create(tid.toStdString()); });
    return t;
}

bool ProjectConfig::saveNode(const GraphNodeData& node, const QString& filePath) const
{
    // 单个工具用一个"只含它自己的图"包一层，复用现成的图序列化
    TaskGraph tmp;
    tmp.nodes.append(node); // 拷贝节点（工具是 shared_ptr，只读序列化，不转移所有权）

    QJsonObject root;
    root["version"] = 2;
    root["kind"] = QStringLiteral("vftool");
    root["graph"] = tmp.toJson();

    QFile f(normPath(filePath));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return true;
}

bool ProjectConfig::loadNodeInto(TaskGraph& graph, const QString& filePath, const QPointF& pos)
{
    QFile f(normPath(filePath));
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject())
        return false;

    const QJsonObject graphObj = doc.object()["graph"].toObject();
    if (graphObj.isEmpty())
        return false;

    TaskGraph tmp;
    tmp.fromJson(graphObj, [](const QString& tid) { return ToolFactory::instance().create(tid.toStdString()); });
    if (tmp.nodes.isEmpty())
        return false;

    GraphNodeData n = tmp.nodes.first();
    n.id = graph.newId();     // 换新 id，避免和当前图冲突
    n.pos = pos;
    graph.nodes.append(n);
    return true;
}
