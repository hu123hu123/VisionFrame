#pragma once

/**
 * @brief QTCommunication 公共接口（单头文件，自包含）—— 版本 4.0.0
 *
 * **一个程序集、一个导出头、一个基类。** 使用方只需要
 * `#include <QTCommunication/CommLink.h>`；本文件自包含，只依赖下方 7 个标准头，
 * 不含 Qt / MFC / windows.h / 任何内部头。
 *
 * === 4.0.0 的架构：虚接口 + 能力接口 + 键值参数 + 自注册工厂 ===
 *
 *   1. **一个基类 `ILink`**：链路生命周期与收发共有的动作（open / close / receive /
 *      回调 / 统计）。新增一种链路 = 写一个类继承 `ILink`，实现 7 个纯虚方法，
 *      在 .cpp 末尾写一行 `QTC_REGISTER_LINK(...)`。**公共头与本文件均不需要改**。
 *
 *   2. **能力接口**：发送面按能力拆到 `ISender` / `IEndpointSender` /
 *      `ISessionSender` / `IBroadcaster`。链路对象实现哪些能力，就只能被当成哪些用；
 *      宿主用 `link->as<ISender>()` 在运行期查询，拿不到即代表该链路不提供该能力。
 *      这样基类保持精简，新链路不必为用不到的能力写空实现。
 *
 *   3. **键值参数 `LinkParams`**：`ILink::open()` 只接收键值对，不再有"一种链路一个
 *      open 重载"。新链路自己定义自己的键，框架完全不知情。四种内置链路仍保留
 *      强类型配置结构（TcpClientConfig 等）作为语法糖，经 `toParams()` / `fromParams()`
 *      与键值互转，界面与业务代码的类型安全不变。
 *
 *   4. **自注册工厂 `LinkFactory`**：按 typeId 造对象、枚举全部已注册类型。
 *      工厂内部没有 switch，注册表由各实现文件在库加载时填充。
 *
 * === 内容分区 ===
 *   一、导出宏与版本号
 *   二、基础类型（传输标签 / 连接状态 / 错误码 / 端点 / 统计 / 回调）
 *   三、参数载体 LinkParams（键值对）
 *   四、便捷配置结构（公共选项 + 四种传输的强类型视图）
 *   五、唯一基类 ILink
 *   六、能力接口（发送面）
 *   七、工厂与注册宏
 *   八、校验、解析与参数互转
 *   九、运行时（线程数 / 版本 / 关停 / 串口枚举）
 *
 * === 扩展一种新链路（例如 CAN）的完整步骤 ===
 * @code
 * // 1) 新建 src/CanImpl.cpp（实现类只继承基类 + 需要的能力）
 * namespace comm { namespace detail {
 * class CanImpl final : public ILink, public ISender {
 * public:
 *     const char* typeId() const noexcept override { return "can"; }
 *     bool open(const LinkParams& p, std::string& error) override;   // 自己解释自己的键
 *     void close() noexcept override;
 *     bool isOpen() const noexcept override;
 *     ConnectionState state() const noexcept override;
 *     bool receive(ReceiveView& v, int timeoutMs, std::string& error) override;
 *     LinkParams params() const override;
 *     bool send(const std::uint8_t*, std::size_t, std::string&) override;
 *     bool send(const std::string&, std::string&) override;
 *     bool sendSync(const std::uint8_t*, std::size_t, int, std::size_t&, std::string&) override;
 *     bool sendSync(const std::string&, int, std::string&) override;
 * };
 * }}
 *
 * // 2) 同一个文件末尾登记一行，工厂与公共头都不用改
 * QTC_REGISTER_LINK(detail::CanImpl, "can", "CAN 总线")
 * @endcode
 *
 * 界面是可选的：在 QTCommunicationCtrl 里写一个类继承 `ILinkEditor`
 * 并写一行 `QTC_REGISTER_LINK_EDITOR(...)` 即可，两侧互不依赖。
 *
 * @warning 改本文件必须先重建 QTCommunication——Public/Include 下是它的发布副本。
 */

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// 一、导出宏与版本号（动态库默认；静态库或源码内嵌时定义 QTCOMMUNICATION_STATIC）

#if defined(QTCOMMUNICATION_STATIC)
#  define QTC_API
#elif defined(QTCOMMUNICATION_EXPORTS)
#  define QTC_API __declspec(dllexport)
#else
#  define QTC_API __declspec(dllimport)
#endif

#define QTCOMMUNICATION_VERSION_MAJOR 4
#define QTCOMMUNICATION_VERSION_MINOR 0
#define QTCOMMUNICATION_VERSION_PATCH 0
#define QTCOMMUNICATION_VERSION_STRING "4.0.0"

namespace comm {

// 二、基础类型

/// 内置传输类型标签。**只是给内置四种用的枚举**，不是扩展机制：
/// 新链路用 typeId 字符串（见 QTC_REGISTER_LINK），不需要在这个枚举里加值。
/// 保留它是因为配置文件里的 `kind=` 文本要靠它互认，历史工程文件因此仍然可读。
enum class LinkKind {
    TcpClient,      ///< TCP 主动连接
    TcpServer,      ///< TCP 监听，支持多会话
    Udp,            ///< UDP，可连接或免连接
    Serial,         ///< 串口
};

/**
 * @brief 内置传输标签 → typeId 文本。
 *
 * @param kind 内置传输标签。
 * @return 静态字符串，永不返回 nullptr：`"tcp-client"` / `"tcp-server"` / `"udp"` /
 *         `"serial"`；未知值返回 `"unknown"`。调用方不得释放。
 * @note 该文本同时也是对应链路的 typeId，可直接传给 `LinkFactory::create()`。
 */
inline const char* linkKindName(LinkKind kind) noexcept {
    switch (kind) {
    case LinkKind::TcpClient: return "tcp-client";
    case LinkKind::TcpServer: return "tcp-server";
    case LinkKind::Udp:       return "udp";
    case LinkKind::Serial:    return "serial";
    }
    return "unknown";
}

/**
 * @brief typeId 文本 → 内置传输标签。
 *
 * 用于"这是不是内置四种"的判断；判断"能不能创建"请用 `LinkFactory::hasType()`
 * （后者也认扩展类型）。
 *
 * @param name typeId 文本（大小写敏感，与 linkKindName 一致）。
 * @param out  输出标签；**仅返回 true 时被写入**，false 时保持原值不变。
 * @retval true  是内置四种之一。
 * @retval false 不是内置类型（如 `"can"`），此时 out 不被修改。
 * @note 不抛异常。
 */
inline bool linkKindFromName(const std::string& name, LinkKind& out) noexcept {
    if (name == "tcp-client") { out = LinkKind::TcpClient; return true; }
    if (name == "tcp-server") { out = LinkKind::TcpServer; return true; }
    if (name == "udp")        { out = LinkKind::Udp;       return true; }
    if (name == "serial")     { out = LinkKind::Serial;    return true; }
    return false;
}

/// 对外只有 4 态。内部的故障态合并进 Disconnected + reason，
/// 因为调用方只关心"现在能不能收发"。
enum class ConnectionState {
    Disconnected,   ///< 未连接（含连接失败、对端断开、主动关闭完成）
    Connecting,     ///< 正在连接
    Connected,      ///< 可收发
    Disconnecting,  ///< 正在主动关闭
};

/// 状态名，返回静态字符串，永不返回 nullptr。仅用于日志。
inline const char* connectionStateName(ConnectionState state) noexcept {
    switch (state) {
    case ConnectionState::Disconnected:  return "Disconnected";
    case ConnectionState::Connecting:    return "Connecting";
    case ConnectionState::Connected:     return "Connected";
    case ConnectionState::Disconnecting: return "Disconnecting";
    }
    return "Unknown";
}

enum class ErrorCode : int {
    None = 0,

    InvalidArgument, NotSupported, ModeConflict, AlreadyOpen, NotOpen,
    Timeout,        ///< 同步等待超时（sendSync / receive）
    Aborted,        ///< 等待被 close() 打断

    ConnectTimeout, ConnectRefused, DnsResolveFailed,
    PeerClosed, ConnectionReset, NetworkUnreachable, AddressInUse, AccessDenied,

    PortNotFound, PortBusy, DeviceLost,

