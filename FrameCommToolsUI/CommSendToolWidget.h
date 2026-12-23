#pragma once

#include <QWidget>

#include "ToolEditorFactory.h"

class CommSendTool;

namespace Ui {
class CommSendToolWidget;
}

// 通信发送参数面板。
//
// 界面在 CommSendToolWidget.ui（Qt Designer），本类只负责绑定与逻辑。
// 通道来自「通信设置」弹窗配置的全局通道表（按 id 引用，显示名称）。
// 面板自带「发送一次」用于调链路：不接上游也能验证报文是否真的发出去了。
class CommSendToolWidget : public QWidget, public IFrameToolEditor
{
    Q_OBJECT
public:
    explicit CommSendToolWidget(CommSendTool* tool = nullptr, QWidget* parent = nullptr);
    ~CommSendToolWidget() override;

    QWidget* widget() override { return this; }
    void setReadOnly(bool readOnly) override;

private:
    void reloadChannels();
    void applyToTool();
    void sendOnce();
    void updateChannelHint();

    Ui::CommSendToolWidget* ui{ nullptr };
    CommSendTool*           m_tool{ nullptr };
    bool                    m_updating{ false };
};
