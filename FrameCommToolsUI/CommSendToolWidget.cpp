#include "CommSendToolWidget.h"
#include "ui_CommSendToolWidget.h"

#include "CommManager.h"
#include "CommSendTool.h"
#include "FrameToolPlugin.h"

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

QByteArray encodePayload(const QString& text, bool hex)
{
    if (!hex)
        return text.toUtf8();

    QByteArray raw = text.simplified().toUtf8();
    raw.replace(" ", "");
    if (raw.startsWith("0x") || raw.startsWith("0X"))
        raw.remove(0, 2);
    return QByteArray::fromHex(raw);
}

} // namespace

CommSendToolWidget::CommSendToolWidget(CommSendTool* tool, QWidget* parent)
    : QWidget(parent)
    , ui(new Ui::CommSendToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    ui->formLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);

    connect(ui->m_refreshBtn, &QPushButton::clicked, this, [this]() { reloadChannels(); });
    connect(ui->m_sendBtn, &QPushButton::clicked, this, [this]() { sendOnce(); });
    connect(ui->m_channel, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
        [this](int) { applyToTool(); });

    reloadChannels();

    if (m_tool)
    {
        ui->m_payload->setPlainText(fromUtf8(m_tool->payload()));
        ui->m_hex->setChecked(m_tool->hexPayload());
        ui->m_sync->setChecked(m_tool->syncSend());
        ui->m_timeout->setValue(m_tool->timeoutMs());
        ui->m_timeout->setEnabled(m_tool->syncSend());

        connect(ui->m_payload, &QPlainTextEdit::textChanged, this, [this]() { applyToTool(); });
        connect(ui->m_hex, &QCheckBox::toggled, this, [this]() { applyToTool(); });
        connect(ui->m_sync, &QCheckBox::toggled, this, [this](bool on) {
            ui->m_timeout->setEnabled(on);
            applyToTool();
        });
        connect(ui->m_timeout, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this](int) { applyToTool(); });
    }
}

CommSendToolWidget::~CommSendToolWidget()
{
    delete ui;
}

void CommSendToolWidget::reloadChannels()
{
    if (m_updating)
        return;
    m_updating = true;

    const QString keep = m_tool ? fromUtf8(m_tool->channelId()) : QString();
    ui->m_channel->clear();
    ui->m_channel->addItem(QString::fromUtf8("（未选择）"), QString());

    const QVector<CommChannelInfo> list = CommManager::instance().channels();
    for (const CommChannelInfo& ch : list)
    {
        const QString label = QString::fromUtf8("%1  ·  %2").arg(ch.name, ch.typeId);
        ui->m_channel->addItem(label, ch.id);
    }

    int idx = ui->m_channel->findData(keep);
    if (idx < 0 && !keep.isEmpty())
    {
        // 工程里引用的通道被删了：显式提示，别默默发到第一个通道
        ui->m_channel->addItem(QString::fromUtf8("（已失效：%1）").arg(keep), keep);
        idx = ui->m_channel->count() - 1;
    }
    ui->m_channel->setCurrentIndex(idx < 0 ? 0 : idx);

    m_updating = false;
    updateChannelHint();
}

void CommSendToolWidget::updateChannelHint()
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

void CommSendToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setChannelId(ui->m_channel->currentData().toString().toStdString());
    m_tool->setPayload(ui->m_payload->toPlainText().toStdString());
    m_tool->setHexPayload(ui->m_hex->isChecked());
    m_tool->setSyncSend(ui->m_sync->isChecked());
    m_tool->setTimeoutMs(ui->m_timeout->value());

    updateChannelHint();
}

void CommSendToolWidget::sendOnce()
{
    const QString id = ui->m_channel->currentData().toString();
    if (id.isEmpty())
    {
        ui->m_result->setText(QString::fromUtf8("先选一个通道"));
        return;
    }

    const QByteArray payload = encodePayload(ui->m_payload->toPlainText(), ui->m_hex->isChecked());
    if (payload.isEmpty())
    {
        ui->m_result->setText(QString::fromUtf8("发送内容为空"));
        return;
    }

    QString error;
    const bool ok = ui->m_sync->isChecked()
        ? CommManager::instance().sendSync(id, payload, ui->m_timeout->value(), &error)
        : CommManager::instance().send(id, payload, &error);

    ui->m_result->setText(ok
        ? QString::fromUtf8("已发送 %1 字节：%2")
              .arg(payload.size())
              .arg(QString::fromLatin1(payload.left(32).toHex(' ')))
        : QString::fromUtf8("发送失败：%1").arg(error));
}

void CommSendToolWidget::setReadOnly(bool readOnly)
{
    setEnabled(!readOnly);
}
