#include "CommManager.h"

#include "FrameLog.h"

#include <QTCommunication/CommLink.h>

#include <QJsonArray>
#include <QUuid>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <string>

// =============================================================================
// 实现要点
//   1. 通道表用 std::map<QString, shared_ptr<Channel>>，外层 mutex 保护增删；
//      收发回调持有 shared_ptr，通道被删除时不会踩空。
//   2. 每个通道两把锁，顺序固定为 opMutex -> inMutex，绝不反向：
//        opMutex  链路对象的创建 / open / close / send
//        inMutex  接收队列与等待
//   3. 状态信号一律排队投递（QMetaObject::invokeMethod + QueuedConnection）——
//      链路可能在 open() 内部同步回调 connect handler，直接发信号会重入本类造成死锁。
// =============================================================================

namespace {

constexpr std::size_t kMaxInbound = 4096;   // 单通道接收队列上限，超出丢最旧

QString fromUtf8(const std::string& s)
{
    return QString::fromUtf8(s.data(), int(s.size()));
}

std::string toUtf8(const QString& s)
{
    const QByteArray b = s.toUtf8();
    return std::string(b.constData(), std::size_t(b.size()));
}

QString endpointText(const comm::Endpoint& ep)
{
    QString text = fromUtf8(ep.address);
    if (ep.port)
        text += QStringLiteral(":") + QString::number(ep.port);
    if (ep.connectionId)
        text += QStringLiteral("#") + QString::number(ep.connectionId);
    return text;
}

// 一帧数据 + 来源端点（UDP / TCP 服务端需要来源）
struct StampedFrame
{
    std::string    bytes;
    comm::Endpoint from;
};

struct Channel
{
    QString    id;
    QString    name;
    QString    typeId;
    QByteArray paramsText;
    bool       autoOpen = false;

    mutable std::mutex           opMutex;      // 链路生命周期
    std::unique_ptr<comm::ILink> link;
    QString                      lastError;    // 受 opMutex 保护

    std::mutex              inMutex;
    std::condition_variable inCv;
    std::deque<StampedFrame> inbound;
    bool                    closing = false;

    std::atomic<quint64> rxBytes{ 0 };
    std::atomic<quint64> txBytes{ 0 };
    std::atomic<quint64> rxFrames{ 0 };
    std::atomic<quint64> txFrames{ 0 };
    std::atomic<quint64> dropped{ 0 };
};

void postState(CommManager* mgr, const QString& id, comm::ConnectionState state)
{
    // 排队投递：见文件头第 3 条
    QMetaObject::invokeMethod(mgr, [mgr, id, state]() {
        mgr->channelStateChanged(id, int(state));
    }, Qt::QueuedConnection);
}

void pushFrame(CommManager* mgr, const std::shared_ptr<Channel>& ch,
               const comm::Endpoint& from, const std::uint8_t* data, std::size_t size)
{
    const QByteArray payload(reinterpret_cast<const char*>(data), int(size));
    {
        std::lock_guard<std::mutex> lk(ch->inMutex);
        if (ch->inbound.size() >= kMaxInbound)
        {
            ch->inbound.pop_front();
            ch->dropped.fetch_add(1);
        }
        StampedFrame f;
        f.bytes.assign(reinterpret_cast<const char*>(data), size);
        f.from = from;
        ch->inbound.push_back(std::move(f));
    }
    ch->rxBytes.fetch_add(quint64(size));
    ch->rxFrames.fetch_add(1);
    ch->inCv.notify_one();

    // 监视窗口用；界面侧自动排队，不会在工作线程里碰 UI
    mgr->frameReceived(ch->id, payload, endpointText(from));
}

} // namespace

struct CommManager::Impl
{
    mutable std::mutex                          mutex;
    std::map<QString, std::shared_ptr<Channel>> channels;   // 按 id 有序，界面列表稳定

    std::shared_ptr<Channel> find(const QString& id) const
    {
        std::lock_guard<std::mutex> lk(mutex);
        const auto it = channels.find(id);
        return it == channels.end() ? nullptr : it->second;
    }
};

CommManager& CommManager::instance()
{
    static CommManager mgr;
    return mgr;
}