    IoFailure, InternalError,
};

/// 错误码名，返回静态字符串，永不返回 nullptr。仅用于日志。
inline const char* errorCodeName(ErrorCode code) noexcept {
    switch (code) {
    case ErrorCode::None:               return "None";
    case ErrorCode::InvalidArgument:    return "InvalidArgument";
    case ErrorCode::NotSupported:       return "NotSupported";
    case ErrorCode::ModeConflict:       return "ModeConflict";
    case ErrorCode::AlreadyOpen:        return "AlreadyOpen";
    case ErrorCode::NotOpen:            return "NotOpen";
    case ErrorCode::Timeout:            return "Timeout";
    case ErrorCode::Aborted:            return "Aborted";
    case ErrorCode::ConnectTimeout:     return "ConnectTimeout";
    case ErrorCode::ConnectRefused:     return "ConnectRefused";
    case ErrorCode::DnsResolveFailed:   return "DnsResolveFailed";
    case ErrorCode::PeerClosed:         return "PeerClosed";
    case ErrorCode::ConnectionReset:    return "ConnectionReset";
    case ErrorCode::NetworkUnreachable: return "NetworkUnreachable";
    case ErrorCode::AddressInUse:       return "AddressInUse";
    case ErrorCode::AccessDenied:       return "AccessDenied";
    case ErrorCode::PortNotFound:       return "PortNotFound";
    case ErrorCode::PortBusy:           return "PortBusy";
    case ErrorCode::DeviceLost:         return "DeviceLost";
    case ErrorCode::IoFailure:          return "IoFailure";
    case ErrorCode::InternalError:      return "InternalError";
    }
    return "Unknown";
}

/// 端点。TCP Server 场景下 connectionId 才是稳定标识，address:port 仅用于展示。
struct Endpoint {
    std::string address;              ///< "192.168.1.10" / "COM3"
    std::uint16_t port = 0;
    std::uint32_t connectionId = 0;   ///< 仅 TcpServer 有意义；其余为 0
};

inline bool operator==(const Endpoint& lhs, const Endpoint& rhs) noexcept {
    return lhs.port == rhs.port
        && lhs.connectionId == rhs.connectionId
        && lhs.address == rhs.address;
}
inline bool operator!=(const Endpoint& lhs, const Endpoint& rhs) noexcept { return !(lhs == rhs); }

/// 同步接收视图。不拥有内存。
/// 内存所有权：data 指向库内部队列缓冲，调用方不得 free/delete，不得改写内容。
/// 有效期：至下一次 receive()、close() 或对象析构。需长期保存请自行拷贝。
struct ReceiveView {
    const std::uint8_t* data = nullptr;   ///< 帧数据首地址
    std::size_t size = 0;                 ///< 帧字节数
    Endpoint from;                        ///< UDP 必读（数据来源）；TCP/串口可忽略
    std::uint64_t frameId = 0;            ///< 库内部递增，便于比对丢帧
};

/// 数据面统计。所有"不上报状态回调"的错误都在这里体现。
struct LinkStats {
    std::uint64_t bytesSent = 0;
    std::uint64_t bytesReceived = 0;
    std::uint64_t sendsQueued = 0;        ///< 成功入队的 send/sendSync 调用次数
    std::uint64_t framesReceived = 0;     ///< 解出的完整帧数
    std::uint64_t sendErrors = 0;         ///< 发送路径失败次数
    std::uint64_t recvErrors = 0;         ///< 接收路径错误次数
    std::uint64_t droppedFrames = 0;      ///< 队列溢出丢弃 + 分帧错误丢弃
    std::uint64_t reconnects = 0;         ///< 自动重连尝试次数（每次尝试发起时 +1，成功那次也计；
                                          ///< 跨重连累计，仅用户 open() 成功时清零）
    std::uint64_t callbackExceptions = 0; ///< 用户回调抛出异常被吞掉的次数
    std::uint64_t serverSessionsCurrent = 0;   ///< TcpServer 当前在册会话数（gauge，瞬时值；非 server 恒 0）
    std::uint64_t serverSessionsAccepted = 0;  ///< TcpServer 本次 open 以来的累计接入数（非 server 恒 0）
};

/// 收到一帧数据。
/// @param from 数据来源，UDP 必读；TCP/串口可忽略。
/// @param data 库内部缓冲，仅在回调期间有效，不得 free/delete，不得改写。
using DataHandler =
    std::function<void(const Endpoint& from, const std::uint8_t* data, std::size_t size)>;

/// 异常断开（控制面，低频）。仅在链路或（TCP 服务端的）会话**异常**断开时触发：
/// 对端关闭、连接被重置、串口设备拔出、致命 I/O 错误等。
/// 用户主动 close() 与 open() 失败**不**触发——前者自己发起，后者走返回值 + error。
/// peer：断的是谁。服务端会话断开时 peer.connectionId 标识具体会话，其余场景为 0。
/// detail：人类可读原因（UTF-8）；当自动重连已启用且本次将发起重连时，
/// detail 末尾追加"（将自动重连）"标记（仅文本，语义不变）。
using DisconnectHandler = std::function<void(const Endpoint& peer,
                                             ErrorCode reason,
                                             const std::string& detail)>;

/// 连接建立（控制面）。在**每一次真正连上**时触发：
/// 首次 open() 成功、以及自动重连恢复成功（重连期间 state() 为 Connecting）。
/// 用户主动 close() 不触发；open() 失败不触发（走返回值 + error）。
/// local：本地端点（TCP 客户端为实际出口地址，服务端为监听地址，串口/UDP 为对应端点）。
using ConnectHandler = std::function<void(const Endpoint& local)>;

/// 会话接入（TcpServer 专属，控制面）。peer.connectionId 标识该会话
/// （"每条连接一个 id"，断开会话的回调里同值）。
/// 会话**断开**走 DisconnectHandler（peer.connectionId 同源）。
/// 不提供该能力的链路调用 setSessionHandler 不会报错，但回调永不触发。
using SessionHandler = std::function<void(const Endpoint& peer)>;

/// 回调调度器：把「要执行的用户回调」交给调用方决定在哪个线程落地。
/// Qt 传 QMetaObject::invokeMethod，MFC 传 PostMessage 即可。
using DispatchHook = std::function<void(std::function<void()> task)>;

// 三、参数载体：open() 唯一接收的配置形态

/**
 * @brief 一组「键 = 值」参数。链路配置的唯一通用形态。
 *
 * 设计意图：让 `ILink::open()` 对所有链路都是同一个签名，框架因此不需要认识任何
 * 具体链路的字段。内置四种仍用强类型结构（见分区四），经 `toParams()` / `fromParams()`
 * 互转；新链路可以完全自定义自己的键，界面上就是一个键值编辑器。
 *
 * 特性：
 *   - **保持插入顺序**：界面字段顺序、配置文件可读性都稳定；同名键 set 只改值不挪位。
 *   - **全内联实现**：类型本身不导出，避免导出类的 STL 成员触发 C4251；按值/引用
 *     跨 DLL 传递时布局一致（本库固定 MSVC v143 + /MD）。
 *   - **文本格式**：`toText()` 输出 `key=value;key=value`，与库既有的配置文本同源，
 *     因此历史 `parseConfig()` 文本、磁盘上的工程文件都能直接喂进来。
 *
 * @warning 键名大小写敏感。内置四种的键名见 toParams()/fromParams() 的实现。
 */
class LinkParams {
public:
    using Item = std::pair<std::string, std::string>;

    LinkParams() = default;

    /// @brief 清空全部键值。
    void clear() { m_items.clear(); }

    /// @brief 是否没有任何键值。
    /// @retval true  空参数集。
    /// @retval false 至少有一项。
    bool empty() const { return m_items.empty(); }

    /// @brief 键值项个数。
    /// @return 条目数（同名键只算一项）。
    std::size_t size() const { return m_items.size(); }

    /**
     * @brief 是否存在该键。
     *
     * 注意与 get() 的区别：`has("k")` 为 true 时 `get("k")` 可能是空串（`k=` 这种存在但为空）。
     *
     * @param key 键名（大小写敏感）。
     * @retval true  存在。
     * @retval false 不存在。
     */
    bool has(const std::string& key) const {
        for (const Item& it : m_items) {
            if (it.first == key) {
                return true;
            }
        }
        return false;
    }

    /**
     * @brief 写入一项。
     *
     * 已存在则只改值（**位置不变**，保证界面字段顺序稳定）；否则追加到末尾。
     *
     * @param key   键名（大小写敏感）。
     * @param value 值（UTF-8；允许空串）。
     */
    void set(const std::string& key, const std::string& value) {
        for (Item& it : m_items) {
            if (it.first == key) {
                it.second = value;
                return;
            }
        }
        m_items.emplace_back(key, value);
    }

    /// @brief 写入一项（C 字符串，nullptr 按空串处理）。
    void set(const std::string& key, const char* value) {
        set(key, std::string(value != nullptr ? value : ""));
    }

