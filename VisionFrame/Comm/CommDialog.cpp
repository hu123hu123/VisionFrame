#include "CommDialog.h"
#include "ui_CommDialog.h"

#include "CommManager.h"

#include <QTCommunication/CommLink.h>
#include <QTCommunicationCtrl/LinkEditorFactory.h>

#include <QBrush>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>

namespace {

QString fromUtf8(const std::string& s)
{
    return QString::fromUtf8(s.data(), int(s.size()));
}

QString stateText(int state)
{
    switch (state)
    {
    case 1:  return QString::fromUtf8("连接中…");
    case 2:  return QString::fromUtf8("已连接");
    case 3:  return QString::fromUtf8("断开中…");
    case 0:
    default: return QString::fromUtf8("未连接");
    }
}

// 报文预览：可打印就显示文本，否则给十六进制
QString payloadPreview(const QByteArray& data)
{
    bool printable = !data.isEmpty();
    for (char c : data)
    {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 && c != '\r' && c != '\n' && c != '\t')
        {
            printable = false;
            break;
        }
    }
    const QString text = printable
        ? QString::fromUtf8(data.constData(), data.size()).simplified()
        : QString::fromLatin1(data.toHex(' '));
    return text.size() > 120 ? text.left(120) + QStringLiteral("…") : text;
}

QByteArray encodeHex(const QString& text)
{
    QByteArray raw = text.simplified().toUtf8();
    raw.replace(" ", "");
    if (raw.startsWith("0x") || raw.startsWith("0X"))
        raw.remove(0, 2);
    return QByteArray::fromHex(raw);
}

} // namespace

CommDialog::CommDialog(QWidget* parent)
    : QDialog(parent)
    , ui(new Ui::CommDialog)
{
    ui->setupUi(this);

    setModal(false);
    setWindowFlags(windowFlags() | Qt::WindowMaximizeButtonHint);

    // 上半（通道 + 参数）/ 下半（报文监视）按 3:2 分
    ui->m_splitter->setStretchFactor(0, 3);
    ui->m_splitter->setStretchFactor(1, 2);

    // 报文表列宽：时间/方向/通道/字节固定，内容列吃剩余宽度（.ui 里已设 StretchLastSection）
    QHeaderView* header = ui->m_monitor->horizontalHeader();
    header->resizeSection(0, 96);
    header->resizeSection(1, 48);
    header->resizeSection(2, 130);
    header->resizeSection(3, 56);

    populateTypes();

    auto& mgr = CommManager::instance();
    connect(&mgr, &CommManager::channelStateChanged, this, [this](const QString& id, int) {
        if (id == m_currentId)
            refreshState();
    });
    connect(&mgr, &CommManager::channelsChanged, this, [this]() {
        // 只刷新条目，不动正在编辑的参数页
        const QString keep = m_currentId;
        m_syncing = true;
        const QVector<CommChannelInfo> list = CommManager::instance().channels();
        ui->m_list->clear();
        for (const CommChannelInfo& ch : list)
        {
            auto* item = new QListWidgetItem(
                QString::fromUtf8("%1  ·  %2").arg(ch.name, typeLabel(ch.typeId)), ui->m_list);
            item->setData(Qt::UserRole, ch.id);
        }
        for (int i = 0; i < ui->m_list->count(); ++i)
        {
            if (ui->m_list->item(i)->data(Qt::UserRole).toString() == keep)
            {
                ui->m_list->setCurrentRow(i);
                break;
            }
        }
        m_syncing = false;
        updateListRow();
    });
    connect(&mgr, &CommManager::frameReceived, this,
        [this](const QString& id, const QByteArray& payload, const QString&) {
            appendMonitorRow(QString::fromUtf8("收"), id, payload);
        });
    connect(&mgr, &CommManager::frameSent, this,
        [this](const QString& id, const QByteArray& payload, bool ok) {
            if (ok)
            {
                appendMonitorRow(QString::fromUtf8("发"), id, payload);
            }
            else
            {
                const CommChannelInfo info = CommManager::instance().channelInfo(id);
                ui->m_errorLabel->setText(QString::fromUtf8("发送失败：%1").arg(info.lastError));
            }
        });

    connect(ui->m_addBtn, &QPushButton::clicked, this, [this]() { addChannel(); });
    connect(ui->m_delBtn, &QPushButton::clicked, this, [this]() { removeChannel(); });
    connect(ui->m_list, &QListWidget::currentRowChanged, this, [this](int row) {
        if (m_syncing || row < 0)
            return;
        const QString id = ui->m_list->item(row)->data(Qt::UserRole).toString();
        selectChannel(id);
    });

    connect(ui->m_applyBtn, &QPushButton::clicked, this, [this]() { applyConfig(false); });
    connect(ui->m_toggleBtn, &QPushButton::clicked, this, [this]() { toggleConnection(); });
    connect(ui->m_nameEdit, &QLineEdit::textChanged, this, [this]() {
        if (!m_syncing)
            updateListRow();
    });
    connect(ui->m_typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        if (m_syncing || m_currentId.isEmpty())
            return;
        // 类型换了就是另一套参数页：用新类型的默认值重建
        rebuildEditor(ui->m_typeCombo->currentData().toString(), QByteArray());
        updateListRow();   // 列表后缀立刻跟上，别等「应用」
    });

    connect(ui->m_sendBtn, &QPushButton::clicked, this, [this]() { sendManual(); });
    connect(ui->m_sendEdit, &QLineEdit::returnPressed, this, [this]() { sendManual(); });
    connect(ui->m_clearBtn, &QPushButton::clicked, this, [this]() { ui->m_monitor->setRowCount(0); });

    connect(ui->m_connectAllBtn, &QPushButton::clicked, this, [this]() {
        for (const QString& id : CommManager::instance().channelIds())
        {
            QString err;
            if (!CommManager::instance().openChannel(id, &err))
                ui->m_errorLabel->setText(QString::fromUtf8("%1：%2")
                    .arg(CommManager::instance().channelInfo(id).name, err));
        }
        refreshState();
    });
    connect(ui->m_disconnectAllBtn, &QPushButton::clicked, this, [this]() {
        CommManager::instance().closeAll();
        refreshState();
    });
    connect(ui->m_closeBtn, &QPushButton::clicked, this, &QDialog::close);

    m_timer = new QTimer(this);
    m_timer->setInterval(400);
    connect(m_timer, &QTimer::timeout, this, [this]() {
        refreshState();
        updateListRow();
    });
    m_timer->start();
}

