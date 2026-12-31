#include "ToolPanel.h"
#include "Plane3D.h"
#include "ui_ToolPanel.h"
#include "TerminalPicker.h"

#include "RoiImageViewWidget.h"
#include "ShapeViewWidget.h"
#include "Frame2DGraphic.h"
#include "PointCloud.h"
#include "ImageViewWidget.h"
#include "VisionProSkin.h"
#include "RecordStore.h"   // 记录库（批次 D：显示取值与主显示同源）

#include <QApplication>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QTabBar>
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

    // VisionPro 风格：顶部页签（终端固定一个；参数/结果页由子类装配时插入）+
    // 底部说明条（随参数控件悬停/聚焦切换）
    ui->m_tabBar->addTab(QString::fromUtf8("终端"));
    ui->m_pages->setCurrentIndex(0);
    connect(ui->m_tabBar, &QTabBar::currentChanged, ui->m_pages, &QStackedWidget::setCurrentIndex);
    vfskin::install(this, ui->m_help,
        QString::fromUtf8("就绪：将鼠标移到参数上查看说明；按 F5 或点「运行」执行工具"));

    // 左右结构：左参数/终端窄栏，右图像显示窗口（占剩余宽度）
    ui->m_bodyLayout->setStretchFactor(ui->m_paramPanel, 0);
    ui->m_bodyLayout->setStretchFactor(ui->m_view, 1);
    ui->paramLayout->setStretchFactor(ui->m_pages, 1);

    connect(ui->m_runBtn, &QPushButton::clicked, this, [this]() { run(); });
    connect(ui->m_showResult, &QCheckBox::toggled, this, [this](bool) { refreshDisplay(); });
    // 记录下拉：切换记录只切显示，不重新执行；用户手动选过后重建时保留
    connect(ui->m_recordCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
        this, [this](int) { refreshDisplay(); });
    connect(ui->m_recordCombo, QOverload<int>::of(&QComboBox::activated),
        this, [this](int) { m_recordUserChosen = true; });

    // 图形视图（v7）：区域/卡尺/标签始终显示在图像区，可直接拖手柄编辑；
    // 空白处拖拽（或 3 点法逐个点）按当前图形类型重建图形。
    if (auto* sv = shapeView())
    {
        connect(sv, &ShapeViewWidget::graphicEdited, this, [this](int) { emit graphicsEdited(); });
        connect(sv, &ShapeViewWidget::graphicCreated, this, [this](Frame2DGraphicBase* g) {
            if (!m_tool || !g || m_tool->get2DGraphicCount() <= 0)
            {
                delete g;
                return;
            }
            m_tool->set2DGraphicBase(0, g);
            syncGraphics();
            emit graphicsEdited();
        });
    }

    // 终端页（VisionPro 风格）：名称 / 方向 / 类型 / 值 / 描述
    ui->m_terminalTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    ui->m_terminalTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);

    // 添加终端：统一走 TerminalPicker（与节点右键、3D 面板同一个对话框）
    connect(ui->m_addTermBtn, &QPushButton::clicked, this, [this]() {
        if (!m_host || !m_tool)
            return;

        const QString toolName = QString::fromStdString(m_tool->ToolName());
        TerminalPicker::Options opt;
        opt.hint = QString::fromUtf8("选中一个当前隐藏的终端，把它显示到节点上。");
        const TerminalPickResult res = TerminalPicker::pickEx(this, toolName, m_host->terminals(), opt);
        if (res.kind == TerminalPickResult::Kind::Existing && !res.name.isEmpty())
        {
            m_host->setTerminalVisible(res.name.toStdString(), true);
            notifyPortsChanged();
        }
        else if (res.kind == TerminalPickResult::Kind::None)
        {
            return;
        }
    });

    // 显示 / 隐藏：普通工具的终端只读，只能切换显示状态（终端本身仍在终端树里）
    connect(ui->m_delTermBtn, &QPushButton::clicked, this, [this]() {
        if (!m_host || !ui->m_terminalTable)
            return;
        const int row = ui->m_terminalTable->currentRow();
        auto* item = row >= 0 ? ui->m_terminalTable->item(row, 0) : nullptr;
        if (!item)
            return;
        const QString key = item->data(Qt::UserRole).toString();
        const bool visible = item->data(Qt::UserRole + 1).toBool();
        if (key.isEmpty())
            return;
        m_host->setTerminalVisible(key.toStdString(), !visible);
        notifyPortsChanged();
    });

    // 改显示名（终端名不变，连线/记录不断链）
    connect(ui->m_renameTermBtn, &QPushButton::clicked, this, [this]() {
        if (!m_host || !ui->m_terminalTable)
            return;
        const int row = ui->m_terminalTable->currentRow();
        auto* item = row >= 0 ? ui->m_terminalTable->item(row, 0) : nullptr;
        if (!item)
            return;

        const QString key = item->data(Qt::UserRole).toString();
        if (key.isEmpty())
            return;
        bool ok = false;
        const QString label = QInputDialog::getText(this, QString::fromUtf8("改显示名"),
            QString::fromUtf8("显示名（终端名 %1 不变）：").arg(key),
            QLineEdit::Normal, item->text(), &ok);
        if (!ok || label.trimmed().isEmpty())
            return;

        m_host->renameTerminal(key.toStdString(), label.trimmed().toStdString());
        notifyPortsChanged();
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

ShapeViewWidget* ToolPanel::shapeView() const
{
    return qobject_cast<ShapeViewWidget*>(ui->m_view);
}

void ToolPanel::refreshGraphicsView()
{
    if (auto* sv = shapeView())
        sv->refreshGraphics();
}

void ToolPanel::setGraphicCreateMode(int mode)
{
    if (auto* sv = shapeView())
        sv->setCreateMode(mode);
}

void ToolPanel::syncGraphics()
{
    if (!m_tool)
        return;
    ShapeViewWidget* sv = shapeView();
    if (!sv)
        return;
    std::vector<Frame2DGraphicBase*> edit, res;
    for (int i = 0; i < m_tool->get2DGraphicCount(); ++i)
        if (auto* g = m_tool->get2DGraphicBase(i))
            edit.push_back(g);
    for (int i = 0; i < m_tool->get2DResultGraphicCount(); ++i)
        if (auto* g = m_tool->get2DResultGraphicBase(i))
            res.push_back(g);

    const int keep = sv->selectedIndex();
    sv->setGraphics(edit, res);
    sv->setGraphicEditEnabled(!edit.empty());
    // 空白处新建沿用当前第一个可编辑图形的类型（工具只有 1 个图形时=重建该图形）
    sv->setCreateType(edit.empty() ? std::string() : edit.front()->typeName());
    if (!edit.empty())
        sv->select(keep >= 0 && keep < static_cast<int>(edit.size()) ? keep : 0);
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
    case PinType::PointCloud: return QColor(0x9b, 0x59, 0xb6);
    case PinType::Plane:      return QColor(0x2f, 0x9e, 0x8f);
    case PinType::RangeImage: return QColor(0xc9, 0x7a, 0x3d);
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
    case PinType::PointCloud: return QStringLiteral("PointCloud");
    case PinType::Plane:  return QStringLiteral("Plane");
    case PinType::RangeImage: return QStringLiteral("RangeImage");
    case PinType::Any:
    default:              return QStringLiteral("Any");
    }
}

QString formatTerminalValue(const NodeData& data)
{
    if (const auto* c = std::any_cast<FPointCloudPtr>(&data))
        return (!c || !*c || (*c)->empty()) ? QString::fromUtf8("空点云")
                                            : QString::fromUtf8("%1 点").arg(qulonglong((*c)->size()));
    if (const auto* p = std::any_cast<FPlane3DPtr>(&data))
    {
        if (!p || !*p)
            return QString::fromUtf8("空平面");
        return QString::fromUtf8("n=(%1, %2, %3) d=%4")
            .arg((*p)->nx, 0, 'f', 3).arg((*p)->ny, 0, 'f', 3).arg((*p)->nz, 0, 'f', 3)
            .arg((*p)->offset, 0, 'f', 4);
    }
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

    // 有宿主就以「全量终端」为准（含被隐藏的，隐藏项置灰）；
    // 没有宿主（脱离流程预览）只能显示工具声明的
    std::vector<PortInfo> infos;
    if (m_host)
    {
        infos = m_host->terminals();
    }
    else
    {
        std::vector<FTerminal> ports;
        m_tool->GetTerminals(ports);
        for (const FTerminal& p : ports)
        {
            PortInfo info;
            info.id = terminalKeyOf(p);
            info.name = p.name;
            info.label = p.name;
            info.type = static_cast<int>(p.type);
            info.isInput = p.isInput;
            info.optional = p.optional;
            info.visible = true;
            info.removed = false;
            infos.push_back(info);
        }
    }

    ui->m_terminalTable->setRowCount(static_cast<int>(infos.size()));

    for (int row = 0; row < static_cast<int>(infos.size()); ++row)
    {
        const PortInfo& info = infos[row];
        const QString key = QString::fromStdString(info.id.empty() ? info.name : info.id);
        const bool shown = info.visible && !info.removed;

        // 第 0 列显示「显示名」，原始终端名挂在 UserRole，显示状态挂 UserRole+1
        auto* nameItem = new QTableWidgetItem(QString::fromStdString(
            info.label.empty() ? info.name : info.label));
        nameItem->setData(Qt::UserRole, QString::fromStdString(info.name));
        nameItem->setData(Qt::UserRole + 1, shown);
        // VisionPro 风格全名，如 FormatTool.V2
        const QString fullName = m_tool
                                     ? QStringLiteral("%1.%2").arg(QString::fromStdString(m_tool->ToolName()),
                                                                   QString::fromStdString(info.name))
                                     : QString::fromStdString(info.name);
        nameItem->setToolTip(QStringLiteral("%1（%2）").arg(
            fullName, shown ? QString::fromUtf8("显示中") : QString::fromUtf8("已隐藏")));
        ui->m_terminalTable->setItem(row, 0, nameItem);

        ui->m_terminalTable->setItem(row, 1, new QTableWidgetItem(info.isInput ? QString::fromUtf8("输入")
                                                                              : QString::fromUtf8("输出")));
        auto* typeItem = new QTableWidgetItem(pinTypeName(static_cast<PinType>(info.type)));
        typeItem->setForeground(terminalTypeColor(static_cast<PinType>(info.type)));
        ui->m_terminalTable->setItem(row, 2, typeItem);

        // 值列：优先读记录（recordValue，Record 体系接入后生效），否则回落到当前输入/输出数据
        QString valueText;
        bool hasValue = false;
        if (m_host)
        {
            const std::string rec = m_host->recordValue(key.toStdString());
            if (!rec.empty())
            {
                valueText = QString::fromStdString(rec);
                hasValue = true;
            }
            else
            {
                NodeData data;
                hasValue = info.isInput ? m_host->fetchInput(info.name, &data)
                                        : m_host->fetchOutput(info.name, &data);
                if (hasValue)
                    valueText = formatTerminalValue(data);
            }
        }
        auto* valueItem = new QTableWidgetItem(!m_host ? QStringLiteral("—")
                                                       : (hasValue ? valueText
                                                                   : QString::fromUtf8("（无值）")));
        valueItem->setForeground(hasValue ? QColor(0x1f, 0x7a, 0x3d) : QColor(0x88, 0x88, 0x88));
        ui->m_terminalTable->setItem(row, 3, valueItem);

        auto* descItem = new QTableWidgetItem(QString::fromStdString(info.description));
        ui->m_terminalTable->setItem(row, 4, descItem);

        // 隐藏的终端：整行置灰（仍在表里，方便一键显示回来）
        if (!shown)
        {
            for (int c = 0; c < 5; ++c)
                if (QTableWidgetItem* cell = ui->m_terminalTable->item(row, c))
                    if (c != 2) // 类型列保留配色
                        cell->setForeground(QColor(0xa8, 0xa8, 0xa8));
        }
    }

    // 终端增删/改名后记录列表同步（输入/输出图像终端就是记录）
    refreshRecordCombo();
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

    refreshTerminalPage(); // 终端页 + 记录下拉（即使不执行，也要能看到输入终端上已有的数据）
    refreshDisplay();      // 默认显示当前记录（通常是上游输入图）
    syncGraphics();

    if (autoRunOnAttach())
        run();
}

namespace {
int findPanelTab(QTabBar* bar, const QString& text)
{
    if (!bar)
        return -1;
    for (int i = 0; i < bar->count(); ++i)
        if (bar->tabText(i) == text)
            return i;
    return -1;
}
} // namespace

void ToolPanel::setReadOnly(bool readOnly)
{
    // 只禁参数页：结果页、终端页仍然可以看
    if (m_paramPage)
        m_paramPage->setEnabled(!readOnly);

    const int idx = findPanelTab(ui->m_tabBar, QString::fromUtf8("参数"));
    if (idx >= 0)
        ui->m_tabBar->setTabToolTip(idx,
            readOnly ? QString::fromUtf8("流程运行中，参数只读；停止后可改") : QString());
}

void ToolPanel::setParamPage(QWidget* page)
{
    if (!page)
        return;

    QTabBar* bar = ui->m_tabBar;
    QStackedWidget* pages = ui->m_pages;

    // 首次装配时给 Tab 一个名字；重复设置则替换内容
    int idx = findPanelTab(bar, QString::fromUtf8("参数"));
    if (idx < 0)
    {
        idx = 0;
        bar->blockSignals(true);
        bar->insertTab(idx, QString::fromUtf8("参数"));
        pages->insertWidget(idx, page);
        bar->setCurrentIndex(idx);
        bar->blockSignals(false);
        pages->setCurrentIndex(idx);
    }
    else
    {
        QWidget* old = pages->widget(idx);
        bar->blockSignals(true);
        pages->insertWidget(idx, page);
        if (old && old != page)
        {
            pages->removeWidget(old);
            old->setParent(nullptr);
            old->deleteLater();
        }
        bar->setCurrentIndex(idx);
        bar->blockSignals(false);
        pages->setCurrentIndex(idx);
    }
    m_paramPage = page;
}

void ToolPanel::setParamTabName(const QString& title)
{
    const int idx = findPanelTab(ui->m_tabBar, QString::fromUtf8("参数"));
    if (idx >= 0 && !title.isEmpty())
        ui->m_tabBar->setTabText(idx, title);
}

void ToolPanel::addToolPage(const QString& title, QWidget* page)
{
    if (!page || title.isEmpty())
        return;
    QTabBar* bar = ui->m_tabBar;
    QStackedWidget* pages = ui->m_pages;
    // 插在「终端」之前（若已存在同名的先移除）
    const int oldIdx = findPanelTab(bar, title);
    if (oldIdx >= 0)
    {
        bar->blockSignals(true);
        QWidget* old = pages->widget(oldIdx);
        bar->removeTab(oldIdx);
        if (old)
        {
            pages->removeWidget(old);
            old->setParent(nullptr);
            old->deleteLater();
        }
        bar->blockSignals(false);
    }
    int insertAt = findPanelTab(bar, QString::fromUtf8("终端"));
    if (insertAt < 0)
        insertAt = bar->count();
    bar->blockSignals(true);
    bar->insertTab(insertAt, title);
    pages->insertWidget(insertAt, page);
    bar->blockSignals(false);
}

void ToolPanel::setResultPage(QWidget* page)
{
    if (!page)
        return;

    QTabBar* bar = ui->m_tabBar;
    QStackedWidget* pages = ui->m_pages;

    const QString curText = bar->currentIndex() >= 0 ? bar->tabText(bar->currentIndex()) : QString();

    const int oldIdx = findPanelTab(bar, QString::fromUtf8("结果"));
    if (oldIdx >= 0)
    {
        bar->blockSignals(true);
        QWidget* old = pages->widget(oldIdx);
        bar->removeTab(oldIdx);
        if (old)
        {
            pages->removeWidget(old);
            old->setParent(nullptr);
            old->deleteLater();
        }
        bar->blockSignals(false);
    }

    // 结果页插在「终端」之前（排在所有工具参数页之后）
    int insertAt = findPanelTab(bar, QString::fromUtf8("终端"));
    if (insertAt < 0)
        insertAt = bar->count();

    bar->blockSignals(true);
    bar->insertTab(insertAt, QString::fromUtf8("结果"));
    pages->insertWidget(insertAt, page);
    int restore = curText.isEmpty() ? -1 : findPanelTab(bar, curText);
    if (restore < 0)
        restore = bar->currentIndex() >= 0 ? bar->currentIndex() : 0;
    bar->setCurrentIndex(restore);
    bar->blockSignals(false);
    pages->setCurrentIndex(restore);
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

void ToolPanel::refreshRecordCombo()
{
    if (!ui->m_recordCombo)
        return;
    if (!m_tool)
    {
        ui->m_recordCombo->clear();
        return;
    }

    struct Rec
    {
        QString pin;
        bool    isInput;
    };
    std::vector<Rec> recs;
    std::vector<FTerminal> ports;
    m_tool->GetTerminals(ports);
    // 输出在前，输入在后（与 VisionPro「上次运行记录 / 当前记录」对应）
    for (int pass = 0; pass < 2; ++pass)
    {
        for (const FTerminal& p : ports)
        {
            if (p.type != PinType::Image)
                continue;
            if (p.isInput != (pass == 1))
                continue;
            recs.push_back({ QString::fromStdString(p.name), p.isInput });
        }
    }

    const QString prevPin = ui->m_recordCombo->currentData().toString();
    const bool prevInput = ui->m_recordCombo->currentData(Qt::UserRole + 1).toBool();

    ui->m_recordCombo->blockSignals(true);
    ui->m_recordCombo->clear();
    for (const Rec& r : recs)
    {
        ui->m_recordCombo->addItem(
            QString::fromUtf8("%1 · %2")
                .arg(r.isInput ? QString::fromUtf8("输入") : QString::fromUtf8("输出"), r.pin));
        const int idx = ui->m_recordCombo->count() - 1;
        ui->m_recordCombo->setItemData(idx, r.pin);
        ui->m_recordCombo->setItemData(idx, r.isInput, Qt::UserRole + 1);
    }

    const int n = ui->m_recordCombo->count();
    auto findRec = [&](const QString& pin, bool isInput) -> int {
        for (int i = 0; i < n; ++i)
            if (ui->m_recordCombo->itemData(i).toString() == pin &&
                ui->m_recordCombo->itemData(i, Qt::UserRole + 1).toBool() == isInput)
                return i;
        return -1;
    };
    auto hasData = [this](const QString& pin, bool isInput) -> bool {
        if (!m_host)
            return false;
        NodeData data;
        const bool ok = isInput ? m_host->fetchInput(pin.toStdString(), &data)
                                : m_host->fetchOutput(pin.toStdString(), &data);
        if (!ok)
            return false;
        const auto* m = std::any_cast<cv::Mat>(&data);
        return m && !m->empty();
    };
    auto firstOf = [&](bool isInput, bool requireData) -> int {
        for (int i = 0; i < n; ++i)
        {
            if (ui->m_recordCombo->itemData(i, Qt::UserRole + 1).toBool() != isInput)
                continue;
            if (!requireData || hasData(ui->m_recordCombo->itemData(i).toString(), isInput))
                return i;
        }
        return -1;
    };

    int pick = -1;
    if (m_recordUserChosen)
        pick = findRec(prevPin, prevInput);
    if (pick < 0)
    {
        // 默认记录：有数据的输出 → 有数据的输入（裁剪类工具输入优先）→ 任意输出 → 任意输入
        if (preferInputImage())
            pick = firstOf(true, true);
        if (pick < 0)
            pick = firstOf(false, true);
        if (pick < 0)
            pick = firstOf(true, true);
        if (pick < 0)
            pick = preferInputImage() ? firstOf(true, false) : firstOf(false, false);
        if (pick < 0)
            pick = firstOf(true, false);
        if (pick < 0)
            pick = 0;
    }
    if (pick >= 0)
        ui->m_recordCombo->setCurrentIndex(pick);
    ui->m_recordCombo->blockSignals(false);
}

void ToolPanel::refreshDisplay()
{
    if (!m_host || !m_tool || !ui->m_recordCombo)
        return;

    const int idx = ui->m_recordCombo->currentIndex();
    if (idx < 0)
        return;
    const QString pin = ui->m_recordCombo->itemData(idx).toString();
    const bool isInput = ui->m_recordCombo->itemData(idx, Qt::UserRole + 1).toBool();
    if (pin.isEmpty())
        return;

    NodeData data;
    bool ok = false;
    {
        // 记录优先（与主显示同 path 即同 FRecordPtr），取不到回落宿主 fetch
        const std::string path = m_host->recordPath(pin.toStdString());
        if (!path.empty())
        {
            if (FRecordPtr rec = RecordStore::instance().find(path))
            {
                if (rec->value.has_value())
                {
                    data = rec->value;
                    ok = true;
                }
            }
        }
        if (!ok)
            ok = isInput ? m_host->fetchInput(pin.toStdString(), &data)
                         : m_host->fetchOutput(pin.toStdString(), &data);
    }
    cv::Mat img;
    if (ok)
    {
        if (const auto* m = std::any_cast<cv::Mat>(&data))
            if (m && !m->empty())
                img = *m;
    }
    if (img.empty())
    {
        // 所选记录尚无数据（例如还没运行）：清空画面，不残留上一条记录
        m_baseImage.release();
        ui->m_view->clearImage();
        if (auto* sv = shapeView())
            sv->refreshGraphics();
        return;
    }

    m_baseImage = img.clone();

    cv::Mat canvas = img.clone();
    if (ui->m_showResult->isChecked())
        drawOverlay(canvas);

    ui->m_view->setImage(matToQImage(canvas));
    if (auto* sv = shapeView())
        sv->refreshGraphics();
    onImageShown();
    syncGraphics();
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
        refreshResultPage();
        refreshTerminalPage(); // 末尾会重建记录下拉（保留用户选择，否则挑默认记录）
        refreshDisplay();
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