    /// @brief 写入整数项（十进制文本）。
    void setInt(const std::string& key, int value) { set(key, std::to_string(value)); }

    /// @brief 写入无符号大小项（十进制文本）。
    void setSize(const std::string& key, std::size_t value) {
        set(key, std::to_string(static_cast<unsigned long long>(value)));
    }

    /// @brief 写入布尔项（`"1"` / `"0"`）。
    void setBool(const std::string& key, bool value) { set(key, value ? "1" : "0"); }

    /**
     * @brief 读一项字符串。
     *
     * @param key      键名（大小写敏感）。
     * @param fallback 键不存在时返回的值。
     * @return 键存在时返回其值（可能是空串）；不存在返回 fallback。
     */
    std::string get(const std::string& key, const std::string& fallback = std::string()) const {
        for (const Item& it : m_items) {
            if (it.first == key) {
                return it.second;
            }
        }
        return fallback;
    }

    /**
     * @brief 读一项整数。
     *
     * 缺失、为空、或内容不是合法整数时一律返回 fallback（**不报错**）——
     * 这样界面半填状态也能安全读取。
     *
     * @param key      键名。
     * @param fallback 兜底值。
     * @return 解析出的整数，或 fallback。
     */
    int getInt(const std::string& key, int fallback = 0) const {
        const std::string text = get(key);
        if (text.empty()) {
            return fallback;
        }
        try {
            return std::stoi(text);
        } catch (...) {
            return fallback;
        }
    }

    /**
     * @brief 读一项字节数/计数（无符号）。
     *
     * 缺失、为空、或内容不是合法整数时返回 fallback。
     *
     * @param key      键名。
     * @param fallback 兜底值。
     * @return 解析出的数值，或 fallback。
     */
    std::size_t getSize(const std::string& key, std::size_t fallback = 0) const {
        const std::string text = get(key);
        if (text.empty()) {
            return fallback;
        }
        try {
            return static_cast<std::size_t>(std::stoll(text));
        } catch (...) {
            return fallback;
        }
    }

    /**
     * @brief 读一项布尔。
     *
     * 接受 `1/0`、`true/false`、`yes/no`、`on/off`（小写；配置文件由库自己写，不会出现大写）。
     * 缺失或为空返回 fallback；其它无法识别的文本也按 fallback 处理。
     *
     * @param key      键名。
     * @param fallback 兜底值。
     * @return 解析出的布尔值，或 fallback。
     */
    bool getBool(const std::string& key, bool fallback = false) const {
        const std::string text = get(key);
        if (text.empty()) {
            return fallback;
        }
        return text == "1" || text == "true" || text == "yes" || text == "on";
    }

    /**
     * @brief 删除一项。
     *
     * @param key 键名。不存在时无操作（不报错）。
     * @note 其余项的相对顺序不变。
     */
    void remove(const std::string& key) {
        for (std::vector<Item>::iterator it = m_items.begin(); it != m_items.end(); ++it) {
            if (it->first == key) {
                m_items.erase(it);
                return;
            }
        }
    }

    /**
     * @brief 全部键名。
     *
     * @return 键名列表，按插入顺序；空参数集返回空表。调用方拥有。
     */
    std::vector<std::string> keys() const {
        std::vector<std::string> names;
        names.reserve(m_items.size());
        for (const Item& it : m_items) {
            names.push_back(it.first);
        }
        return names;
    }

    /**
     * @brief 原始条目（键值对序列）。
     *
     * 界面做"通用键值表"时按这个遍历；顺序即插入顺序。
     *
     * @return 条目序列的常量引用，生命周期随本对象。
     */
    const std::vector<Item>& items() const { return m_items; }

    /**
     * @brief 整体替换条目。
     *
     * @param items 新条目序列（按需要排好顺序）；调用方拥有，函数内部拷贝。
     * @note 不做去重：同一键出现多次时，set/get 命中的是第一个。
     */
    void setItems(const std::vector<Item>& items) { m_items = items; }

    /**
     * @brief 序列化为配置文本。
     *
     * 输出 `key=value;key=value` 形式，与 `parseConfig()` / `LinkParams::fromText()` 同源，
     * 可直接落盘或丢给 `parseConfig`。
     *
     * @return 文本；空参数集返回空串。调用方拥有。
     * @warning 值里不能含 `;` 或未转义的空白——库自己不产生这种值，手工拼文本时注意。
     */
    std::string toText() const {
        std::string text;
        for (const Item& it : m_items) {
            if (!text.empty()) {
                text += ';';
            }
            text += it.first;
            text += '=';
            text += it.second;
        }
        return text;
    }

    /** @brief 解析 `key=value;...` 文本。
     *
     * 规则与库既有配置文本一致：`;` 分隔、空段忽略、键值两端空白被裁掉。
     * 缺少 `=` 或键为空视为格式错误。
     *
     * @param text  输入文本，调用方拥有，函数只读。
     * @param out   输出参数；成功时被整体替换，失败时被清空。
     * @param error 仅在返回 false 时写入原因（UTF-8）。
     * @return true 解析成功；false 格式非法。不抛异常。
     */
    static bool fromText(const std::string& text, LinkParams& out, std::string& error) {
        out.clear();
        std::size_t pos = 0;
        while (pos <= text.size()) {
            const std::size_t end = text.find(';', pos);
            const std::string raw =
                (end == std::string::npos) ? text.substr(pos) : text.substr(pos, end - pos);

            const std::string entry = trimCopy(raw);
            if (!entry.empty()) {
                const std::size_t eq = entry.find('=');
                if (eq == std::string::npos || eq == 0) {
                    error = "BadEntry: 配置项不是 key=value 形式：\"" + entry + "\"";
                    out.clear();
                    return false;
                }
                out.set(trimCopy(entry.substr(0, eq)), trimCopy(entry.substr(eq + 1)));
            }

            if (end == std::string::npos) {
                break;
            }
            pos = end + 1;
        }
        return true;
    }

private:
    static std::string trimCopy(const std::string& text) {
        static const char* kWhite = " \t\r\n";
        const std::size_t begin = text.find_first_not_of(kWhite);
        if (begin == std::string::npos) {
            return std::string();
        }
        const std::size_t last = text.find_last_not_of(kWhite);
        return text.substr(begin, last - begin + 1);
    }

    std::vector<Item> m_items;
};

// 四、便捷配置结构（强类型视图）

/// 分帧参数。TCP 与串口是字节流：Raw 模式下 onData 的 size 边界无保证。
struct FrameConfig {
    enum class Mode { Raw, LengthPrefix, Delimiter } mode = Mode::Raw;
    int lengthFieldBytes = 4;                ///< LengthPrefix：1/2/4，大端
    bool lengthIncludesHeader = false;
    std::uint8_t delimiter = '\n';           ///< Delimiter 模式，自动剥离
    std::size_t maxFrameBytes = 8u * 1024 * 1024;  ///< 超长帧视为分帧错误
};

/// 自动重连参数。enabled 时，链路**异常断开**（notifyLost 路径：对端关闭、连接
/// 重置、串口拔出、致命 I/O 错误）后由库内状态机自动重连；用户 close() 与
/// open() 失败**不**触发。
///
/// - 重连期间不产生任何回调——每次链路丢失仍恰好 1 次断开回调（detail 末尾带
///   "（将自动重连）"标记），重连尝试的成败与复连成功均静默；
/// - state() 重连期间保持 Disconnected，尝试进行中为 Connecting，恢复即 Connected；
/// - 重连期间 send()/sendSync() 返回 NotOpen（不做发送暂存重发，应由上层协议
///   决定是否重发）；receive() 返回 false；邮箱/泵完全不受影响；
/// - armed（重连待命）期间 close() 撤销重连；open() 取消旧核并按新配置重建；
/// - 退避：delay(n) = min(intervalMs × 2^(n-1), maxIntervalMs)，n 从 1 起，
///   成功后归零重来；maxAttempts = 0 表示无限重试；
/// - stats 跨重连不清零（仅用户 open() 成功清零）；reconnects 每次尝试 +1。
///
/// 注意：TcpServer 配置 bindPort = 0 时重连会重新绑定，端口可能漂移——
/// 此类配置建议固定 bindPort，或重连后重新读取 localEndpoint()。
struct ReconnectConfig {
    bool enabled = false;                    ///< 是否启用自动重连
    int intervalMs = 1000;                   ///< 首次重试延迟（毫秒）；启用时须 1 ≤ intervalMs ≤ maxIntervalMs
    int maxIntervalMs = 30000;               ///< 退避上限（毫秒）
    int maxAttempts = 0;                     ///< 最大尝试次数；0 = 无限
};

/// 各传输共有的选项。内嵌进每种传输配置，保证"一份 config 就是一条完整链路"。
struct LinkOptions {
    std::string name;                        ///< 业务别名，进日志与断开 detail