CommManager::CommManager()
    : QObject(nullptr)
    , m_impl(new Impl)
{
}

CommManager::~CommManager()
{
    closeAll();
}

// ---------------------------------------------------------------------------
// 通道表
// ---------------------------------------------------------------------------

QVector<CommChannelInfo> CommManager::channels() const
{
    QVector<CommChannelInfo> out;
    std::vector<std::shared_ptr<Channel>> snapshot;
    {
        std::lock_guard<std::mutex> lk(m_impl->mutex);
        snapshot.reserve(m_impl->channels.size());
        for (const auto& kv : m_impl->channels)
            snapshot.push_back(kv.second);
    }
    out.reserve(int(snapshot.size()));
    for (const auto& ch : snapshot)
        out.push_back(channelInfo(ch->id));
    return out;
}

QStringList CommManager::channelIds() const
{
    QStringList ids;
    std::lock_guard<std::mutex> lk(m_impl->mutex);
    for (const auto& kv : m_impl->channels)
        ids << kv.first;
    return ids;
}

bool CommManager::contains(const QString& id) const
{
    return m_impl->find(id) != nullptr;
}

CommChannelInfo CommManager::channelInfo(const QString& id) const
{
    CommChannelInfo info;
    const auto ch = m_impl->find(id);
    if (!ch)
        return info;

    info.id = ch->id;
    info.name = ch->name;
    info.typeId = ch->typeId;
    info.paramsText = ch->paramsText;
    info.autoOpen = ch->autoOpen;

    {
        std::lock_guard<std::mutex> lk(ch->opMutex);
        if (ch->link)
        {
            info.open = ch->link->isOpen();
            info.state = int(ch->link->state());
            const comm::LinkStats st = ch->link->stats();
            info.rxBytes = st.bytesReceived;
            info.txBytes = st.bytesSent;
            info.rxFrames = st.framesReceived;
            info.txFrames = st.sendsQueued;
            info.dropped = st.droppedFrames;
        }
        info.lastError = ch->lastError;
    }

    // 队列里还没被取走的帧也算"收到过"（累计口径以库统计为准，这里只补丢弃数）
    info.dropped = qMax<quint64>(info.dropped, ch->dropped.load());
    return info;
}

QString CommManager::addChannel(const QString& name, const QString& typeId,
                                const QByteArray& paramsText, QString* error)
{
    if (typeId.trimmed().isEmpty())
    {
        if (error) *error = QString::fromUtf8("链路类型为空");
        return QString();
    }

    QByteArray params = paramsText;
    if (params.trimmed().isEmpty())
    {
        // 用该类型的默认参数起步，避免新通道一打开就因为缺键失败
        std::string e;
        std::unique_ptr<comm::ILink> probe = comm::LinkFactory::create(toUtf8(typeId), e);
        if (!probe)
        {
            if (error) *error = QString::fromUtf8("未知链路类型：%1（%2）").arg(typeId, fromUtf8(e));
            return QString();
        }
        params = QByteArray::fromStdString(probe->params().toText());
    }

    auto ch = std::make_shared<Channel>();
    ch->id = QStringLiteral("ch_") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
    ch->name = name.trimmed().isEmpty() ? QString::fromUtf8("新通道") : name.trimmed();
    ch->typeId = typeId;
    ch->paramsText = params;

    {
        std::lock_guard<std::mutex> lk(m_impl->mutex);
        m_impl->channels.emplace(ch->id, ch);
    }
    VFL_INFO("comm") << "channel added: " << ch->id.toStdString() << " (" << ch->typeId.toStdString() << ")";
    emit channelsChanged();
    return ch->id;
}

bool CommManager::updateChannel(const QString& id, const QString& name, const QString& typeId,
                                const QByteArray& paramsText, bool autoOpen, QString* error)
{
    const auto ch = m_impl->find(id);
    if (!ch)
    {
        if (error) *error = QString::fromUtf8("通道不存在");
        return false;
    }

    {
        std::lock_guard<std::mutex> lkOp(ch->opMutex);
        if (ch->link && ch->link->isOpen())
        {
            if (error) *error = QString::fromUtf8("通道正在运行，请先断开再修改配置");
            return false;
        }
        std::lock_guard<std::mutex> lk(m_impl->mutex);
        ch->name = name.trimmed().isEmpty() ? QString::fromUtf8("未命名") : name.trimmed();
        ch->autoOpen = autoOpen;
        if (typeId != ch->typeId)
        {
            ch->typeId = typeId;
            ch->link.reset();   // 类型换了，旧链路对象作废
        }
        ch->paramsText = paramsText;
    }

    emit channelsChanged();
    return true;
}

