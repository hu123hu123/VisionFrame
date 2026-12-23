#pragma once

#include <functional>
#include <string>
#include <vector>

#include <QWidget>

#include "LinkEditorFactory.h"
#include "QTCommunication/CommLink.h"

#ifndef QTCOMMUNICATIONCTRL_API
#  if defined(QTCOMMUNICATIONCTRL_LIBRARY)
#    define QTCOMMUNICATIONCTRL_API Q_DECL_EXPORT
#  else
#    define QTCOMMUNICATIONCTRL_API Q_DECL_IMPORT
#  endif
#endif

namespace Ui {
class TcpClientEditor;
class TcpServerEditor;
class UdpEditor;
class SerialEditor;
class FrameEditor;
class ReconnectEditor;
class QueueEditor;
}

/// TCP 客户端参数。界面由 Qt Designer 的 TcpClientEditor.ui 生成。
///
/// 3.0.0 起每个传输页**自带完整 config**：页面内嵌一个 LinkOptionsEditor，
/// `setValue/value` 一并读写 `config.options`（名称 / 分帧 / 重连 / 队列），
/// 外部不再需要把 frame 单独灌进来。
class QTCOMMUNICATIONCTRL_API TcpClientEditor : public QWidget, public ILinkEditor {
    Q_OBJECT
public:
    /// @brief 构造 TCP 客户端参数页。
    /// @param parent 交给 Qt 的父对象，可为 nullptr。
    explicit TcpClientEditor(QWidget* parent = nullptr);
    ~TcpClientEditor() override;

    // ---- ILinkEditor：语义见 LinkEditorFactory.h 的接口注释 ----

    /// @copydoc ILinkEditor::widget
    QWidget* widget() override { return this; }

    /// @copydoc ILinkEditor::setParams
    /// @note 缺失键保持页面当前值；不触发 edited()。
    void setParams(const comm::LinkParams& params) override;

    /// @copydoc ILinkEditor::params
    /// @note 结果等价于 `toParams(value())`。
    comm::LinkParams params() const override;

    /// @copydoc ILinkEditor::isConfigValid
    bool isConfigValid(QString* reason = nullptr) const override;

    /// @copydoc ILinkEditor::setEditable
    void setEditable(bool editable) override;

    // ---- 强类型便捷接口：内部就是 toParams / fromParams 的一次转换 ----

    /**
     * @brief 用强类型配置回填页面。
     *
     * 等价于 `setParams(comm::toParams(value))`；一并读写内嵌的公共选项区。
     *
     * @param value 源配置，调用方拥有，函数只读。
     * @note 不触发 edited() 信号（内部挡信号），因此不会与用户改动混淆。
     */
    void setValue(const comm::TcpClientConfig& value);

    /**
     * @brief 从页面读出强类型配置。
     *
     * @return 配置值，等价于 `comm::paramsAs<comm::TcpClientConfig>(params())`；
     *         含传输字段与公共选项，未校验。
     */
    comm::TcpClientConfig value() const;

    /**
     * @brief 公共选项区（名称 / 分帧 / 重连 / 队列）是否露出。
     *
     * **隐藏只是 setVisible(false)，值照常往返**：`setValue()` 照样灌、`value()` 照样读，
     * 不会因为隐藏而被改写回默认值。
     *
     * @param visible true = 显示（默认）；false = 隐藏但保留数据。
     */
    void setOptionsVisible(bool visible);

signals:
    /// @brief 用户改动任意字段（含内嵌公共选项区）后发出。
    /// @note setValue() / setParams() 触发的程序赋值不发信号。
    void edited();

private:
    Ui::TcpClientEditor* ui = nullptr;
};

/// TCP 服务端（监听）参数。
class QTCOMMUNICATIONCTRL_API TcpServerEditor : public QWidget, public ILinkEditor {
    Q_OBJECT
public:
    /// @brief 构造 TCP 服务端参数页。
    /// @param parent 交给 Qt 的父对象，可为 nullptr。
    explicit TcpServerEditor(QWidget* parent = nullptr);
    ~TcpServerEditor() override;

    /// @copydoc ILinkEditor::widget
    QWidget* widget() override { return this; }

    /// @copydoc ILinkEditor::setParams
    /// @note 缺失键保持页面当前值；不触发 edited()。
    void setParams(const comm::LinkParams& params) override;

    /// @copydoc ILinkEditor::params
    /// @note 结果等价于 `toParams(value())`。
    comm::LinkParams params() const override;

    /// @copydoc ILinkEditor::isConfigValid
    bool isConfigValid(QString* reason = nullptr) const override;

    /// @copydoc ILinkEditor::setEditable
    void setEditable(bool editable) override;

    /**
     * @brief 用强类型配置回填页面。
     * @param value 源配置，调用方拥有，函数只读。
     * @note 等价于 `setParams(comm::toParams(value))`；不触发 edited()。
     */
    void setValue(const comm::TcpServerConfig& value);

