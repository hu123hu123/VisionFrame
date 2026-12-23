#include "ToolPanel.h"
#include "ui_ToolPanel.h"
#include "TerminalPicker.h"

#include "RoiImageViewWidget.h"
#include "ImageViewWidget.h"

#include <QApplication>
#include <QCheckBox>
#include <QColor>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QLabel>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QVBoxLayout>

ToolPanel::ToolPanel(FrameToolBase* tool, QWidget* parent)
    : QWidget(parent)
    , ui(new Ui::ToolPanel)
    , m_tool(tool)
{
    ui->setupUi(this);

    connect(ui->m_runBtn, &QPushButton::clicked, this, [this]() { run(); });
    connect(ui->m_showResult, &QCheckBox::toggled, this, [this](bool) { refreshDisplay(); });

    // 终端页：添加 / 删除 / 重命名
    ui->m_terminalTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    ui->m_terminalTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);

    connect(ui->m_addTermBtn, &QPushButton::clicked, this, [this]() {
        if (!m_host || !m_tool)
            return;

        const QString toolName = QString::fromStdString(m_tool->ToolName());
        const QString pin = TerminalPicker::pick(this, toolName, m_host->allPorts());
        if (pin.isEmpty())
            return;

        m_host->setPortRemoved(pin.toStdString(), false);
        notifyPortsChanged();
    });

    connect(ui->m_delTermBtn, &QPushButton::clicked, this, [this]() {
        if (!m_host || !ui->m_terminalTable)
            return;
        const int row = ui->m_terminalTable->currentRow();
        if (row < 0)
            return;
        auto* item = ui->m_terminalTable->item(row, 0);
        if (!item)
            return;
        const QString pin = item->data(Qt::UserRole).toString();
        m_host->setPortRemoved(pin.toStdString(), true);
        notifyPortsChanged();
    });

    connect(ui->m_renameTermBtn, &QPushButton::clicked, this, [this]() {
        if (!m_host || !ui->m_terminalTable)
            return;
        const int row = ui->m_terminalTable->currentRow();
        if (row < 0)
            return;
        auto* item = ui->m_terminalTable->item(row, 0);
        if (!item)
            return;

        const QString pin = item->data(Qt::UserRole).toString();
        bool ok = false;
        const QString label = QInputDialog::getText(this, QString::fromUtf8("重命名终端"),
            QString::fromUtf8("显示名（终端名 %1 不变）：").arg(pin),
            QLineEdit::Normal, item->text(), &ok);
        if (!ok || label.trimmed().isEmpty())
            return;

        m_host->renamePort(pin.toStdString(), label.trimmed().toStdString());
        refreshTerminalPage();
    });
}

ToolPanel::~ToolPanel()
{
    delete ui;
}

RoiImageViewWidget* ToolPanel::view() const
{
    return ui->m_view;
}

namespace {

// 与蓝图引脚、终端树保持一致的配色
QColor terminalTypeColor(PinType t)
{
    switch (t)
    {
    case PinType::Image:  return QColor(0x4d, 0xb8, 0x4d);
    case PinType::Bool:   return QColor(0xd9, 0x4b, 0x4b);
    case PinType::Int:    return QColor(0x4b, 0xc6, 0xd9);
    case PinType::Double: return QColor(0x4b, 0x7b, 0xd9);
    case PinType::String: return QColor(0xe0, 0xa7, 0x00);
    case PinType::Any:
    default:              return QColor(0x99, 0x99, 0x99);
    }
}

QString pinTypeName(PinType t)
{
    switch (t)
    {
    case PinType::Image:  return QStringLiteral("Image");
    case PinType::Bool:   return QStringLiteral("Bool");
    case PinType::Int:    return QStringLiteral("Int");
    case PinType::Double: return QStringLiteral("Double");
    case PinType::String: return QStringLiteral("String");
    case PinType::Any:
    default:              return QStringLiteral("Any");
    }
}

QString formatTerminalValue(const NodeData& data)
{
    if (const auto* m = std::any_cast<cv::Mat>(&data))
        return m->empty() ? QString::fromUtf8("空图像")
                          : QString::fromUtf8("%1×%2 · %3ch").arg(m->cols).arg(m->rows).arg(m->channels());
    if (const auto* d = std::any_cast<double>(&data))
        return QString::number(*d, 'f', 4);
    if (const auto* i = std::any_cast<int>(&data))
        return QString::number(*i);
    if (const auto* b = std::any_cast<bool>(&data))
        return *b ? QStringLiteral("true") : QStringLiteral("false");
    if (const auto* s = std::any_cast<std::string>(&data))
        return QString::fromStdString(*s);
    return QStringLiteral("—");
}

} // namespace

