#include "RecordStore.h"

#include <algorithm>

#include "Plane3D.h"
#include "PointCloud.h"

IRecordListener::~IRecordListener() = default;

RecordStore& RecordStore::instance()
{
    static RecordStore s_store;
    return s_store;
}

void RecordStore::setPayloadIdentity(PayloadIdentityFn fn)
{
    m_identityFn = fn;
}

// =============================================================================
// 载荷同一性
// =============================================================================

const void* RecordStore::payloadIdentity(const NodeData& data) const
{
    if (!data.has_value())
        return nullptr;

    // 1) 宿主注入的比较器（含 OpenCV 的一侧补 cv::Mat::data）
    if (m_identityFn)
        if (const void* id = m_identityFn(data))
            return id;

    // 2) 默认：shared_ptr 载荷按控制块目标判断（点云 / 平面）
    if (const auto* cloud = std::any_cast<FPointCloudPtr>(&data))
        return cloud && *cloud ? static_cast<const void*>(cloud->get()) : nullptr;
    if (const auto* plane = std::any_cast<FPlane3DPtr>(&data))
        return plane && *plane ? static_cast<const void*>(plane->get()) : nullptr;

    // 3) 兜底：值语义载荷不做"同一对象"判定（拷贝后必为不同对象），交给输出记录新建
    return nullptr;
}

// =============================================================================
// 索引
// =============================================================================

void RecordStore::rebuildIndex()
{
    m_byPath.clear();
    for (const auto& kv : m_nodes)
    {
        const FRecordPtr& root = kv.second;
        if (!root)
            continue;
        if (!root->path.empty())
            m_byPath.emplace(root->path, root);
        for (const FRecordPtr& child : root->children)
        {
            if (!child)
                continue;
            if (!child->path.empty())
                m_byPath.emplace(child->path, child);
            for (const std::string& alias : child->aliases)
                if (!alias.empty())
                    m_byPath.emplace(alias, child);
        }
    }
}

void RecordStore::notifyPath(const std::string& path)
{
    if (path.empty())
        return;
    // 拷贝一份再回调：监听器可能在回调里增删监听
    const std::vector<IRecordListener*> listeners = m_listeners;
    for (IRecordListener* l : listeners)
        if (l)
            l->recordUpdated(path);
}

// =============================================================================
// 写入
// =============================================================================

void RecordStore::nodeRan(const std::string& nodeId, const std::string& title,
                          const std::vector<RecordInput>& inputs,
                          const std::vector<RecordOutput>& outputs,
                          const std::function<bool(const std::string&)>& outputByRef,
                          bool preview)
{
    const std::string rootPath = title.empty() ? nodeId : title;

    // 进入预览前先存一份快照（只存第一次，多次预览都回滚到同一个进入点）
    if (preview && m_snapshot.find(nodeId) == m_snapshot.end())
    {
        const auto old = m_nodes.find(nodeId);
        m_snapshot[nodeId] = (old == m_nodes.end()) ? nullptr : old->second;
    }

    FRecordPtr root = std::make_shared<FRecord>();
    root->key = nodeId;
    root->path = rootPath;
    root->type = PinType::Any;
    root->usage = preview ? RecordUsage::Current : RecordUsage::LastRun;
    root->preview = preview;
    root->version = ++m_version;

    // ---- 输入记录（InputRef，挂上游记录，不深拷）----
    std::vector<FRecordPtr> inputRecs;
    inputRecs.reserve(inputs.size());
    for (const RecordInput& in : inputs)
    {
        FRecordPtr r = std::make_shared<FRecord>();
        r->key = in.name;
        r->path = rootPath + "." + in.name;
        r->type = in.type;
        r->usage = RecordUsage::InputRef;
        r->preview = preview;
        r->version = ++m_version;
        if (in.src)
        {
            r->value = in.src->value;
            if (r->type == PinType::Any)
                r->type = in.src->type;
            r->children.push_back(in.src); // 上游记录挂上去（共享指针，不深拷）
        }
        else
        {
            r->value = in.value;
        }
        inputRecs.push_back(r);
        root->children.push_back(r);
    }

    // ---- 输出记录（默认新建；by-ref 且载荷同一 → 复用输入记录）----
    for (const RecordOutput& out : outputs)
    {
        FRecordPtr rec;

        if (outputByRef && outputByRef(out.name))
        {
            const void* pid = payloadIdentity(out.value);
            if (pid)
            {
                for (std::size_t i = 0; i < inputs.size(); ++i)
                {
                    if (!inputRecs[i])
                        continue;
                    if (payloadIdentity(inputs[i].value) == pid)
                    {
                        rec = inputRecs[i]; // 同一个 FRecordPtr
                        break;
                    }
                }
            }
        }

        if (rec)
        {
            // 复用：登记别名 path（输出终端名），不再新建记录
            const std::string alias = rootPath + "." + out.name;
            if (std::find(rec->aliases.begin(), rec->aliases.end(), alias) == rec->aliases.end())
                rec->aliases.push_back(alias);
            root->children.push_back(rec);
            continue;
        }

        rec = std::make_shared<FRecord>();
        rec->key = out.name;
        rec->path = rootPath + "." + out.name;
        rec->type = out.type;
        rec->usage = RecordUsage::OutputNew;
        rec->preview = preview;
        rec->value = out.value;
        rec->version = ++m_version;
        root->children.push_back(rec);
    }

    // 新节点第一次产出记录 = 结构变化（界面据此重建记录下拉）；
    // 已有节点只是值刷新，不算结构变化（revision 不变，界面只重画当前记录）。
    if (m_nodes.find(nodeId) == m_nodes.end())
        ++m_revision;

    m_nodes[nodeId] = root;
    rebuildIndex();

    // 通知：每个终端 path（含别名）+ 根 path
    for (const FRecordPtr& child : root->children)
    {
        if (!child)
            continue;
        notifyPath(child->path);
        for (const std::string& alias : child->aliases)
            notifyPath(alias);
    }
    notifyPath(rootPath);
}