    /**
     * @brief 从页面读出强类型配置。
     * @return 配置值（含 `bindPort = 0` 这种"系统分配"语义的原始输入，未校验）。
     */
    comm::TcpServerConfig value() const;

    /**
     * @brief 公共选项区是否露出。
     * @param visible true = 显示（默认）；false = 隐藏但保留数据，值照常往返。
     */
    void setOptionsVisible(bool visible);

signals:
    /// @brief 用户改动任意字段（含内嵌公共选项区）后发出。
    void edited();

private:
    Ui::TcpServerEditor* ui = nullptr;
};

/// UDP 参数。注意：`options.frame` 对 UDP 恒被忽略（UdpCore 强制 Raw），
/// 界面把分帧区置灰并给出提示，但**仍然读写它** —— 保持四页形状一致、值往返不丢。
class QTCOMMUNICATIONCTRL_API UdpEditor : public QWidget, public ILinkEditor {
    Q_OBJECT
public:
    /// @brief 构造 UDP 参数页。
    /// @param parent 交给 Qt 的父对象，可为 nullptr。
    explicit UdpEditor(QWidget* parent = nullptr);
    ~UdpEditor() override;

    /// @copydoc ILinkEditor::widget
    QWidget* widget() override { return this; }

    /// @copydoc ILinkEditor::setParams
    /// @note 缺失键保持页面当前值；不触发 edited()。
    void setParams(const comm::LinkParams& params) override;

    /// @copydoc ILinkEditor::params
    /// @note 结果等价于 `toParams(value())`；分帧字段照常输出（虽然 UDP 会忽略它）。
    comm::LinkParams params() const override;

    /// @copydoc ILinkEditor::isConfigValid
    bool isConfigValid(QString* reason = nullptr) const override;

    /// @copydoc ILinkEditor::setEditable
    void setEditable(bool editable) override;

    /**
     * @brief 用强类型配置回填页面。
     * @param value 源配置，调用方拥有，函数只读。
     * @note 等价于 `setParams(comm::toParams(value))`；不触发 edited()。
     */
    void setValue(const comm::UdpConfig& value);

    /**
     * @brief 从页面读出强类型配置。
     * @return 配置值（含 peer 设置与广播开关，未校验）。
     */
    comm::UdpConfig value() const;

    /**
     * @brief 公共选项区是否露出。
     * @param visible true = 显示（默认）；false = 隐藏但保留数据，值照常往返。
     */
    void setOptionsVisible(bool visible);

signals:
    /// @brief 用户改动任意字段（含内嵌公共选项区）后发出。
    void edited();

private:
    Ui::UdpEditor* ui = nullptr;
};

/// 串口参数。注意：`options.frame` 的读写与其它三页一致；本页的差异在端口名。
///
/// **端口名可枚举**：`portNameCombo` 是可编辑组合框，列表来自
/// `comm::availableSerialPorts()`（真实调用通信库的导出函数），用户也能直接手输。
/// 已拔出/未检测到的端口**不会被静默改值**：枚举结果里没有它时，列表末尾追加一项
/// `"COMx（未检测到）"` 并选中，而 `value()` 仍返回 `COMx`。
class QTCOMMUNICATIONCTRL_API SerialEditor : public QWidget, public ILinkEditor {
    Q_OBJECT
public:
    /// @brief 构造串口参数页。
    /// @param parent 交给 Qt 的父对象，可为 nullptr。
    /// @note 构造时不枚举端口（惰性），首次显示时才探测硬件。
    explicit SerialEditor(QWidget* parent = nullptr);
    ~SerialEditor() override;

    /// @copydoc ILinkEditor::widget
    QWidget* widget() override { return this; }

    /// @copydoc ILinkEditor::setParams
    /// @note 缺失键保持页面当前值；不触发 edited()。
    void setParams(const comm::LinkParams& params) override;

    /// @copydoc ILinkEditor::params
    /// @note 结果等价于 `toParams(value())`。
    comm::LinkParams params() const override;

    /// @copydoc ILinkEditor::isConfigValid
    bool isConfigValid(QString* reason = nullptr) const override;

    /// @copydoc ILinkEditor::setEditable
    void setEditable(bool editable) override;

    /**
     * @brief 用强类型配置回填页面。
     *
     * 端口名走"枚举里有就选中、没有就追加 `COMx（未检测到）`"的逻辑，
     * 因此**已拔出的端口不会被静默改值**。
     *
     * @param value 源配置，调用方拥有，函数只读。
     * @note 等价于 `setParams(comm::toParams(value))`；不触发 edited()。
     */
    void setValue(const comm::SerialConfig& value);

    /**
     * @brief 从页面读出强类型配置。
     * @return 配置值（端口名优先取下拉项的 itemData，手输时回落编辑框文本；未校验）。
     */
    comm::SerialConfig value() const;

    /**
     * @brief 公共选项区是否露出。
     * @param visible true = 显示（默认）；false = 隐藏但保留数据，值照常往返。
     */
    void setOptionsVisible(bool visible);

