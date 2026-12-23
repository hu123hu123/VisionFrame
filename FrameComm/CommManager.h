#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>

#include "FrameCommExport.h"

// =============================================================================
// FrameComm —— 全局通信设置的唯一持有者
//
// 职责边界：
//   - 通道表（id / 名称 / 链路类型 / 参数文本 / 自动连接）是**全局设置**，随工程保存；
//   - 每个通道持有一条 QTCommunication 链路对象，负责 open/close 与收发队列；
//   - 工具（通信发送 / 通信接收）与宿主界面都只经本单例访问，不各自持有链路。
//
// 线程模型：
//   - 任意线程可调用 send / receive / channelInfo；
//   - 收数据在通信库的回调线程入队（带锁 + 条件变量），receive() 在调用线程等待；
//   - 状态变化与报文事件以信号发出，界面侧自动走队列连接，不碰工作线程。
//
// 依赖：Qt Core + QTCommunication.dll，**不依赖 Qt Widgets**，因此 --headless 同样可用。
// =============================================================================

// 通道的对外快照。界面与工具只读这个结构，拿不到链路对象本身。
struct CommChannelInfo
{
    QString    id;                    // 稳定标识（工具参数里存的就是它）
    QString    name;                  // 显示名，可改
    QString    typeId;                // tcp-client / tcp-server / udp / serial
    QByteArray paramsText;            // comm::LinkParams::toText() 的结果
    bool       autoOpen = false;      // 工程加载后自动连接（产线开机自启）
    bool       open = false;          // 当前是否已打开
    int        state = 0;             // comm::ConnectionState 的数值
    QString    lastError;             // 最近一次失败原因（UTF-8）
    quint64    rxBytes = 0;           // 累计接收字节
    quint64    txBytes = 0;           // 累计发送字节
    quint64    rxFrames = 0;          // 累计接收帧数
    quint64    txFrames = 0;          // 累计发送帧数
    quint64    dropped = 0;           // 接收队列溢出丢弃的帧数
};

// receive() 的结果。把「超时」与「真错误」分开，工具据此决定是否算失败。
enum class CommReceiveStatus
{
    Ok = 0,      // 取到一帧
    Timeout,     // 等待超时，没数据（正常情况）
    NotOpen,     // 通道未打开
    Closed,      // 等待期间通道被关闭
    Error        // 其它错误，见 error
};

class FRAMECOMM_API CommManager : public QObject
{
    Q_OBJECT

public:
    static CommManager& instance();

    ~CommManager() override;

    // ---- 全局通信设置（通道表） ----
    QVector<CommChannelInfo> channels() const;
    QStringList              channelIds() const;
    bool                     contains(const QString& id) const;
    CommChannelInfo          channelInfo(const QString& id) const;

    // 新增通道，返回新 id（失败返回空串并写 error）。paramsText 为空时取该类型的默认参数。
    QString addChannel(const QString& name, const QString& typeId,
                       const QByteArray& paramsText, QString* error = nullptr);
    // 修改配置。通道已打开时拒绝（先断开再改），避免参数与在跑的链路不一致。
    bool updateChannel(const QString& id, const QString& name, const QString& typeId,
                       const QByteArray& paramsText, bool autoOpen, QString* error = nullptr);
    bool removeChannel(const QString& id);
    void clearChannels();

    // ---- 连接控制 ----
    bool openChannel(const QString& id, QString* error = nullptr);
    void closeChannel(const QString& id);
    void closeAll();
    void openAutoChannels();   // 工程加载后调用：连上所有勾了「自动连接」的通道

    // ---- 收发 ----
    bool send(const QString& id, const QByteArray& payload, QString* error = nullptr);
    bool sendSync(const QString& id, const QByteArray& payload, int timeoutMs, QString* error = nullptr);
    CommReceiveStatus receive(const QString& id, QByteArray* payload, int timeoutMs,
                              QString* from = nullptr, QString* error = nullptr);
    void clearInbound(const QString& id);   // 丢掉队列里残留的帧（重新开始时用）

    // ---- 工程持久化 ----
    QJsonObject toJson() const;
    void        fromJson(const QJsonObject& obj);

signals:
    void channelsChanged();                                        // 通道表增删改
    void channelStateChanged(const QString& id, int state);         // 连接状态变化
    void frameReceived(const QString& id, const QByteArray& payload, const QString& from);
    void frameSent(const QString& id, const QByteArray& payload, bool ok);

private:
    CommManager();

    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