bool CommManager::removeChannel(const QString& id)
{
    if (!m_impl->find(id))
        return false;

    closeChannel(id);
    {
        std::lock_guard<std::mutex> lk(m_impl->mutex);
        m_impl->channels.erase(id);
    }
    VFL_INFO("comm") << "channel removed: " << id.toStdString();
    emit channelsChanged();
    return true;
}

void CommManager::clearChannels()
{
    closeAll();
    {
        std::lock_guard<std::mutex> lk(m_impl->mutex);
        m_impl->channels.clear();
    }
    emit channelsChanged();
}

// ---------------------------------------------------------------------------
// 连接控制
// ---------------------------------------------------------------------------

bool CommManager::openChannel(const QString& id, QString* error)
{
    const auto ch = m_impl->find(id);
    if (!ch)
    {
        if (error) *error = QString::fromUtf8("通道不存在：%1").arg(id);
        return false;
    }

    // 进程级 I/O 线程池只能配一次，且必须在首次 open 之前
    static std::once_flag once;
    std::call_once(once, []() {
        comm::RuntimeOptions rt;
        comm::configureRuntime(rt);
    });

    QString err;
    comm::ConnectionState state = comm::ConnectionState::Disconnected;
    {
        std::lock_guard<std::mutex> lk(ch->opMutex);

        if (ch->link && ch->link->isOpen())
        {
            if (error) *error = QString::fromUtf8("通道已打开");
            return false;
        }

        if (!ch->link || fromUtf8(ch->link->typeId()) != ch->typeId)
        {
            std::string e;
            ch->link = comm::LinkFactory::create(toUtf8(ch->typeId), e);
            if (!ch->link)
                err = QString::fromUtf8("无法创建链路 %1：%2").arg(ch->typeId, fromUtf8(e));
        }

        if (ch->link)
        {
            CommManager* self = this;
            ch->link->setDataHandler(
                [self, ch](const comm::Endpoint& from, const std::uint8_t* data, std::size_t size) {
                    pushFrame(self, ch, from, data, size);
                });
            ch->link->setConnectHandler([self, ch](const comm::Endpoint& local) {
                VFL_INFO("comm") << "channel connected: " << ch->id.toStdString()
                                 << " @" << endpointText(local).toStdString();
                postState(self, ch->id, comm::ConnectionState::Connected);
            });
            ch->link->setDisconnectHandler(
                [self, ch](const comm::Endpoint& peer, comm::ErrorCode reason, const std::string& detail) {
                    VFL_WARN("comm") << "channel disconnected: " << ch->id.toStdString()
                                     << " peer=" << endpointText(peer).toStdString()
                                     << " reason=" << int(reason) << " detail=" << detail;
                    postState(self, ch->id, comm::ConnectionState::Disconnected);
                });

            comm::LinkParams params;
            std::string parseError;
            if (err.isEmpty()
                && !comm::LinkParams::fromText(toUtf8(ch->paramsText), params, parseError))
                err = QString::fromUtf8("参数解析失败：%1").arg(fromUtf8(parseError));

            if (err.isEmpty())
            {
                std::string openError;
                if (!ch->link->open(params, openError))
                {
                    ch->lastError = fromUtf8(openError);
                    err = ch->lastError;
                }
                else
                {
                    ch->lastError.clear();
                    state = ch->link->state();
                }
            }
        }
    }

    if (!err.isEmpty())
    {
        if (error) *error = err;
        VFL_WARN("comm") << "open failed: " << id.toStdString() << " -> " << err.toStdString();
        return false;
    }

    {
        std::lock_guard<std::mutex> lk(ch->inMutex);
        ch->closing = false;
    }
    VFL_INFO("comm") << "channel opened: " << id.toStdString() << " state=" << comm::connectionStateName(state);
    emit channelStateChanged(id, int(state));
    return true;
}