    /**
     * @brief 重新枚举串口并刷新下拉框。
     *
     * 首次显示时自动跑一次（见 showEvent），"刷新"按钮也走它。无串口机器上枚举返回空表：
     * 下拉为空、不崩、仍可手输。
     *
     * @note 调用 `comm::availableSerialPorts()`，会触发一次系统查询（几十毫秒级）。
     */
    void refreshPorts();

    /**
     * @brief 注入串口枚举器（测试 / 宿主自定义）。
     *
     * @param fn 返回端口名列表的函数；传空 `std::function` = 恢复默认实现
     *           （`comm::availableSerialPorts()`）。
     * @note 做成 static 而非数据成员：`std::function` 成员会让导出类触发 C4251
     *       （工程 `/W4 /WX`）。实现里是 `.cpp` 内的函数内静态变量。
     * @warning 进程级全局设置，影响所有 SerialEditor 实例。
     */
    static void setPortEnumerator(std::function<std::vector<std::string>()> fn);

signals:
    /// @brief 任一字段（含内嵌公共选项区）被用户改动后发出。
    void edited();

protected:
    /// @brief 首次显示时惰性枚举一次端口。
    /// @param event 显示事件（Qt 传入，函数不接管所有权）。
    void showEvent(QShowEvent* event) override;

private:
    /// 把端口名落到组合框上：列表里有就选中，没有就追加"（未检测到）"项，
    /// 还没有枚举结果就直接写进编辑框（保持可手输）。调用方负责挡信号。
    void applyPortName(const std::string& name);
    /// 取当前组合框里的纯端口名（优先 itemData，手输时回落 currentText）。
    std::string currentPortName() const;

    Ui::SerialEditor* ui = nullptr;
    bool m_portsLoaded = false;
};

/// 分帧参数子块（四个传输页内嵌的公共选项区会用到它）。
class QTCOMMUNICATIONCTRL_API FrameEditor : public QWidget {
    Q_OBJECT
public:
    /// @brief 构造分帧参数子块。
    /// @param parent 交给 Qt 的父对象，可为 nullptr。
    explicit FrameEditor(QWidget* parent = nullptr);
    ~FrameEditor() override;

    /**
     * @brief 用分帧参数回填界面。
     * @param value 源配置，调用方拥有，函数只读。
     * @note 不触发 edited()。
     */
    void setValue(const comm::FrameConfig& value);

    /**
     * @brief 从界面读回分帧参数。
     * @return 分帧配置（含模式、长度字段字节数、分隔符、帧上限；未校验）。
     */
    comm::FrameConfig value() const;

signals:
    /// @brief 用户改动任一字段后发出。
    void edited();

private:
    /// @brief 按当前分帧模式启用/禁用从属控件（如只有 Delimiter 模式才允许填分隔符）。
    void updateEnabled();

    Ui::FrameEditor* ui = nullptr;
};

/// 自动重连参数子块（四个传输页内嵌的公共选项区会用到它）。
/// UDP 页会把它置灰（无连接语义下没有"断开"事件）。
class QTCOMMUNICATIONCTRL_API ReconnectEditor : public QWidget {
    Q_OBJECT
public:
    /// @brief 构造自动重连参数子块。
    /// @param parent 交给 Qt 的父对象，可为 nullptr。
    explicit ReconnectEditor(QWidget* parent = nullptr);
    ~ReconnectEditor() override;

    /**
     * @brief 用重连参数回填界面。
     * @param value 源配置，调用方拥有，函数只读。
     * @note 不触发 edited()。
     */
    void setValue(const comm::ReconnectConfig& value);

    /**
     * @brief 从界面读回重连参数。
     * @return 重连配置（开关 / 首次间隔 / 退避上限 / 最大次数；未校验）。
     */
    comm::ReconnectConfig value() const;

signals:
    /// @brief 用户改动任一字段后发出。
    void edited();

private:
    Ui::ReconnectEditor* ui = nullptr;
};

/// 入站队列参数子块（上限 + 溢出策略）。
class QTCOMMUNICATIONCTRL_API QueueEditor : public QWidget {
    Q_OBJECT
public:
    /// @brief 构造入站队列参数子块。
    /// @param parent 交给 Qt 的父对象，可为 nullptr。
    explicit QueueEditor(QWidget* parent = nullptr);
    ~QueueEditor() override;

    /**
     * @brief 用队列参数回填界面。
     * @param maxPending 入站队列上限（帧数）。
     * @param overflow   队列满时的溢出策略。
     * @note 不触发 edited()。
     */
    void setValue(std::size_t maxPending, comm::LinkOptions::Overflow overflow);

    /**
     * @brief 从界面读回队列上限。
     * @return 入站队列上限（帧数）；未校验是否 > 0。
     */
    std::size_t maxPending() const;

    /**
     * @brief 从界面读回溢出策略。
     * @return 当前选中的溢出策略（DropOldest / DropNewest / CloseLink）。
     */
    comm::LinkOptions::Overflow overflow() const;

signals:
    /// @brief 用户改动任一字段后发出。
    void edited();

private:
    Ui::QueueEditor* ui = nullptr;
};