    FrameConfig frame;                       ///< 分帧方式（UDP 恒为 Raw，见 UdpConfig）
    ReconnectConfig reconnect;               ///< 异常断开后自动重连

    std::size_t maxPendingFrames = 4096;     ///< 入站队列上限
    enum class Overflow { DropOldest, DropNewest, CloseLink };
    Overflow overflow = Overflow::DropOldest;
};

/// TCP 主动连接。强类型视图，键名见 toParams()。
struct TcpClientConfig {
    std::string remoteHost;                  ///< 主机名或 IP，支持 DNS
    std::uint16_t remotePort = 0;
    std::string localHost;                   ///< 为空表示由系统分配
    std::uint16_t localPort = 0;             ///< 0 表示由系统分配
    int connectTimeoutMs = 3000;
    bool tcpNoDelay = true;
    bool keepAlive = false;
    int keepAliveIdleMs = 30000;

    LinkOptions options;                     ///< 公共选项（唯一副本）
};

/// TCP 监听（多会话）。
struct TcpServerConfig {
    std::string bindHost = "0.0.0.0";
    std::uint16_t bindPort = 0;              ///< 0 表示由系统分配，实际端口用 localEndpoint() 取
    int backlog = 128;
    int maxSessions = 64;                    ///< 打满后拒绝新会话

    LinkOptions options;                     ///< 公共选项（唯一副本）
};

/// UDP。注意：options.frame 对 UDP **恒被忽略**（UdpCore 强制 Raw，一个报文一帧）。
/// options.reconnect 对 UDP 同样**不适用**：UDP 无连接语义，不存在"断开"事件。
/// 字段保留只为形状一致，设置后不会生效。
struct UdpConfig {
    std::string bindHost;                    ///< 空 = 0.0.0.0
    std::uint16_t bindPort = 0;
    std::string peerHost;                    ///< 非空则视为 connected UDP，send() 可直发
    std::uint16_t peerPort = 0;
    bool enableBroadcast = false;
    std::size_t maxDatagram = 65507;

    LinkOptions options;                     ///< 公共选项（唯一副本，frame 恒被忽略）
};

/// 串口。
struct SerialConfig {
    std::string portName = "COM1";           ///< 支持 "COM10" 及以上
    std::uint32_t baudRate = 115200;
    std::uint8_t dataBits = 8;
    enum class Parity { None, Odd, Even, Mark, Space } parity = Parity::None;
    enum class StopBits { One, OnePointFive, Two } stopBits = StopBits::One;
    enum class Flow { None, RtsCts, XonXoff } flow = Flow::None;

    LinkOptions options;                     ///< 公共选项（唯一副本）
};

// 五、唯一基类：所有链路都从这里继承

/**
 * @brief 一条链路。**新增链路只需要继承这一个类。**
 *
 * 纯虚方法共 7 个（必须实现）：typeId / open / close / isOpen / state / receive / params。
 * 其余方法都有默认实现（回调注册为空操作、统计为零），最小实现可以不覆盖它们；
 * 只有真正支持对应能力的链路才覆盖。
 *
 * 发送面**不在本类**：想发数据就额外继承 `ISender`（见分区六），宿主用
 * `as<ISender>()` 查询。这样"只能收不能发"的链路不必写一堆空实现。
 *
 * @warning 对象一律由 LinkFactory 创建、由调用方以 unique_ptr 持有；析构经虚析构
 *          回到 DLL 内执行。库外不要 new/delete 具体实现类。
 */
class QTC_API ILink {
public:
    virtual ~ILink() noexcept = default;

    // ---- 必须实现的 7 个 ----

    /**
     * @brief 稳定类型标识。
     *
     * 返回静态字符串（"tcp-client" / "can" / ...），**永不返回 nullptr**。
     * 工程文件持久化依赖它，发布后不可改；改了就认不出旧文件。
     *
     * @return 静态字符串指针，调用方不得释放、不得改写。
     */
    virtual const char* typeId() const noexcept = 0;

    /**
     * @brief 按参数打开链路。
     *
     * 参数是键值对，**认哪些键由实现类自己决定**（框架不认识）。已打开时再调用返回
     * AlreadyOpen，需先 close()。失败时链路保持未打开，可改参数重试。
     *
     * @param params 键值参数，调用方拥有，函数只读。
     * @param error  调用方拥有；仅在返回 false 时写入原因（UTF-8），成功时不修改。
     * @retval true  打开成功。连接型链路此时 state() 为 Connected；异步连接型在连接完成前为 Connecting。
     * @retval false 见 error：InvalidArgument（参数非法/缺键）、AlreadyOpen、AddressInUse、
     *               AccessDenied、ConnectRefused、ConnectTimeout、DnsResolveFailed、
     *               PortNotFound、PortBusy、DeviceLost、InternalError。
     * @note 不抛异常。
     */
    virtual bool open(const LinkParams& params, std::string& error) = 0;

    /**
     * @brief 关闭链路。
     *
     * 幂等：未 open 时无操作，重复调用安全。会让阻塞中的 receive() / dispatchCallbacks()
     * 立即以 Aborted / NotOpen 返回。配了自动重连时，本调用会撤销重连。
     *
     * @note 不抛异常。析构函数**不会**自动调用它——需要确定的断开时序（比如立即释放端口）
     *       时请显式调用。
     */
    virtual void close() noexcept = 0;

    /**
     * @brief 当前是否可收发。
     *
     * @retval true  state() == Connected。
     * @retval false 未 open / 正在连接 / 正在断开 / 重连等待中。
     */
    virtual bool isOpen() const noexcept = 0;

    /**
     * @brief 四态连接状态。
     *
     * @return Disconnected（未连接、连接失败、对端断开、主动关闭完成）、Connecting（正在连接）、
     *         Connected（可收发）、Disconnecting（正在主动关闭）。
     * @note 对外只有这 4 态：内部故障态并入 Disconnected，具体原因见断开回调的 reason。
     */
    virtual ConnectionState state() const noexcept = 0;

    /**
     * @brief 同步取一帧数据。
     *
     * 与 setDataHandler() **互斥**：已设置数据回调时返回 ModeConflict，
     * 要切回同步接收必须先 clearDataHandler()。
     *
     * @param view      输出视图。其 data 指向库内部缓冲，调用方**不得 free/delete、不得改写**；
     *                  有效期至下一次 receive() / close() / 对象析构。需长期保存请自行拷贝。
     * @param timeoutMs 等待毫秒：0 = 不等待（仅取队列里已有的），<0 = 无限等待。
     * @param error     调用方拥有；仅在返回 false 时写入原因（UTF-8）。
     * @retval true  取到一帧，view.data / view.size / view.from / view.frameId 均有效。
     *               UDP 场景必须读 view.from（数据来源）。
     * @retval false 见 error：Timeout、NotOpen、Aborted（被 close 打断）、ModeConflict（已设回调）、
     *               IoFailure。
     * @note 不抛异常。
     */
    virtual bool receive(ReceiveView& view, int timeoutMs, std::string& error) = 0;

    /**
     * @brief 当前参数。
     *
     * 已 open 时返回**生效配置**（含系统分配的实际端口等）；未 open 时返回该类型的默认配置。
     * 两者都不会返回空参数集，因此可以直接灌给界面做初始值。
     *
     * @return 键值参数副本，调用方拥有。
     * @note 需要强类型视图时用 `comm::paramsAs<TcpClientConfig>(link->params())`。
     */
    virtual LinkParams params() const = 0;

    // ---- 以下均有默认实现：不需要就不覆盖 ----

    /**
     * @brief 注册数据回调（异步接收）。
     *
     * 每收到一帧触发一次，与 receive() 互斥。**必须在 open() 之前注册**：open 时才把
     * 调度器交给内核，之后注册会让首帧走库的默认派发线程。
     *
     * @param handler 回调，参数为来源端点与借用缓冲（data 仅在回调期间有效，
     *                不得 free/delete、不得改写）。UDP 场景必须读 from。
     * @note 默认实现为空操作（该链路不支持回调）。
     */
    virtual void setDataHandler(DataHandler handler) { (void)handler; }

    /**
     * @brief 摘除数据回调。
     * @note 从异步接收切回 receive() 之前必须调用，否则 receive() 返回 ModeConflict。
     */
    virtual void clearDataHandler() noexcept {}