CommDialog::~CommDialog()
{
    delete ui;
}

void CommDialog::populateTypes()
{
    ui->m_typeCombo->clear();
    for (const comm::LinkTypeInfo& t : comm::LinkFactory::availableTypes())
        ui->m_typeCombo->addItem(fromUtf8(t.displayName), fromUtf8(t.id));
}

void CommDialog::reload(const QString& selectId)
{
    const QVector<CommChannelInfo> list = CommManager::instance().channels();

    m_syncing = true;
    ui->m_list->clear();
    for (const CommChannelInfo& ch : list)
    {
        auto* item = new QListWidgetItem(
            QString::fromUtf8("%1  ·  %2").arg(ch.name, typeLabel(ch.typeId)), ui->m_list);
        item->setData(Qt::UserRole, ch.id);
    }
    m_syncing = false;

    QString target = selectId;
    if (target.isEmpty())
        target = m_currentId;
    if (target.isEmpty() && !list.isEmpty())
        target = list.first().id;

    if (target.isEmpty())
    {
        selectChannel(QString());
        updateListRow();
        return;
    }
    for (int i = 0; i < ui->m_list->count(); ++i)
    {
        if (ui->m_list->item(i)->data(Qt::UserRole).toString() == target)
        {
            ui->m_list->setCurrentRow(i);   // 触发 selectChannel
            return;
        }
    }
    selectChannel(QString());
}

void CommDialog::selectChannel(const QString& id)
{
    m_currentId = id;
    const CommChannelInfo info = CommManager::instance().channelInfo(id);
    const bool exists = !info.id.isEmpty();

    m_syncing = true;
    if (!exists)
    {
        ui->m_nameEdit->clear();
        ui->m_autoOpen->setChecked(false);
        rebuildEditor(QString(), QByteArray());
        ui->m_errorLabel->clear();
    }
    else
    {
        ui->m_nameEdit->setText(info.name);
        int idx = ui->m_typeCombo->findData(info.typeId);
        if (idx < 0 && !info.typeId.isEmpty())
        {
            // 工程里的链路类型本机没注册：原样保留在框里，别被静默换成别的类型
            ui->m_typeCombo->addItem(info.typeId, info.typeId);
            idx = ui->m_typeCombo->count() - 1;
        }
        if (idx >= 0)
            ui->m_typeCombo->setCurrentIndex(idx);
        ui->m_autoOpen->setChecked(info.autoOpen);
        rebuildEditor(info.typeId, info.paramsText);
        ui->m_errorLabel->clear();
    }
    m_syncing = false;

    const bool enabled = exists;
    ui->m_nameEdit->setEnabled(enabled);
    ui->m_typeCombo->setEnabled(enabled);
    ui->m_autoOpen->setEnabled(enabled);
    ui->m_applyBtn->setEnabled(enabled);
    ui->m_toggleBtn->setEnabled(enabled);
    ui->m_sendBtn->setEnabled(enabled);
    ui->m_sendEdit->setEnabled(enabled);

    refreshState();
    updateListRow();
}