namespace
{

// 预览 → 正式：只动本节点的层（根 + 直接子记录），不碰上游记录（那是别的节点的）
void promoteRecord(const FRecordPtr& root)
{
    if (!root)
        return;
    root->preview = false;
    if (root->usage == RecordUsage::Current)
        root->usage = RecordUsage::LastRun;
    for (const FRecordPtr& c : root->children)
    {
        if (!c)
            continue;
        c->preview = false;
        if (c->usage == RecordUsage::Current)
            c->usage = RecordUsage::LastRun;
    }
}

} // namespace

void RecordStore::commit(const std::string& nodeId)
{
    const auto it = m_nodes.find(nodeId);
    if (it == m_nodes.end() || !it->second)
    {
        m_snapshot.erase(nodeId);
        return;
    }
    promoteRecord(it->second);
    m_snapshot.erase(nodeId);
    rebuildIndex();

    FRecordPtr root = it->second;
    for (const FRecordPtr& child : root->children)
        if (child)
            notifyPath(child->path);
    notifyPath(root->path);
}

void RecordStore::restore(const std::string& nodeId)
{
    const auto sit = m_snapshot.find(nodeId);
    if (sit == m_snapshot.end())
        return; // 没进过预览：无需回滚

    const FRecordPtr previous = sit->second;
    m_snapshot.erase(sit);

    std::string rootPath;
    if (previous)
    {
        m_nodes[nodeId] = previous;
        rootPath = previous->path;
    }
    else
    {
        m_nodes.erase(nodeId);
    }
    ++m_revision;
    rebuildIndex();

    if (previous)
    {
        for (const FRecordPtr& child : previous->children)
            if (child)
                notifyPath(child->path);
    }
    notifyPath(rootPath);
}

// =============================================================================
// 读取
// =============================================================================

FRecordPtr RecordStore::nodeRecord(const std::string& nodeId) const
{
    const auto it = m_nodes.find(nodeId);
    return it == m_nodes.end() ? nullptr : it->second;
}

FRecordPtr RecordStore::find(const std::string& path) const
{
    const auto it = m_byPath.find(path);
    return it == m_byPath.end() ? nullptr : it->second;
}

FRecordPtr RecordStore::terminalRecord(const std::string& nodeId, const std::string& name) const
{
    const FRecordPtr root = nodeRecord(nodeId);
    if (!root)
        return nullptr;

    const std::string want = root->path + "." + name;
    for (const FRecordPtr& c : root->children)
    {
        if (!c)
            continue;
        if (c->key == name || c->path == want)
            return c;
        if (std::find(c->aliases.begin(), c->aliases.end(), want) != c->aliases.end())
            return c;
    }
    return nullptr;
}

std::vector<FRecordPtr> RecordStore::list() const
{
    std::vector<FRecordPtr> out;
    for (const auto& kv : m_nodes)
    {
        const FRecordPtr& root = kv.second;
        if (!root)
            continue;
        for (const FRecordPtr& c : root->children)
        {
            if (!c || c->usage == RecordUsage::Diagnostic)
                continue;
            // by-ref 复用的记录在 children 里出现两次，按指针去重
            if (std::find(out.begin(), out.end(), c) == out.end())
                out.push_back(c);
        }
    }
    return out;
}

// =============================================================================
// 清理
// =============================================================================

void RecordStore::removeNode(const std::string& nodeId)
{
    const auto it = m_nodes.find(nodeId);
    std::string rootPath;
    if (it != m_nodes.end())
    {
        if (it->second)
            rootPath = it->second->path;
        m_nodes.erase(it);
    }
    m_snapshot.erase(nodeId);
    ++m_revision;
    rebuildIndex();
    notifyPath(rootPath);
}

void RecordStore::clear()
{
    m_nodes.clear();
    m_snapshot.clear();
    m_byPath.clear();
    ++m_revision;

    const std::vector<IRecordListener*> listeners = m_listeners;
    for (IRecordListener* l : listeners)
        if (l)
            l->storeReset();
}

// =============================================================================
// 监听
// =============================================================================

void RecordStore::addListener(IRecordListener* listener)
{
    if (!listener)
        return;
    if (std::find(m_listeners.begin(), m_listeners.end(), listener) == m_listeners.end())
        m_listeners.push_back(listener);
}

void RecordStore::setCurrentPath(const std::string& path)
{
    if (m_currentPath == path)
        return;
    m_currentPath = path;

    const std::vector<IRecordListener*> listeners = m_listeners;
    for (IRecordListener* l : listeners)
        if (l)
            l->currentPathChanged(m_currentPath);
}

void RecordStore::removeListener(IRecordListener* listener)
{
    m_listeners.erase(std::remove(m_listeners.begin(), m_listeners.end(), listener),
                      m_listeners.end());
}