    /**
     * @brief 注册连接建立回调。
     *
     * 首次 open() 成功时触发一次，**自动重连恢复成功时也触发**（此期间 state() 为 Connecting）。
     * 用户主动 close() 与 open() 失败都不触发。宿主据此维护"已连接"显示，不必轮询 state()。
     *
     * @param handler 回调，参数为本地端点。
     */
    virtual void setConnectHandler(ConnectHandler handler) { (void)handler; }

    /// 摘除连接建立回调。
    virtual void clearConnectHandler() noexcept {}

    /**
     * @brief 注册异常断开回调（控制面，低频）。
     *
     * 仅**异常**断开触发：对端关闭、连接被重置、串口设备拔出、致命 I/O 错误。
     * 用户主动 close() 与 open() 失败不触发（前者自己发起，后者走返回值 + error）。
     *
     * @param handler 回调，参数为断开方端点、错误码、人类可读原因（UTF-8）。
     *                服务端会话断开时 peer.connectionId 标识具体会话，其余场景为 0。
     *                配了自动重连且本次将发起重连时，detail 末尾追加"（将自动重连）"。
     */
    virtual void setDisconnectHandler(DisconnectHandler handler) { (void)handler; }

    /// 摘除异常断开回调。
    virtual void clearDisconnectHandler() noexcept {}

    /**
     * @brief 注册会话接入回调（服务端能力）。
     *
     * 每个客户端 accept 成功触发一次，peer.connectionId 标识该会话（断开回调里同值同源）。
     * 不支持会话的链路调用本方法不报错，但回调永不触发。
     *
     * @param handler 回调，参数为该会话的端点。
     */
    virtual void setSessionHandler(SessionHandler handler) { (void)handler; }

    /// 摘除会话接入回调。
    virtual void clearSessionHandler() noexcept {}

    /**
     * @brief 注册回调调度器，决定用户回调最终落在哪条线程。
     *
     * Qt 传 `QMetaObject::invokeMethod`，MFC 传 `PostMessage` 即可把回调切到 UI 线程；
     * 不注入则回调落在库的串行回调线程（全局串行、多链路互不并发）。
     * **必须在 open() 之前注入**。
     *
     * @param hook 调度器：把"要执行的回调"交给调用方决定在哪个线程落地。
     * @note 默认实现为空操作（该链路不支持调度器）。
     */
    virtual void setDispatchHook(DispatchHook hook) { (void)hook; }

    /// 摘除调度器（回到库的默认派发线程）。
    virtual void clearDispatchHook() noexcept {}

    /**
     * @brief 在调用线程上泵一次回调队列（宿主主动驱动模式）。
     *
     * **一次调用就是一次泵**，库不会替你自动泵。只有"注册过回调的那个线程"才有资格驱动；
     * 泵一旦启用，本对象后续的 open/close 都保持该模式。
     *
     * @param timeoutMs 最多阻塞毫秒数：0 = 立即返回，<0 = 阻塞到有回调或 close。
     * @param error     调用方拥有；仅在返回 -1 时写入原因（UTF-8）。
     * @return 本次执行的回调数；-1 表示出错，见 error（NotRegistered / InvalidThread /
     *         NotOpen / NotSupported）。
     * @note 默认实现返回 -1 + NotSupported（该链路没有可泵的队列）。
     *       close() 会让阻塞中的泵立刻返回，但**断线不会让泵退出**。
     */
    virtual int dispatchCallbacks(int timeoutMs, std::string& error) {
        (void)timeoutMs;
        error = "NotSupported: 该链路没有可泵的回调队列";
        return -1;
    }

    /**
     * @brief 回调队列中待执行的个数（诊断用）。
     * @return 尚未泵出的回调数；不支持回调队列的链路恒为 0。
     */
    virtual std::size_t pendingCallbacks() const noexcept { return 0; }

    /**
     * @brief 本地端点。
     *
     * @return 已连接时为实际本地地址与端口（服务端为监听地址；绑 0 端口时这里是系统分配的
     *         实际端口）；未连接返回空端点（address 空、port = 0）。
     * @note TCP 服务端配 `bindPort = 0` 时，实际端口只能从这里取。
     */
    virtual Endpoint localEndpoint() const { return Endpoint{}; }

    /**
     * @brief 发送队列里还剩多少字节没写出去。
     * @return 待发字节数；不支持发送的链路恒为 0。
     */
    virtual std::size_t pendingSendBytes() const noexcept { return 0; }

    /**
     * @brief 数据面统计快照。
     *
     * 所有"不上报状态回调"的错误都在这里体现（sendErrors / recvErrors / droppedFrames /
     * callbackExceptions）。仅用户 open() 成功时清零；自动重连期间跨重连累计。
     *
     * @return 统计值副本；不支持统计的链路返回全零。
     * @note TcpServer 的 serverSessionsCurrent / serverSessionsAccepted 非 server 恒为 0。
     */
    virtual LinkStats stats() const { return LinkStats{}; }

    /**
     * @brief 能力查询：把基类指针转成某个能力接口。
     *
     * @code
     * if (comm::ISender* sender = link->as<comm::ISender>()) {
     *     sender->send(std::string("hello"), error);
     * }
     * @endcode
     *
     * @tparam T 能力接口类型（ISender / IEndpointSender / ISessionSender / IBroadcaster）。
     * @return 该链路具备此能力时返回非空指针（与 this 是同一对象），否则 nullptr。
     * @warning 依赖 RTTI（`/GR`，默认开启），且要求两侧同编译器、同 CRT——
     *          本库固定 MSVC v143 + `/MD`，跨版本混用不做保证。
     */
    template <class T>
    T* as() noexcept {
        return dynamic_cast<T*>(this);
    }
    template <class T>
    const T* as() const noexcept {
        return dynamic_cast<const T*>(this);
    }

protected:
    ILink() = default;
    ILink(const ILink&) = delete;             ///< 一条链路不能被两个对象持有
    ILink& operator=(const ILink&) = delete;
};

// 六、能力接口：链路具备什么能力，就额外继承什么

/**
 * @brief 单播发送能力（TCP 客户端 / UDP / 串口）。
 *
 * 语义：发送到"当前已建立的那个对端"。服务端有多个对端，不具备本能力——
 * 它用 ISessionSender / IBroadcaster。
 */
class QTC_API ISender {
public:
    virtual ~ISender() = default;

    /**
     * @brief 异步发送一段字节。
     *
     * 拷贝后入队即返回，不等待真正写出。**返回 false 只代表"没入队"**（未连接、参数非法），
     * 不代表对端没收到；发送失败只体现在 `stats().sendErrors` 与后续连接状态变化里。
     * 同一链路内多次发送严格 FIFO 保序。
     *
     * @param data  待发字节首地址，调用方拥有；函数内部拷贝，返回后可释放。可为空（size = 0）。
     * @param size  字节数。
     * @param error 调用方拥有；仅在返回 false 时写入原因（UTF-8），成功时不修改。
     * @retval true  已入队。对端是否收到不确定。
     * @retval false 见 error：NotOpen（未连接，含重连等待期）、InvalidArgument（空指针但 size > 0）、
     *               IoFailure（内部队列异常）。
     * @note 线程安全：任意线程可调。不抛异常。
     */
    virtual bool send(const std::uint8_t* data, std::size_t size, std::string& error) = 0;

    /**
     * @brief 异步发送一段文本（按字节原样发送，不做编码转换）。
     *
     * 等价于 `send(text.data(), text.size(), error)`。UTF-8 与否由调用方与对端约定，
     * 库不解释 payload。
     *
     * @param text  待发内容，调用方拥有；内部拷贝。
     * @param error 仅在返回 false 时写入原因（UTF-8）。
     * @retval true  已入队。
     * @retval false 见 error（NotOpen / IoFailure）。
     */
    virtual bool send(const std::string& text, std::string& error) = 0;

    /**
     * @brief 同步发送一段字节。
     *
     * 入队后**等待本次写入完成**。返回 true 表示已交给内核（不等于对端已读走）。
     *
     * @param data      待发字节首地址，调用方拥有；函数内部拷贝。
     * @param size      字节数。
     * @param timeoutMs 最长等待毫秒数；0 = 立即返回当前结果，<0 = 无限等待。
     * @param written   输出：本次已写入的字节数；失败时为已部分写入量（可能非 0）。
     * @param error     仅在返回 false 时写入原因（UTF-8）。
     * @retval true  全部写完。
     * @retval false 见 error：Timeout（超时，written 为已写部分）、NotOpen、Aborted（被 close 打断）、
     *               InvalidArgument、IoFailure。
     * @warning 会阻塞当前线程，不要在 UI 线程用无限等待（timeoutMs < 0）。
     */
    virtual bool sendSync(const std::uint8_t* data, std::size_t size, int timeoutMs,
                          std::size_t& written, std::string& error) = 0;

