#pragma once

#include <QWidget>

#include "ToolEditorFactory.h"

class CommReceiveTool;

namespace Ui {
class CommReceiveToolWidget;
}

// 通信接收参数面板。
//
// 界面在 CommReceiveToolWidget.ui（Qt Designer），本类只负责绑定与逻辑。
// 「接收一次」用于调链路：点一下就从通道队列取一帧（按下面的等待设置），
// 不跑流程也能确认对端报文能不能进来。
class CommReceiveToolWidget : public QWidget, public IFrameToolEditor
{
    Q_OBJECT
public:
    explicit CommReceiveToolWidget(CommReceiveTool* tool = nullptr, QWidget* parent = nullptr);
    ~CommReceiveToolWidget() override;

    QWidget* widget() override { return this; }
    void setReadOnly(bool readOnly) override;

private:
    void reloadChannels();
    void applyToTool();
    void receiveOnce();
    void updateChannelHint();

    Ui::CommReceiveToolWidget* ui{ nullptr };
    CommReceiveTool*           m_tool{ nullptr };
    bool                       m_updating{ false };
};