void CommManager::closeChannel(const QString& id)
{
    const auto ch = m_impl->find(id);
    if (!ch)
        return;

    {
        std::lock_guard<std::mutex> lk(ch->inMutex);
        ch->closing = true;
    }
    ch->inCv.notify_all();

    {
        std::lock_guard<std::mutex> lk(ch->opMutex);
        if (ch->link && ch->link->isOpen())
        {
            ch->link->close();
            VFL_INFO("comm") << "channel closed: " << id.toStdString();
        }
    }

    {
        std::lock_guard<std::mutex> lk(ch->inMutex);
        ch->closing = false;
    }
    emit channelStateChanged(id, int(comm::ConnectionState::Disconnected));
}

void CommManager::closeAll()
{
    const QStringList ids = channelIds();
    for (const QString& id : ids)
        closeChannel(id);
}

void CommManager::openAutoChannels()
{
    const QStringList ids = channelIds();
    for (const QString& id : ids)
    {
        const CommChannelInfo info = channelInfo(id);
        if (!info.autoOpen || info.open)
            continue;
        QString err;
        if (!openChannel(id, &err))
            VFL_WARN("comm") << "auto open failed: " << id.toStdString() << " -> " << err.toStdString();
    }
}

// ---------------------------------------------------------------------------
// 收发
// ---------------------------------------------------------------------------

bool CommManager::send(const QString& id, const QByteArray& payload, QString* error)
{
    const auto ch = m_impl->find(id);
    if (!ch)
    {
        if (error) *error = QString::fromUtf8("通道不存在：%1").arg(id);
        return false;
    }

    bool ok = false;
    QString err;
    {
        std::lock_guard<std::mutex> lk(ch->opMutex);
        if (!ch->link || !ch->link->isOpen())
            err = QString::fromUtf8("通道未打开");
        else
        {
            const std::string bytes(payload.constData(), std::size_t(payload.size()));
            std::string e;
            if (comm::ISender* sender = ch->link->as<comm::ISender>())
            {
                ok = sender->send(bytes, e);
            }
            else if (comm::IBroadcaster* all = ch->link->as<comm::IBroadcaster>())
            {
                // 服务端没有"整条链路单播"的语义，退化为广播
                std::size_t queued = 0;
                ok = all->sendToAll(bytes, queued, e);
            }
            else
            {
                err = QString::fromUtf8("该链路不支持发送（%1）").arg(ch->typeId);
            }

            if (!ok && err.isEmpty())
                err = fromUtf8(e);
            ch->lastError = ok ? QString() : err;
            if (ok)
            {
                ch->txBytes.fetch_add(quint64(payload.size()));
                ch->txFrames.fetch_add(1);
            }
        }
    }

    if (!ok && !err.isEmpty() && error)
        *error = err;
    emit frameSent(id, payload, ok);
    return ok;
}

bool CommManager::sendSync(const QString& id, const QByteArray& payload, int timeoutMs, QString* error)
{
    const auto ch = m_impl->find(id);
    if (!ch)
    {
        if (error) *error = QString::fromUtf8("通道不存在：%1").arg(id);
        return false;
    }

    bool ok = false;
    QString err;
    {
        std::lock_guard<std::mutex> lk(ch->opMutex);
        if (!ch->link || !ch->link->isOpen())
            err = QString::fromUtf8("通道未打开");
        else
        {
            const std::string bytes(payload.constData(), std::size_t(payload.size()));
            std::string e;
            if (comm::ISender* sender = ch->link->as<comm::ISender>())
                ok = sender->sendSync(bytes, timeoutMs, e);
            else if (comm::IBroadcaster* all = ch->link->as<comm::IBroadcaster>())
            {
                std::size_t queued = 0;
                ok = all->sendToAll(bytes, queued, e);
            }
            else
                err = QString::fromUtf8("该链路不支持发送（%1）").arg(ch->typeId);

            if (!ok && err.isEmpty())
                err = fromUtf8(e);
            ch->lastError = ok ? QString() : err;
            if (ok)
            {
                ch->txBytes.fetch_add(quint64(payload.size()));
                ch->txFrames.fetch_add(1);
            }
        }
    }

    if (!ok && !err.isEmpty() && error)
        *error = err;
    emit frameSent(id, payload, ok);
    return ok;
}