    /**
     * @brief 同步发送一段文本（按字节原样发送）。
     *
     * 等价于 `sendSync(text.data(), text.size(), ...)`；内部丢弃 written（不需要时用这个）。
     *
     * @param text      待发内容，调用方拥有。
     * @param timeoutMs 最长等待毫秒数；0 = 立即返回，<0 = 无限等待。
     * @param error     仅在返回 false 时写入原因（UTF-8）。
     * @retval true  全部写完。
     * @retval false 见 error（Timeout / NotOpen / Aborted / IoFailure）。
     */
    virtual bool sendSync(const std::string& text, int timeoutMs, std::string& error) = 0;
};

/**
 * @brief 定向到任意端点的发送能力（UDP 专属）。
 *
 * 用于免连接模式：每次发送自己指定目标地址，不必先 open 到某个 peer。
 */
class QTC_API IEndpointSender {
public:
    virtual ~IEndpointSender() = default;

    /**
     * @brief 异步发送到指定端点（免连接模式）。
     *
     * 每次发送自带目标地址，不依赖 open 时配置的 peer。connected 模式下也可以用，
     * 两者互不影响。
     *
     * @param target 目标端点，只用 address / port，connectionId 被忽略。
     *               地址非法或端口为 0 返回 InvalidArgument。
     * @param data   待发字节首地址，调用方拥有；内部拷贝。
     * @param size   字节数。
     * @param error  仅在返回 false 时写入原因（UTF-8）。
     * @retval true  已入队。
     * @retval false 见 error：NotOpen（未 open）、InvalidArgument（目标非法/空指针）、
     *               IoFailure（单报文超过 maxDatagram 也归此类）。
     * @note 无对应"发送是否真的到达"的保证，UDP 本身不保证送达。
     */
    virtual bool sendToEndpoint(const Endpoint& target, const std::uint8_t* data,
                                std::size_t size, std::string& error) = 0;

    /**
     * @brief 异步发送文本到指定端点。
     *
     * 等价于 `sendToEndpoint(target, text.data(), text.size(), error)`。
     *
     * @param target 目标端点（只用 address / port）。
     * @param text   待发内容，调用方拥有；内部拷贝。
     * @param error  仅在返回 false 时写入原因（UTF-8）。
     * @retval true  已入队。
     * @retval false 见 error（NotOpen / InvalidArgument / IoFailure）。
     */
    virtual bool sendToEndpoint(const Endpoint& target, const std::string& text,
                                std::string& error) = 0;

    /**
     * @brief 同步发送到指定端点。
     *
     * @param target    目标端点（只用 address / port）。
     * @param data      待发字节首地址，调用方拥有；内部拷贝。
     * @param size      字节数。
     * @param timeoutMs 最长等待毫秒数；0 = 立即返回，<0 = 无限等待。
     * @param written   输出：本次已写入的字节数。
     * @param error     仅在返回 false 时写入原因（UTF-8）。
     * @retval true  写完。
     * @retval false 见 error（Timeout / NotOpen / Aborted / InvalidArgument / IoFailure）。
     */
    virtual bool sendToEndpointSync(const Endpoint& target, const std::uint8_t* data,
                                    std::size_t size, int timeoutMs,
                                    std::size_t& written, std::string& error) = 0;

    /**
     * @brief 同步发送文本到指定端点（丢弃 written）。
     *
     * @param target    目标端点（只用 address / port）。
     * @param text      待发内容，调用方拥有。
     * @param timeoutMs 最长等待毫秒数；0 = 立即返回，<0 = 无限等待。
     * @param error     仅在返回 false 时写入原因（UTF-8）。
     * @retval true  写完。
     * @retval false 见 error（Timeout / NotOpen / Aborted / InvalidArgument / IoFailure）。
     */
    virtual bool sendToEndpointSync(const Endpoint& target, const std::string& text,
                                    int timeoutMs, std::string& error) = 0;
};

/**
 * @brief 定向到某个会话的发送能力（TCP 服务端专属）。
 *
 * connectionId 来自 SessionHandler 或数据回调的 from.connectionId。
 */
class QTC_API ISessionSender {
public:
    virtual ~ISessionSender() = default;

    /**
     * @brief 异步发送到指定会话。
     *
     * 定向投递给服务端的**某一连接**，不影响其他会话。
     *
     * @param connectionId 会话标识，来自 SessionHandler 的 peer.connectionId 或数据回调的
     *                     from.connectionId。传 0 或已断开的 id 返回 NoSession。
     * @param data         待发字节首地址，调用方拥有；内部拷贝。
     * @param size         字节数。
     * @param error        仅在返回 false 时写入原因（UTF-8）。
     * @retval true  已入队。
     * @retval false 见 error：NotOpen、NoSession（该会话不存在/已断开）、InvalidArgument、IoFailure。
     */
    virtual bool sendToSession(std::uint32_t connectionId, const std::uint8_t* data,
                               std::size_t size, std::string& error) = 0;

    /**
     * @brief 异步发送文本到指定会话。
     *
     * 等价于 `sendToSession(connectionId, text.data(), text.size(), error)`。
     *
     * @param connectionId 会话标识（见上）。
     * @param text         待发内容，调用方拥有；内部拷贝。
     * @param error        仅在返回 false 时写入原因（UTF-8）。
     * @retval true  已入队。
     * @retval false 见 error（NotOpen / NoSession / InvalidArgument / IoFailure）。
     */
    virtual bool sendToSession(std::uint32_t connectionId, const std::string& text,
                               std::string& error) = 0;

    /**
     * @brief 同步发送到指定会话。
     *
     * 需要"确认这一条已经写出去"时用它（广播没有同步版本）。
     *
     * @param connectionId 会话标识（见上）。
     * @param data         待发字节首地址，调用方拥有；内部拷贝。
     * @param size         字节数。
     * @param timeoutMs    最长等待毫秒数；0 = 立即返回，<0 = 无限等待。
     * @param written      输出：本次已写入的字节数。
     * @param error        仅在返回 false 时写入原因（UTF-8）。
     * @retval true  写完。
     * @retval false 见 error：Timeout / NotOpen / NoSession / Aborted / InvalidArgument / IoFailure。
     * @warning 会阻塞当前线程；会话在等待期间断开时返回 NoSession 或 IoFailure。
     */
    virtual bool sendToSessionSync(std::uint32_t connectionId, const std::uint8_t* data,
                                   std::size_t size, int timeoutMs,
                                   std::size_t& written, std::string& error) = 0;

    /**
     * @brief 同步发送文本到指定会话（丢弃 written）。
     *
     * @param connectionId 会话标识（见上）。
     * @param text         待发内容，调用方拥有。
     * @param timeoutMs    最长等待毫秒数；0 = 立即返回，<0 = 无限等待。
     * @param error        仅在返回 false 时写入原因（UTF-8）。
     * @retval true  写完。
     * @retval false 见 error（Timeout / NotOpen / NoSession / Aborted / InvalidArgument / IoFailure）。
     */
    virtual bool sendToSessionSync(std::uint32_t connectionId, const std::string& text,
                                   int timeoutMs, std::string& error) = 0;
};

/**
 * @brief 向全部会话广播的能力（TCP 服务端专属）。
 *
 * 异步，单个 payload 入队 N 份。
 * @param queued 输出成功入队的会话数；快照取自家调用时刻，之后新接入的会话收不到本次广播。
 * @retval true  至少向一个会话入队；@retval false 见 error（NotOpen / NoSession / InvalidArgument）。
 * 已断开的会话在快照之后掉线时，该份写入按正常发送失败计入 sendErrors，不影响其余会话。
 * **不提供 Sync 版本**：广播是 N 条独立写，"全部完成"没有清晰的超时语义；
 * 需要确认某会话送达请用 sendToSessionSync 定向发送。
 */
class QTC_API IBroadcaster {
public:
    virtual ~IBroadcaster() = default;