void CommDialog::rebuildEditor(const QString& typeId, const QByteArray& params)
{
    m_editor = nullptr;   // 旧页面随子控件一起销毁，接口指针立即失效

    const QList<QWidget*> children =
        ui->m_editorHolder->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly);
    for (QWidget* w : children)
        w->deleteLater();

    if (typeId.isEmpty())
        return;

    if (!LinkEditorFactory::has(typeId))
    {
        auto* label = new QLabel(QString::fromUtf8("该链路类型没有参数页面（%1）").arg(typeId),
                                 ui->m_editorHolder);
        label->setWordWrap(true);
        ui->m_editorHolder->layout()->addWidget(label);
        return;
    }

    m_editor = LinkEditorFactory::create(typeId, ui->m_editorHolder);
    if (!m_editor)
        return;

    comm::LinkParams parsed;
    std::string parseError;
    comm::LinkParams::fromText(std::string(params.constData(), std::size_t(params.size())),
                               parsed, parseError);
    m_editor->setParams(parsed);

    if (QWidget* w = m_editor->widget())
        ui->m_editorHolder->layout()->addWidget(w);
}

QByteArray CommDialog::editorParams() const
{
    if (!m_editor)
        return QByteArray();
    return QByteArray::fromStdString(m_editor->params().toText());
}

void CommDialog::applyConfig(bool quiet)
{
    if (m_currentId.isEmpty())
        return;

    const QString typeId = ui->m_typeCombo->currentData().toString();
    QString error;
    if (!CommManager::instance().updateChannel(m_currentId, ui->m_nameEdit->text(), typeId,
                                               editorParams(), ui->m_autoOpen->isChecked(), &error))
    {
        ui->m_errorLabel->setText(error);
        return;
    }

    if (!quiet)
        ui->m_errorLabel->clear();
    updateListRow();
    refreshState();
}

void CommDialog::toggleConnection()
{
    if (m_currentId.isEmpty())
        return;

    if (CommManager::instance().channelInfo(m_currentId).open)
    {
        CommManager::instance().closeChannel(m_currentId);
    }
    else
    {
        applyConfig(true);   // 先落配置再连接，避免用旧参数打开
        QString error;
        if (!CommManager::instance().openChannel(m_currentId, &error))
            ui->m_errorLabel->setText(error);
        else
            ui->m_errorLabel->clear();
    }
    refreshState();
    updateListRow();
}

void CommDialog::addChannel()
{
    const QString typeId = ui->m_typeCombo->currentData().toString();
    if (typeId.isEmpty())
        return;

    const QString name = QString::fromUtf8("通道%1").arg(ui->m_list->count() + 1);
    QString error;
    const QString id = CommManager::instance().addChannel(name, typeId, QByteArray(), &error);
    if (id.isEmpty())
    {
        ui->m_errorLabel->setText(error);
        return;
    }
    // channelsChanged 已刷新列表，这里补一次选中
    for (int i = 0; i < ui->m_list->count(); ++i)
    {
        if (ui->m_list->item(i)->data(Qt::UserRole).toString() == id)
        {
            ui->m_list->setCurrentRow(i);
            break;
        }
    }
}

void CommDialog::removeChannel()
{
    if (m_currentId.isEmpty())
        return;

    const CommChannelInfo info = CommManager::instance().channelInfo(m_currentId);
    if (QMessageBox::question(this, QString::fromUtf8("删除通道"),
            QString::fromUtf8("确定删除通道「%1」吗？引用它的收发工具会失效。").arg(info.name))
        != QMessageBox::Yes)
        return;

    CommManager::instance().removeChannel(m_currentId);
    m_currentId.clear();
    reload();
}

QString CommDialog::typeLabel(const QString& typeId) const
{
    if (typeId.isEmpty())
        return QString::fromUtf8("未配置");
    const int idx = ui->m_typeCombo->findData(typeId);
    return idx >= 0 ? ui->m_typeCombo->itemText(idx) : typeId;
}