CommReceiveStatus CommManager::receive(const QString& id, QByteArray* payload, int timeoutMs,
                                       QString* from, QString* error)
{
    const auto ch = m_impl->find(id);
    if (!ch)
    {
        if (error) *error = QString::fromUtf8("通道不存在：%1").arg(id);
        return CommReceiveStatus::Error;
    }

    bool open = false;
    {
        std::lock_guard<std::mutex> lk(ch->opMutex);
        open = ch->link && ch->link->isOpen();
    }

    std::unique_lock<std::mutex> lk(ch->inMutex);
    if (ch->inbound.empty() && timeoutMs != 0 && !ch->closing)
    {
        if (timeoutMs > 0)
            ch->inCv.wait_for(lk, std::chrono::milliseconds(timeoutMs),
                              [&ch]() { return !ch->inbound.empty() || ch->closing; });
        else
            ch->inCv.wait(lk, [&ch]() { return !ch->inbound.empty() || ch->closing; });
    }

    if (ch->inbound.empty())
    {
        if (ch->closing)
        {
            if (error) *error = QString::fromUtf8("通道已关闭");
            return CommReceiveStatus::Closed;
        }
        if (!open)
        {
            if (error) *error = QString::fromUtf8("通道未打开");
            return CommReceiveStatus::NotOpen;
        }
        return CommReceiveStatus::Timeout;
    }

    const StampedFrame frame = std::move(ch->inbound.front());
    ch->inbound.pop_front();
    lk.unlock();

    if (payload)
        *payload = QByteArray(frame.bytes.data(), int(frame.bytes.size()));
    if (from)
        *from = endpointText(frame.from);
    return CommReceiveStatus::Ok;
}

void CommManager::clearInbound(const QString& id)
{
    const auto ch = m_impl->find(id);
    if (!ch)
        return;
    std::lock_guard<std::mutex> lk(ch->inMutex);
    ch->inbound.clear();
}

// ---------------------------------------------------------------------------
// 工程持久化
// ---------------------------------------------------------------------------

QJsonObject CommManager::toJson() const
{
    QJsonArray arr;
    {
        std::lock_guard<std::mutex> lk(m_impl->mutex);
        for (const auto& kv : m_impl->channels)
        {
            const Channel& ch = *kv.second;
            QJsonObject o;
            o.insert(QStringLiteral("id"), ch.id);
            o.insert(QStringLiteral("name"), ch.name);
            o.insert(QStringLiteral("type"), ch.typeId);
            o.insert(QStringLiteral("params"), QString::fromUtf8(ch.paramsText));
            o.insert(QStringLiteral("autoOpen"), ch.autoOpen);
            arr.append(o);
        }
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("channels"), arr);
    return root;
}

void CommManager::fromJson(const QJsonObject& obj)
{
    closeAll();
    {
        std::lock_guard<std::mutex> lk(m_impl->mutex);
        m_impl->channels.clear();
    }

    const QJsonArray arr = obj.value(QStringLiteral("channels")).toArray();
    for (const QJsonValue& v : arr)
    {
        const QJsonObject o = v.toObject();
        const QString typeId = o.value(QStringLiteral("type")).toString();
        if (typeId.isEmpty())
            continue;

        auto ch = std::make_shared<Channel>();
        ch->id = o.value(QStringLiteral("id")).toString();
        if (ch->id.isEmpty())
            ch->id = QStringLiteral("ch_") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
        ch->name = o.value(QStringLiteral("name")).toString(QString::fromUtf8("通道"));
        ch->typeId = typeId;
        ch->paramsText = o.value(QStringLiteral("params")).toString().toUtf8();
        ch->autoOpen = o.value(QStringLiteral("autoOpen")).toBool(false);

        std::lock_guard<std::mutex> lk(m_impl->mutex);
        m_impl->channels.emplace(ch->id, ch);
    }

    VFL_INFO("comm") << "communication settings loaded, channels=" << channelIds().size();
    emit channelsChanged();
}