    /**
     * @brief 向全部已接入会话广播一段字节（异步）。
     *
     * 单个 payload 入队 N 份（N = 调用时刻的会话数），同一份内存由 N 条写队列共享，
     * 内存不是 O(N)。N 份按各自会话的 FIFO 顺序写出；某个会话写失败只计入
     * `stats().sendErrors`，不影响其余会话。
     *
     * @param data   待发字节首地址，调用方拥有；内部拷贝一份供全部会话共享。
     * @param size   字节数。
     * @param queued 输出：成功入队的会话数。会话快照取自家调用时刻，
     *               **之后新接入的会话收不到本次广播**。
     * @param error  仅在返回 false 时写入原因（UTF-8）。
     * @retval true  至少向一个会话入队（queued ≥ 1）。
     * @retval false 见 error：NotOpen、NoSession（当时没有任何会话）、InvalidArgument、IoFailure。
     * @note 快照之后掉线的会话，其那一份写入按正常发送失败计入 sendErrors。
     *       **不提供 Sync 版本**：广播是 N 条独立写，"全部完成"没有清晰的超时语义；
     *       需要确认某会话送达请用 sendToSessionSync 定向发送。
     */
    virtual bool sendToAll(const std::uint8_t* data, std::size_t size,
                           std::size_t& queued, std::string& error) = 0;

    /**
     * @brief 向全部已接入会话广播一段文本（异步）。
     *
     * 等价于 `sendToAll(text.data(), text.size(), queued, error)`；语义与上者完全一致。
     *
     * @param text   待发内容，调用方拥有；内部拷贝。
     * @param queued 输出：成功入队的会话数（快照语义，见上）。
     * @param error  仅在返回 false 时写入原因（UTF-8）。
     * @retval true  至少向一个会话入队。
     * @retval false 见 error（NotOpen / NoSession / InvalidArgument / IoFailure）。
     */
    virtual bool sendToAll(const std::string& text, std::size_t& queued,
                           std::string& error) = 0;
};

// 七、工厂与注册宏

/// 一种已注册的链路类型。
struct LinkTypeInfo {
    std::string id;           ///< 稳定标识，即 ILink::typeId()
    std::string displayName;  ///< 界面显示名（中文）
};

/// 自注册一种链路。必须写在实现类**所在的那个 .cpp** 末尾（同一编译单元），
/// 这样静态初始化器不会因为"该 .obj 没有被引用的符号"而被链接器排除。
///
/// 只需要 `#include <QTCommunication/CommLink.h>`，不需要任何内部头。
///
/// @param ImplClass   实现类（可写命名空间限定，如 `detail::CanImpl`）
/// @param typeId      稳定标识字符串，发布后不可改
/// @param displayName 界面显示名（UTF-8 中文）
#define QTC_REG_LINK_CAT2(a, b) a##b
#define QTC_REG_LINK_CAT(a, b) QTC_REG_LINK_CAT2(a, b)
#define QTC_REGISTER_LINK(ImplClass, typeId, displayName)                             \
    namespace {                                                                       \
    [[maybe_unused]] const bool QTC_REG_LINK_CAT(qtc_reg_link_, __LINE__) =           \
        ::comm::detail::registerLink<ImplClass>(typeId, displayName);                  \
    }

namespace detail {

/**
 * @brief 底层登记入口：把一种链路注册进工厂。
 *
 * **一般不用直接调用**，写 `QTC_REGISTER_LINK` 即可（它负责生成构造器）。
 *
 * @param typeId      稳定类型标识，不能为空，且不能与已注册的重复（重复时先到者生效）。
 * @param displayName 界面显示名（UTF-8 中文），可为 nullptr（按空串处理）。
 * @param factory     构造器函数指针，不能为 nullptr；每次调用应返回新对象。
 * @retval true  登记成功。
 * @retval false 参数为空 / factory 为空 / 该 typeId 已注册。
 * @note 线程安全（内部加锁）。库加载期由静态初始化器调用，宿主不需要关心返回值。
 */
QTC_API bool registerLinkFactory(const char* typeId, const char* displayName,
                                 std::unique_ptr<ILink> (*factory)());

/**
 * @brief 类型反射式登记：只写实现类名，登记器自己生成构造器。
 *
 * 由 `QTC_REGISTER_LINK` 宏调用，一般不需要手写。
 *
 * @tparam ImplT 实现类；**调用点必须能看到它的完整定义**（即写在实现类所在的 .cpp 里）。
 * @param typeId      稳定类型标识。
 * @param displayName 界面显示名（UTF-8 中文）。
 * @retval true  登记成功。
 * @retval false 参数为空或该 typeId 已注册。
 */
template <class ImplT>
inline bool registerLink(const char* typeId, const char* displayName) {
    return registerLinkFactory(typeId, displayName, []() -> std::unique_ptr<ILink> {
        return std::unique_ptr<ILink>(new ImplT());
    });
}

} // namespace detail

/**
 * @brief 链路工厂：按 typeId 造对象、按 typeId 查存在、枚举全部已注册类型。
 *
 * 内部没有任何 switch —— 内置四种由各自实现文件在库加载时自注册，新增链路
 * 不需要改本文件，也不需要改公共头。这与工具框架的 ToolFactory 同构，
 * 区别是这里只有一个程序集，因此不需要跨 DLL 的 C 导出符号层。
 *
 * @code
 * std::string error;
 * std::unique_ptr<comm::ILink> link = comm::LinkFactory::create("tcp-client", error);
 * if (!link) { ... }
 * comm::TcpClientConfig cfg;
 * cfg.remoteHost = "127.0.0.1";
 * cfg.remotePort = 9000;
 * if (!link->open(comm::toParams(cfg), error)) { ... }
 * auto* sender = link->as<comm::ISender>();
 * sender->send(std::string("hello"), error);
 * @endcode
 */
class QTC_API LinkFactory {
public:
    /**
     * @brief 按 typeId 造一条链路。
     *
     * @param typeId 类型标识，取值来自 `availableTypes()`，如 "tcp-client" / "udp" / "can"。
     * @param error  调用方拥有；仅在返回 nullptr 时写入原因（UTF-8）。
     * @return 新建对象（调用方以 unique_ptr 持有，析构经虚析构回到 DLL 内）；
     *         未注册的类型返回 nullptr 并写入 `UnsupportedType` 错误。
     * @note 每次调用都返回**新对象**，互不共享状态。
     */
    static std::unique_ptr<ILink> create(const std::string& typeId, std::string& error);

    /**
     * @brief 按 typeId 造一条链路（不带错误信息）。
     *
     * @param typeId 类型标识，见上。
     * @return 新建对象；未注册返回 nullptr。拿不到原因时用带 error 的重载。
     */
    static std::unique_ptr<ILink> create(const std::string& typeId);

    /**
     * @brief 按内置枚举造一条链路。
     *
     * 等价于 `create(linkKindName(kind))`，只覆盖内置四种；扩展类型请用 typeId 重载。
     *
     * @param kind 内置传输标签。
     * @return 新建对象；理论上不会返回 nullptr（除非该内置类型未注册，属构建异常）。
     */
    static std::unique_ptr<ILink> create(LinkKind kind);

    /**
     * @brief 该 typeId 是否已注册。
     *
     * @param typeId 类型标识（大小写敏感，与注册时一致）。
     * @retval true  可直接 create。
     * @retval false 未注册，create 会失败。
     */
    static bool hasType(const std::string& typeId);