void ToolPanel::refreshTerminalPage()
{
    if (!ui->m_terminalTable || !m_tool)
        return;

    // 有宿主就以「生效终端」为准（含删减/追加/重命名）；没有宿主只能显示工具声明的
    std::vector<PortInfo> infos;
    if (m_host)
    {
        infos = m_host->ports();
    }
    else
    {
        std::vector<FTerminal> ports;
        m_tool->GetTerminals(ports);
        for (const FTerminal& p : ports)
        {
            PortInfo info;
            info.name = p.name;
            info.label = p.name;
            info.type = static_cast<int>(p.type);
            info.isInput = p.isInput;
            info.optional = p.optional;
            infos.push_back(info);
        }
    }

    ui->m_terminalTable->setRowCount(static_cast<int>(infos.size()));

    for (int row = 0; row < static_cast<int>(infos.size()); ++row)
    {
        const PortInfo& info = infos[row];

        NodeData data;
        bool hasValue = false;
        if (m_host)
            hasValue = info.isInput ? m_host->fetchInput(info.name, &data)
                                    : m_host->fetchOutput(info.name, &data);

        // 第 0 列显示「显示名」，原始终端名挂在 UserRole 里
        auto* nameItem = new QTableWidgetItem(QString::fromStdString(info.label));
        nameItem->setData(Qt::UserRole, QString::fromStdString(info.name));
        // VisionPro 风格全名，如 FormatTool.V2
        const QString fullName = m_tool
                                     ? QStringLiteral("%1.%2").arg(QString::fromStdString(m_tool->ToolName()),
                                                                   QString::fromStdString(info.name))
                                     : QString::fromStdString(info.name);
        nameItem->setToolTip(fullName);
        ui->m_terminalTable->setItem(row, 0, nameItem);

        ui->m_terminalTable->setItem(row, 1, new QTableWidgetItem(info.isInput ? QString::fromUtf8("输入")
                                                                          : QString::fromUtf8("输出")));
        auto* typeItem = new QTableWidgetItem(pinTypeName(static_cast<PinType>(info.type)));
        typeItem->setForeground(terminalTypeColor(static_cast<PinType>(info.type)));
        ui->m_terminalTable->setItem(row, 2, typeItem);

        auto* valueItem = new QTableWidgetItem(!m_host ? QStringLiteral("—")
                                                       : (hasValue ? formatTerminalValue(data)
                                                                   : QString::fromUtf8("（无值）")));
        valueItem->setForeground(hasValue ? QColor(0x1f, 0x7a, 0x3d) : QColor(0x88, 0x88, 0x88));
        ui->m_terminalTable->setItem(row, 3, valueItem);
    }
}

void ToolPanel::setHost(IToolEditorHost* host)
{
    m_host = host;

    if (!m_host)
    {
        ui->m_runBtn->setEnabled(false);
        ui->m_status->setText(QString::fromUtf8("未连接流程"));
        return;
    }

    ui->m_runBtn->setEnabled(true);

    // 上游还没跑过时，给一句明确的下一步提示（VisionMaster 里也是先跑流程再调参）
    if (!m_host->inputsReady())
        ui->m_status->setText(QString::fromUtf8("上游无数据：先运行任务，或点「执行」时会尝试执行上游链路"));
    else
        ui->m_status->setText(QString::fromUtf8("就绪：已取到上游图像"));

    refreshTerminalPage(); // 即使不执行，也要能看到输入终端上已有的数据

    if (autoRunOnAttach())
        run();
}

void ToolPanel::setReadOnly(bool readOnly)
{
    // 只禁参数页：结果页、终端页仍然可以看
    if (m_paramPage)
        m_paramPage->setEnabled(!readOnly);

    if (auto* bar = ui->m_tabs)
        bar->setTabToolTip(ui->m_tabs->indexOf(m_paramPage),
            readOnly ? QString::fromUtf8("流程运行中，参数只读；停止后可改") : QString());
}

void ToolPanel::setParamPage(QWidget* page)
{
    if (!page)
        return;

    // 首次装配时给 Tab 一个名字；重复设置则替换内容
    int idx = -1;
    for (int i = 0; i < ui->m_tabs->count(); ++i)
        if (ui->m_tabs->tabText(i) == QString::fromUtf8("参数"))
            idx = i;

    if (idx < 0)
        idx = ui->m_tabs->insertTab(0, page, QString::fromUtf8("参数"));
    else
    {
        ui->m_tabs->removeTab(idx);
        ui->m_tabs->insertTab(idx, page, QString::fromUtf8("参数"));
    }
    ui->m_tabs->setCurrentIndex(idx);
}