void CommDialog::updateListRow()
{
    if (m_currentId.isEmpty())
        return;

    for (int i = 0; i < ui->m_list->count(); ++i)
    {
        QListWidgetItem* item = ui->m_list->item(i);
        if (item->data(Qt::UserRole).toString() != m_currentId)
            continue;

        const CommChannelInfo info = CommManager::instance().channelInfo(m_currentId);

        // 名称/类型取"控件当前值"而不是已保存值：改了还没点应用时，列表也得跟着变，
        // 否则列表写着 tcp-client、右边却选了 TCP 服务端，两边对不上。
        QString name = ui->m_nameEdit->text().trimmed();
        if (name.isEmpty())
            name = info.name;
        const QString typeId = ui->m_typeCombo->currentData().toString();
        const bool dirty = !info.id.isEmpty()
            && (name != info.name || typeId != info.typeId);

        item->setText(QString::fromUtf8("%1%2  ·  %3%4")
                          .arg(info.open ? QString::fromUtf8("● ") : QString::fromUtf8("○ "))
                          .arg(name, typeLabel(typeId))
                          .arg(dirty ? QStringLiteral("*") : QString()));
        item->setToolTip(dirty ? QString::fromUtf8("有未应用的修改，点「应用」生效") : info.lastError);
        item->setForeground(info.open ? QBrush(QColor(0x2e, 0x7d, 0x32)) : QBrush(QColor(0x55, 0x55, 0x55)));
        break;
    }
}

void CommDialog::refreshState()
{
    if (m_currentId.isEmpty())
    {
        ui->m_toggleBtn->setText(QString::fromUtf8("连接"));
        ui->m_stateLabel->setText(QString::fromUtf8("未选择通道"));
        ui->m_stateLabel->setStyleSheet(QString());
        ui->m_statsLabel->setText(QString());
        return;
    }

    const CommChannelInfo info = CommManager::instance().channelInfo(m_currentId);
    if (info.id.isEmpty())
    {
        ui->m_toggleBtn->setText(QString::fromUtf8("连接"));
        ui->m_stateLabel->setText(QString::fromUtf8("通道不存在"));
        ui->m_statsLabel->setText(QString());
        return;
    }

    ui->m_toggleBtn->setText(info.open ? QString::fromUtf8("断开") : QString::fromUtf8("连接"));
    ui->m_toggleBtn->setEnabled(true);
    ui->m_applyBtn->setEnabled(!info.open);

    // 连接期间锁参数：链路在跑，改参数没有意义
    ui->m_nameEdit->setEnabled(!info.open);
    ui->m_typeCombo->setEnabled(!info.open);
    ui->m_autoOpen->setEnabled(!info.open);
    if (m_editor)
        m_editor->setEditable(!info.open);

    ui->m_stateLabel->setText(stateText(info.state));
    ui->m_stateLabel->setStyleSheet(info.open
        ? QStringLiteral("color:#2e7d32; font-weight:bold;")
        : QStringLiteral("color:#8a8a8a;"));

    ui->m_statsLabel->setText(QString::fromUtf8("收 %1 帧 / %2 字节 · 发 %3 帧 / %4 字节 · 丢弃 %5")
                              .arg(info.rxFrames)
                              .arg(info.rxBytes)
                              .arg(info.txFrames)
                              .arg(info.txBytes)
                              .arg(info.dropped));

    if (!info.open && !info.lastError.isEmpty())
        ui->m_errorLabel->setText(info.lastError);
}

void CommDialog::appendMonitorRow(const QString& direction, const QString& channelId,
                                  const QByteArray& payload)
{
    if (!ui->m_monitor)
        return;

    const int kMaxRows = 500;
    if (ui->m_monitor->rowCount() >= kMaxRows)
        ui->m_monitor->removeRow(0);

    const CommChannelInfo info = CommManager::instance().channelInfo(channelId);
    const int row = ui->m_monitor->rowCount();
    ui->m_monitor->insertRow(row);

    auto setItem = [this, row](int col, const QString& text) {
        auto* item = new QTableWidgetItem(text);
        ui->m_monitor->setItem(row, col, item);
    };

    setItem(0, QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")));
    setItem(1, direction);
    setItem(2, info.name.isEmpty() ? channelId : info.name);
    setItem(3, QString::number(payload.size()));
    setItem(4, payloadPreview(payload));

    if (direction == QString::fromUtf8("收"))
        ui->m_monitor->item(row, 1)->setForeground(QBrush(QColor(0x1b, 0x5e, 0x20)));
    else
        ui->m_monitor->item(row, 1)->setForeground(QBrush(QColor(0x15, 0x65, 0xc0)));

    ui->m_monitor->scrollToBottom();
}

void CommDialog::sendManual()
{
    if (m_currentId.isEmpty())
    {
        ui->m_errorLabel->setText(QString::fromUtf8("先选一个通道"));
        return;
    }

    const QByteArray payload = ui->m_hexSend->isChecked()
        ? encodeHex(ui->m_sendEdit->text())
        : ui->m_sendEdit->text().toUtf8();
    if (payload.isEmpty())
    {
        ui->m_errorLabel->setText(QString::fromUtf8("发送内容为空"));
        return;
    }

    QString error;
    if (!CommManager::instance().send(m_currentId, payload, &error))
        ui->m_errorLabel->setText(error);
    else
        ui->m_errorLabel->clear();
}

QString CommDialog::currentId() const
{
    return m_currentId;
}
