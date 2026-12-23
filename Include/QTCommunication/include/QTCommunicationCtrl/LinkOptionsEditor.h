#pragma once

#include <QGroupBox>

#include "QTCommunication/CommLink.h"

#ifndef QTCOMMUNICATIONCTRL_API
#  if defined(QTCOMMUNICATIONCTRL_LIBRARY)
#    define QTCOMMUNICATIONCTRL_API Q_DECL_EXPORT
#  else
#    define QTCOMMUNICATIONCTRL_API Q_DECL_IMPORT
#  endif
#endif

namespace Ui {
class LinkOptionsEditor;
}

/**
 * @brief 公共选项区：业务别名 + 分帧 + 自动重连 + 入站队列。
 *
 * 分型配置模型下每种传输的 config 都内嵌一份 `comm::LinkOptions`，所以这四个
 * 区块对四种传输都成立。把它们做成**一个可复用控件**、由每个传输页各内嵌一个
 * 实例（而不是四份复制粘贴的代码），同一时刻 4 个实例里 3 个是隐藏的，
 * 开销可忽略，换来"每页自洽"。
 *
 * 值语义：`value()` 永远吐出完整的一份 `LinkOptions`，即使整块被
 * `setOptionsVisible(false)` 隐藏也一样（隐藏是安全的，控件仍然持有值）。
 */
class QTCOMMUNICATIONCTRL_API LinkOptionsEditor : public QGroupBox {
    Q_OBJECT
public:
    /// @brief 构造公共选项区（名称 / 分帧 / 重连 / 队列四块）。
    /// @param parent 交给 Qt 的父对象，可为 nullptr。
    explicit LinkOptionsEditor(QWidget* parent = nullptr);
    ~LinkOptionsEditor() override;

    /**
     * @brief 把整份公共选项刷进控件。
     *
     * @param value 源选项，调用方拥有，函数只读。
     * @note 不发出 edited()（内部挡信号），因此不会与用户改动混淆。
     */
    void setValue(const comm::LinkOptions& value);

    /**
     * @brief 从控件读回整份公共选项。
     *
     * @return 完整的一份 LinkOptions（名称 / 分帧 / 重连 / 队列）；即使整块被
     *         setOptionsVisible(false) 隐藏，返回的也是当前值而不是默认值。未校验。
     */
    comm::LinkOptions value() const;

    /**
     * @brief 切换只读模式。
     * @param editable true = 可编辑；false = 全部子控件置灰（值仍可读取）。
     */
    void setEditable(bool editable);

    /**
     * @brief 当前是否可编辑。
     * @retval true  可编辑。
     * @retval false 只读。
     */
    bool isEditable() const;

    /**
     * @brief 整块是否露出。
     *
     * 隐藏只是 `setVisible(false)`：**值照常往返**，setValue/value 都不受影响。
     *
     * @param visible true = 显示（默认）；false = 隐藏但保留数据。
     */
    void setOptionsVisible(bool visible);

    /**
     * @brief 声明"分帧对本传输不生效"（UDP 一个报文即一帧）。
     *
     * 只置灰 FrameEditor 并给出提示，**不删控件**——删了会让 value() 只能吐默认值。
     *
     * @param hint 非空 → 置灰并显示该提示文本；空 → 恢复可用并隐藏提示。
     */
    void setFrameInactive(const QString& hint);

    /**
     * @brief 声明"自动重连对本传输不适用"（UDP 无连接语义，不存在断开事件）。
     *
     * 只置灰 ReconnectEditor 并用工具提示说明，不删控件（与 setFrameInactive 同理，
     * 保证 value() 仍能吐出原值）。
     *
     * @param hint 非空 → 置灰并显示该说明；空 → 恢复可用。
     */
    void setReconnectInactive(const QString& hint);

signals:
    /// @brief 任意一项被用户改动后发出（setValue 触发的程序赋值不发）。
    void edited();

private:
    void emitChanged();

    Ui::LinkOptionsEditor* ui = nullptr;
    bool m_editable = true;
    bool m_frameInactive = false;
    bool m_reconnectInactive = false;
    bool m_loading = false;
};
