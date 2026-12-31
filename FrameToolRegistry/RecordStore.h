#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "FrameToolBase.h"
#include "FrameToolRegistryExport.h"

// =============================================================================
// Record 体系数据层（批次 C，架构 §2）。
//
// 记录 = 一次运行里某节点某终端上产出的数据快照。界面（显示下拉、终端页值列、
// RecordStore 关联列表）只从这里取值，不再各自去 TaskItem 抢执行缓存。
//
// 约定：
//   - path = 「块名.节点标题.终端名」；nodeId = GraphNodeData 的 UUID（嵌套子图内也唯一）。
//   - 每节点只保留最新一棵树（旧的整棵丢弃），版本号自增，供界面做刷新去重。
//   - 只允许在 GUI 线程写（执行线程把快照丢进 TaskItem::m_pendingRecords，
//     由 VisionFrame::onHighlightTick 30ms drain 后调用 nodeRan）。
//   - 零 Qt 信号：监听用 IRecordListener 接口回调（GUI 侧桥接）。
//   - 依赖约束：仅 std（FrameToolRegistry 只链 Qt5::Core），不引入 OpenCV/Qt GUI。
// =============================================================================

// 记录用途（对应 VisionPro 的 Current / LastRun 概念）。
enum class RecordUsage
{
    Current,     // 本次（试运行预览）写出的当前值
    LastRun,     // 上一次正式运行的结果
    InputRef,    // 输入引用（挂上游记录，不深拷）
    OutputNew,   // 本节点新产出的输出
    Diagnostic   // 诊断/调试用（不参与显示下拉）
};

struct FRecord;
using FRecordPtr = std::shared_ptr<FRecord>;

struct FRecord
{
    std::string key;                      // 终端名（节点根记录的 key = nodeId）
    std::string path;                     // 块名.节点标题.终端名（根记录 = 块名.节点标题）
    PinType type{ PinType::Any };         // 终端数据类型
    RecordUsage usage{ RecordUsage::LastRun };
    NodeData value;                       // 载荷（图像/点云/数值…），与上游共享底层对象
    std::vector<FRecordPtr> children;     // 根记录：各终端记录；输入记录：挂上游记录
    std::vector<std::string> aliases;     // 复用同一记录时该记录的其它 path（by-ref 输出终端）
    uint64_t version{ 0 };                // 内容版本（值变化即自增，界面据此去重）
    bool preview{ false };                // true = 试运行预览（未提交）
};

// 一条输入终端记录：terminalId 为稳定键（可空），src 为上游输出记录（无连线时为空）。
struct RecordInput
{
    std::string terminalId;
    std::string name;
    PinType type{ PinType::Any };
    NodeData value;                       // 输入值（容器外部喂入时也有值）
    FRecordPtr src;                       // 上游输出记录（不深拷）
};

// 一条输出终端记录。
struct RecordOutput
{
    std::string name;
    PinType type{ PinType::Any };
    NodeData value;
};

// 监听器（GUI 侧桥接成信号/刷新；回调都在 GUI 线程）。
class FRAMETOOLREGISTRY_API IRecordListener
{
public:
    virtual ~IRecordListener();

    IRecordListener(const IRecordListener&) = delete;
    IRecordListener& operator=(const IRecordListener&) = delete;

    // 某条记录（或某节点的根记录）被刷新
    virtual void recordUpdated(const std::string& path) = 0;
    // 整库清空/重建（切工程、切图）
    virtual void storeReset() = 0;
    // 会话级「当前记录」变了（主显示与面板两处选中互相同步）；默认空实现，老监听器不受影响
    virtual void currentPathChanged(const std::string& /*path*/) {}

protected:
    IRecordListener() = default;
};

// 记录库（进程内会话单例）。
class FRAMETOOLREGISTRY_API RecordStore
{
public:
    static RecordStore& instance();

    // 载荷同一性判定钩子：返回底层对象标识（相同 = 同一对象）。
    // 宿主可注入（含 OpenCV 的一侧补 cv::Mat）；默认只认 shared_ptr 载荷。
    using PayloadIdentityFn = const void* (*)(const NodeData&);
    void setPayloadIdentity(PayloadIdentityFn fn);

    // ---- 写入 ----
    // 一次运行（或试运行）的节点记录。title = 「块名.节点标题」。
    // outputByRef(pin) 为真的输出，若其载荷与某输入是同一底层对象，则复用该输入记录
    // （输出记录与输入记录是同一个 FRecordPtr，path 通过 aliases 登记）。
    void nodeRan(const std::string& nodeId, const std::string& title,
                 const std::vector<RecordInput>& inputs,
                 const std::vector<RecordOutput>& outputs,
                 const std::function<bool(const std::string&)>& outputByRef, bool preview);

    // 试运行确定：预览记录转为正式（preview=false，Current→LastRun），丢弃快照
    void commit(const std::string& nodeId);
    // 试运行取消：回滚到进入预览前的快照（无快照则不做）
    void restore(const std::string& nodeId);

    // ---- 读取 ----
    FRecordPtr nodeRecord(const std::string& nodeId) const;
    FRecordPtr find(const std::string& path) const;
    // 某节点某终端的记录（含 by-ref 复用产生的别名 path）
    FRecordPtr terminalRecord(const std::string& nodeId, const std::string& name) const;
    // 显示下拉/终端页的唯一来源：各节点最新的终端记录（按 ref 去重，别名不重复列出）
    std::vector<FRecordPtr> list() const;

    // ---- 清理 ----
    void removeNode(const std::string& nodeId);
    void clear();

    // 结构修订号：节点记录增删/清空时自增（值刷新不变），界面据此避免每帧重建下拉
    uint64_t revision() const { return m_revision; }

    // ---- 会话级「当前记录」----
    // 主显示窗口与工具面板各有一份记录下拉；任一处用户改选就写这里，
    // 另一处收到 currentPathChanged 后高亮同一 path（同 path 即同 FRecordPtr）。
    // 不进工程、不落盘（工程级布局是批次 E 的事）。
    std::string currentPath() const { return m_currentPath; }
    void setCurrentPath(const std::string& path);

    // ---- 监听 ----
    void addListener(IRecordListener* listener);
    void removeListener(IRecordListener* listener);

private:
    RecordStore() = default;
    RecordStore(const RecordStore&) = delete;
    RecordStore& operator=(const RecordStore&) = delete;

    // 载荷同一性（返回空 = 无法判定，等价"不相同"）
    const void* payloadIdentity(const NodeData& data) const;

    // 重建 path → 记录 的索引（节点记录总数很小，整体重建足够快）
    void rebuildIndex();
    void notifyPath(const std::string& path);

    std::map<std::string, FRecordPtr> m_nodes;     // nodeId → 节点根记录
    std::map<std::string, FRecordPtr> m_snapshot;  // nodeId → 进入预览前的根记录（可空）
    std::map<std::string, FRecordPtr> m_byPath;    // path → 记录
    std::vector<IRecordListener*>     m_listeners;
    PayloadIdentityFn                 m_identityFn{ nullptr };
    std::string                       m_currentPath;
    uint64_t                          m_version{ 0 };
    uint64_t                          m_revision{ 0 };
};