void ToolPanel::setResultPage(QWidget* page)
{
    if (!page)
        return;

    int insertAt = 0;
    for (int i = 0; i < ui->m_tabs->count(); ++i)
    {
        if (ui->m_tabs->tabText(i) == QString::fromUtf8("结果"))
        {
            ui->m_tabs->removeTab(i);
            break;
        }
    }
    // 结果页紧跟参数页，终端页保持在最后
    for (int i = 0; i < ui->m_tabs->count(); ++i)
    {
        if (ui->m_tabs->tabText(i) == QString::fromUtf8("参数"))
        {
            insertAt = i + 1;
            break;
        }
    }
    ui->m_tabs->insertTab(insertAt, page, QString::fromUtf8("结果"));
}

void ToolPanel::setRunEnabled(bool on)
{
    ui->m_runBtn->setEnabled(on && m_host != nullptr);
}

void ToolPanel::setRunText(const QString& text)
{
    ui->m_runBtn->setText(text);
}

void ToolPanel::enableRoiEdit(bool on)
{
    ui->m_view->setRoiEditEnabled(on);
}

void ToolPanel::setShowResultChecked(bool on)
{
    ui->m_showResult->setChecked(on);
}

void ToolPanel::showStatus(const QString& text, bool error)
{
    ui->m_status->setText(text);
    ui->m_status->setStyleSheet(error ? QStringLiteral("color:#c0392b;") : QStringLiteral("color:#666;"));
}

bool ToolPanel::pickDisplayImage(cv::Mat* out) const
{
    if (!out || !m_tool)
        return false;

    std::vector<FTerminal> ports;
    m_tool->GetTerminals(ports);

    // 优先显示图像输出（工具的处理结果）；没有输出图（如保存工具）则回退到输入图
    const auto tryFetch = [&](bool wantInput) -> bool {
        for (const FTerminal& p : ports)
        {
            if (p.type != PinType::Image || p.isInput != wantInput)
                continue;

            NodeData data;
            const bool ok = wantInput ? (m_host && m_host->fetchInput(p.name, &data))
                                      : (m_host && m_host->fetchOutput(p.name, &data));
            if (!ok)
                continue;

            const cv::Mat* m = std::any_cast<cv::Mat>(&data);
            if (m && !m->empty())
            {
                *out = *m;
                return true;
            }
        }
        return false;
    };

    // 裁剪类工具要盯着输入图上的 ROI，而不是输出的裁后小图
    const bool inputFirst = preferInputImage();
    const bool ok = inputFirst ? (tryFetch(true) || tryFetch(false))
                               : (tryFetch(false) || tryFetch(true));
    return ok;
}

void ToolPanel::refreshDisplay()
{
    cv::Mat img;
    if (!pickDisplayImage(&img))
    {
        if (!m_baseImage.empty())
            return; // 拿不到新图就保持上一帧，避免画面闪成空白
        return;
    }

    m_baseImage = img.clone();

    cv::Mat canvas = img.clone();
    if (ui->m_showResult->isChecked())
        drawOverlay(canvas);

    ui->m_view->setImage(matToQImage(canvas));
    onImageShown();
}

void ToolPanel::run()
{
    if (!m_host)
    {
        showStatus(QString::fromUtf8("未连接流程，无法执行"), true);
        return;
    }

    showStatus(QString::fromUtf8("执行中..."));
    beforeRun();
    QApplication::setOverrideCursor(Qt::WaitCursor);

    ToolResult r = m_host->runOnce();
    // 上游没有缓存时，顺手把链路跑通再执行一次（对应 VisionMaster 的「运行到当前模块」）
    if (r == ToolResult::ToolError && !m_host->inputsReady())
    {
        if (m_host->runUpstream() == ToolResult::ToolOk)
            r = m_host->runOnce();
    }

    QApplication::restoreOverrideCursor();

    if (r == ToolResult::ToolOk)
    {
        refreshDisplay();
        refreshResultPage();
        refreshTerminalPage();
        onRunSucceeded();
        showStatus(QString::fromUtf8("执行完成"));
    }
    else
    {
        const QString why = QString::fromStdString(m_host->lastError());
        onRunFailed(why);
        showStatus(why.isEmpty() ? QString::fromUtf8("执行失败") : why, true);
    }
}

void ToolPanel::requestRefresh()
{
    if (!m_host || !m_host->inputsReady())
        return;
    run();
}
