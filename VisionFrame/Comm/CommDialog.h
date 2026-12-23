#pragma once

#include <QByteArray>
#include <QDialog>
#include <QString>

class QTimer;
class ILinkEditor;

namespace Ui {
class CommDialog;
}

// =============================================================================
// 通信设置与测试（弹窗）
//
// 这是「全局通信设置」的唯一编辑入口，也是收发链路的调试台：
//   - 左：通道表（一个通道 = 一条链路；TCP 客户端 / TCP 服务端 / UDP / 串口…）
//   - 右：该通道的类型与参数页（参数页由 QTCommunicationCtrl 按 typeId 提供）
//   - 下：报文监视（收发都记）+ 手动发送，不跑流程也能把链路调通
//
// 界面布局在 CommDialog.ui（Qt Designer），本类只负责逻辑与信号绑定。
//
// 通道表存在 FrameComm.dll 里（进程唯一），随工程 .vfproj 保存；
// 流程里的「通信发送 / 通信接收」工具按 id 引用同一份通道表。
// =============================================================================
class CommDialog : public QDialog
{
    Q_OBJECT
public:
    explicit CommDialog(QWidget* parent = nullptr);
    ~CommDialog() override;

    // 打开时刷新一次通道表并选中上次用的通道
    void reload(const QString& selectId = QString());

private:
    void populateTypes();
    void selectChannel(const QString& id);
    void rebuildEditor(const QString& typeId, const QByteArray& params);
    void applyConfig(bool quiet);
    void toggleConnection();
    void addChannel();
    void removeChannel();
    void refreshState();
    void appendMonitorRow(const QString& direction, const QString& channelId,
                          const QByteArray& payload);
    void sendManual();
    void updateListRow();

    QString  currentId() const;
    QByteArray editorParams() const;
    // typeId → 下拉框里的中文显示名（列表后缀与"类型"下拉框保持一致）
    QString  typeLabel(const QString& typeId) const;

private:
    Ui::CommDialog* ui{ nullptr };
    ILinkEditor*    m_editor{ nullptr };
    QTimer*         m_timer{ nullptr };
    QString         m_currentId;
    bool            m_syncing{ false };
};
