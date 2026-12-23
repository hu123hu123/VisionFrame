#include "CommReceiveToolWidget.h"
#include "ui_CommReceiveToolWidget.h"

#include "CommManager.h"
#include "CommReceiveTool.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>

namespace {

QString fromUtf8(const std::string& s)
{
    return QString::fromUtf8(s.data(), int(s.size()));
}

} // namespace

CommReceiveToolWidget::CommReceiveToolWidget(CommReceiveTool* tool, QWidget* parent)
    : QWidget(parent)
    , ui(new Ui::CommReceiveToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    ui->formLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);

    connect(ui->m_refreshBtn, &QPushButton::clicked, this, [this]() { reloadChannels(); });
    connect(ui->m_recvBtn, &QPushButton::clicked, this, [this]() { receiveOnce(); });
    connect(ui->m_channel, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
        [this](int) { applyToTool(); });

    reloadChannels();

    if (m_tool)
    {
        const int timeout = m_tool->timeoutMs();
        ui->m_waitAlways->setChecked(timeout < 0);
        ui->m_timeout->setValue(timeout < 0 ? 0 : timeout);
        ui->m_timeout->setEnabled(timeout >= 0);

        connect(ui->m_timeout, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this](int) { applyToTool(); });
        connect(ui->m_waitAlways, &QCheckBox::toggled, this, [this](bool on) {
            ui->m_timeout->setEnabled(!on);
            applyToTool();
        });
    }
}

CommReceiveToolWidget::~CommReceiveToolWidget()
{
    delete ui;
}

void CommReceiveToolWidget::reloadChannels()
{
    if (m_updating)
        return;
    m_updating = true;

    const QString keep = m_tool ? fromUtf8(m_tool->channelId()) : QString();
    ui->m_channel->clear();
    ui->m_channel->addItem(QString::fromUtf8("（未选择）"), QString());

    const QVector<CommChannelInfo> list = CommManager::instance().channels();
    for (const CommChannelInfo& ch : list)
        ui->m_channel->addItem(QString::fromUtf8("%1  ·  %2").arg(ch.name, ch.typeId), ch.id);

    int idx = ui->m_channel->findData(keep);
    if (idx < 0 && !keep.isEmpty())
    {
        ui->m_channel->addItem(QString::fromUtf8("（已失效：%1）").arg(keep), keep);
        idx = ui->m_channel->count() - 1;
    }
    ui->m_channel->setCurrentIndex(idx < 0 ? 0 : idx);

    m_updating = false;
    updateChannelHint();
}

void CommReceiveToolWidget::updateChannelHint()
{
    const QString id = ui->m_channel->currentData().toString();
    if (id.isEmpty())
    {
        ui->m_hint->setText(QString::fromUtf8("还没选通道：流程执行时会直接报错。"));
        return;
    }

    const CommChannelInfo info = CommManager::instance().channelInfo(id);
    if (info.id.isEmpty())
    {
        ui->m_hint->setText(QString::fromUtf8("所选通道已不存在，请在「通信」窗口重新配置。"));
        return;
    }
    if (!info.open)
    {
        ui->m_hint->setText(QString::fromUtf8("通道「%1」当前未连接：可在「通信」窗口点连接，"
                                              "或勾选自动连接。").arg(info.name));
        return;
    }
    ui->m_hint->clear();
}

void CommReceiveToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setChannelId(ui->m_channel->currentData().toString().toStdString());
    m_tool->setTimeoutMs(ui->m_waitAlways->isChecked() ? -1 : ui->m_timeout->value());
    updateChannelHint();
}

void CommReceiveToolWidget::receiveOnce()
{
    const QString id = ui->m_channel->currentData().toString();
    if (id.isEmpty())
    {
        ui->m_result->setText(QString::fromUtf8("先选一个通道"));
        return;
    }

    const int timeout = ui->m_waitAlways->isChecked() ? -1 : ui->m_timeout->value();
    QByteArray data;
    QString from;
    QString error;
    const CommReceiveStatus st = CommManager::instance().receive(id, &data, timeout, &from, &error);

    switch (st)
    {
    case CommReceiveStatus::Ok:
        ui->m_output->setPlainText(QString::fromUtf8(data.constData(), data.size()));
        ui->m_result->setText(QString::fromUtf8("收到 %1 字节%2")
                                  .arg(data.size())
                                  .arg(from.isEmpty() ? QString()
                                                      : QString::fromUtf8("，来自 %1").arg(from)));
        break;
    case CommReceiveStatus::Timeout:
        ui->m_result->setText(QString::fromUtf8("没有数据（超时）"));
        break;
    default:
        ui->m_result->setText(QString::fromUtf8("接收失败：%1").arg(error));
        break;
    }
}

void CommReceiveToolWidget::setReadOnly(bool readOnly)
{
    setEnabled(!readOnly);
}