    /**
     * @brief 枚举全部已注册类型。
     *
     * 按注册顺序返回（内置四种恒在其中）。界面下拉框、工程文件的 `kind=` 都从这里取，
     * 因此新增链路后不需要任何额外登记。
     *
     * @return 类型列表副本（id + 中文显示名）；不会为空（库加载时至少注册四种）。
     */
    static std::vector<LinkTypeInfo> availableTypes();
};

// 八、校验、解析与参数互转

/**
 * @brief 校验公共选项（分帧 / 重连 / 入站队列）。
 *
 * 规则：`reconnect.intervalMs ≥ 1` 且 `≤ maxIntervalMs`、`lengthFieldBytes ∈ {1,2,4}`、
 * `maxFrameBytes > 0`、`maxPendingFrames > 0`。
 *
 * @param options 待校验选项，调用方拥有，函数只读不修改。
 * @param error   调用方拥有；仅在返回 false 时写入首个不合法项的说明（UTF-8），成功时不修改。
 * @retval true  全部合法。
 * @retval false 至少一项越界，见 error。不抛异常。
 */
QTC_API bool validateOptions(const LinkOptions& options, std::string& error);

/**
 * @brief 校验一份 TCP 客户端配置。
 *
 * 先调 validateOptions(config.options)，再校验传输字段：`remoteHost` 非空、
 * `remotePort` 非 0、`connectTimeoutMs ≥ 0`。
 *
 * @param config 待校验配置，调用方拥有，函数只读不修改。
 * @param error  仅在返回 false 时写入首个不合法项的说明（UTF-8）。
 * @retval true  通过，可直接 toParams() 后 open()。
 * @retval false 配置不完整或取值越界，见 error。
 */
QTC_API bool validateConfig(const TcpClientConfig& config, std::string& error);

/**
 * @brief 校验一份 TCP 服务端配置。
 *
 * 先调 validateOptions，再校验：`bindPort` 允许为 0（系统分配）、`backlog > 0`、
 * `maxSessions > 0`。
 *
 * @param config 待校验配置，调用方拥有，函数只读不修改。
 * @param error  仅在返回 false 时写入原因（UTF-8）。
 * @retval true  通过。
 * @retval false 见 error。
 */
QTC_API bool validateConfig(const TcpServerConfig& config, std::string& error);

/**
 * @brief 校验一份 UDP 配置。
 *
 * 先调 validateOptions，再校验：`maxDatagram ∈ (0, 65507]`。
 * `peerHost` 为空是合法的（免连接模式）。
 *
 * @param config 待校验配置，调用方拥有，函数只读不修改。
 * @param error  仅在返回 false 时写入原因（UTF-8）。
 * @retval true  通过。
 * @retval false 见 error。
 */
QTC_API bool validateConfig(const UdpConfig& config, std::string& error);

/**
 * @brief 校验一份串口配置。
 *
 * 先调 validateOptions，再校验：`portName` 非空、`baudRate > 0`、
 * `dataBits ∈ [5,8]`。
 *
 * @param config 待校验配置，调用方拥有，函数只读不修改。
 * @param error  仅在返回 false 时写入原因（UTF-8）。
 * @retval true  通过。
 * @retval false 见 error。
 */
QTC_API bool validateConfig(const SerialConfig& config, std::string& error);

/**
 * @brief 解析 `key=value;...` 文本为一份 TCP 客户端配置。
 *
 * 认公共键（`name` / `frame` / `maxframe` / `delimiter` / `len-header` / `reconnect` /
 * `reconnect-interval` / `reconnect-max-interval` / `reconnect-attempts` / `maxpending` /
 * `overflow`）与本类型键（`remote` / `local` / `timeout` / `nodelay` / `keepalive` /
 * `keepalive-idle`）。
 * `kind=` 可省略；若出现则必须与本函数类型一致。出现**不属于本类型**的键直接失败并指名该键。
 * 解析通过后内部再做一次 validateConfig，两者都通过才返回 true。
 *
 * @param text  配置文本，调用方拥有，函数只读。`;` 分隔、空段忽略、两端空白被裁掉。
 * @param out   输出配置；**仅返回 true 时内容有效**（失败时内容未定义）。
 * @param error 仅在返回 false 时写入原因（UTF-8），含出错键名。
 * @retval true  解析并校验通过。
 * @retval false 格式非法、键不属于本类型、取值非法或校验不通过。
 * @note 不抛异常。该文本格式与 LinkParams::toText() 同源，可互转。
 */
QTC_API bool parseConfig(const std::string& text, TcpClientConfig& out, std::string& error);

/// @copydoc parseConfig(const std::string&, TcpClientConfig&, std::string&)
///        本类型专属键：`bind` / `backlog` / `maxsessions`。
QTC_API bool parseConfig(const std::string& text, TcpServerConfig& out, std::string& error);

/// @copydoc parseConfig(const std::string&, TcpClientConfig&, std::string&)
///        本类型专属键：`bind`（别名 `udp-bind`）/ `peer` / `broadcast` / `maxdatagram`。
QTC_API bool parseConfig(const std::string& text, UdpConfig& out, std::string& error);

/// @copydoc parseConfig(const std::string&, TcpClientConfig&, std::string&)
///        本类型专属键：`port` / `baud` / `databits` / `parity` / `stopbits` / `flow`。
QTC_API bool parseConfig(const std::string& text, SerialConfig& out, std::string& error);

/**
 * @brief 只从文本里取出 `kind=`。
 *
 * 用于"先知道是什么链路，再调对应的 parseConfig"这种两段式加载。其它键一律不解释。
 *
 * @param text  配置文本，调用方拥有，函数只读。
 * @param out   输出传输类型；**仅返回 true 时有效**（只认内置四种）。
 * @param error 仅在返回 false 时写入原因（UTF-8）：缺 `kind` 项或取值未知。
 * @retval true  文本里存在且能识别 `kind=`。
 * @retval false 缺失或未知，见 error。
 */
QTC_API bool parseLinkKind(const std::string& text, LinkKind& out, std::string& error);

/**
 * @brief TCP 客户端配置 → 键值参数。
 *
 * 生成的键与 `parseConfig` 认的键完全一致，因此结果可直接喂 `ILink::open()`，
 * 也能直接 `toText()` 落盘。缺失的可选字段会写默认值（往返保真）。
 *
 * @param config 源配置，调用方拥有，函数只读。
 * @return 键值参数副本（含 `kind=tcp-client`），调用方拥有。
 */
QTC_API LinkParams toParams(const TcpClientConfig& config);

/// @brief TCP 服务端配置 → 键值参数（含 `kind=tcp-server`）。
QTC_API LinkParams toParams(const TcpServerConfig& config);

/// @brief UDP 配置 → 键值参数（含 `kind=udp`）。
QTC_API LinkParams toParams(const UdpConfig& config);

/// @brief 串口配置 → 键值参数（含 `kind=serial`）。
QTC_API LinkParams toParams(const SerialConfig& config);

/**
 * @brief 键值参数 → TCP 客户端配置（纯映射）。
 *
 * 缺失的键取**默认值**，未知键**忽略**，不做任何校验（需要校验请再调 validateConfig）。
 * 因此界面半填状态也能安全调用。
 *
 * @param params 源参数，调用方拥有，函数只读。
 * @param out    输出配置；成功恒被完整赋值（不会留未初始化字段）。
 */
QTC_API void fromParams(const LinkParams& params, TcpClientConfig& out);

/// @brief 键值参数 → TCP 服务端配置（纯映射，语义同上）。
QTC_API void fromParams(const LinkParams& params, TcpServerConfig& out);

/// @brief 键值参数 → UDP 配置（纯映射，语义同上）。
QTC_API void fromParams(const LinkParams& params, UdpConfig& out);

/// @brief 键值参数 → 串口配置（纯映射，语义同上）。
QTC_API void fromParams(const LinkParams& params, SerialConfig& out);

/**
 * @brief 便捷模板：键值参数 → 强类型配置（返回值形式）。
 *
 * @code
 * const comm::TcpClientConfig cfg = comm::paramsAs<comm::TcpClientConfig>(link->params());
 * @endcode
 *
 * @tparam Cfg 目标配置类型（TcpClientConfig / TcpServerConfig / UdpConfig / SerialConfig）。
 * @param params 源参数，调用方拥有，函数只读。
 * @return 配置值；语义等同 fromParams（缺失取默认、未知忽略、不校验）。
 */
template <class Cfg>
Cfg paramsAs(const LinkParams& params) {
    Cfg config;
    fromParams(params, config);
    return config;
}

// 九、运行时

/// 运行时参数。整个进程只有一套 I/O 线程池，首次 open() 时启动。
struct RuntimeOptions {
    int ioThreads = 0;        ///< I/O 线程数；0 = 按 CPU 核数自动取一半（夹在 2~4）
    int dispatchThreads = 1;  ///< 默认模式的回调线程数；回调经 strand 派发，任意取值下均串行
};

/**
 * @brief 配置进程级线程数。
 *
 * **必须在第一次 open() 之前调用**，之后再调用无效（不报错，直接忽略）。
 * 整个进程只有一套 I/O 线程池，四条内置链路共用。
 *
 * @param options 只读引用，调用方拥有；函数复制其中的数值，返回后可销毁。
 * @note 不抛异常。
 */
QTC_API void configureRuntime(const RuntimeOptions& options);

/**
 * @brief 停止所有 I/O 线程。
 *
 * 进程退出前可选调用。调用前必须保证所有链路对象都已析构或 close()，
 * 否则在途 handler 会落到已停止的上下文上。
 *
 * @note 幂等，不抛异常。调用后再 open() 会重新启动线程池。
 */
QTC_API void shutdownRuntime() noexcept;

/**
 * @brief 枚举本机可用串口名。
 *
 * 纯查询，与任何链路实例无关，可在建链前调用（界面的端口下拉就用它）。
 *
 * @return 端口名列表（如 "COM3"），按端口号**数值**升序（COM2 < COM10）；
 *         无串口或枚举失败返回空表。调用方拥有。
 * @note 不抛异常。
 */
QTC_API std::vector<std::string> availableSerialPorts();

/**
 * @brief 库版本号字符串。
 *
 * @return 静态字符串，形如 "4.0.0"（与 QTCOMMUNICATION_VERSION_STRING 同源）。
 *         调用方不得释放。
 */
QTC_API const char* version() noexcept;

} // namespace comm
