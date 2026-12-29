#include "PointCloudToolWidget.h"
#include "ui_PointCloudToolWidget.h"
#include "VisionProSkin.h"

#include "PointCloudToolBase.h"
#include "PointCloud.h"
#include "PointCloudView.h"
#include "ImageViewWidget.h"
#include "CloudGraphics.h"
#include "PointCloudCanvas.h"
#include "GraphicPropertyPage.h"
#include "Frame3DGraphic.h"
#include "AppPath.h"

#include "PointCloudSourceTool.h"
#include "PointCloudSaveTool.h"
#include "PointCloudTransformTool.h"
#include "PointCloudMergeTool.h"
#include "PointCloudVoxelTool.h"
#include "PointCloudPassThroughTool.h"
#include "PointCloudOutlierTool.h"
#include "DepthToCloudTool.h"
#include "CloudToHeightTool.h"
#include "PointCloudPlaneSegmentTool.h"
#include "PointCloudPlaneFitTool.h"
#include "PointCloudClusterTool.h"
#include "PointCloudShapeFitTool.h"
#include "PointCloudLineFitTool.h"
#include "PointCloudSectionTool.h"
#include "PointCloudRegistrationTool.h"
#include "PointCloudLineCaliperTool.h"
#include "PointCloudCompareTool.h"
#include "PointCloudHeightTool.h"
#include "PointCloudVolumeTool.h"
#include "PointCloudDistanceTool.h"
#include "PointCloudAngleTool.h"

#include "FrameToolPlugin.h"

#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QMessageBox>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QFormLayout>
#include <QLayout>
#include <QStackedWidget>
#include <QTabBar>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVector3D>
#include <QSpinBox>
#include <QStringList>

#include <opencv2/core.hpp>

PointCloudToolWidget::PointCloudToolWidget(FrameToolBase* tool, QWidget* parent)
    : QWidget(parent)
    , ui(new Ui::PointCloudToolWidget)
    , m_tool(tool)
    , m_kind(kindOf(tool ? tool->ToolName() : std::string()))
{
    ui->setupUi(this);

    // 3D 图形（v7）：图形属性直接嵌在左侧参数栏（不再单独弹窗），点云视窗始终显示图形
    // 并可拖手柄 / 拖角点；属性页与视窗双向同步。
    m_graphicBox = new QWidget(this);
    auto* gl = new QVBoxLayout(m_graphicBox);
    gl->setContentsMargins(4, 4, 4, 4);
    gl->setSpacing(4);
    auto* gTitle = new QLabel(QString::fromUtf8("图形"), m_graphicBox);
    gTitle->setStyleSheet(QStringLiteral("font-weight:600; color:#1a3a6b;"));
    gl->addWidget(gTitle);
    m_graphicPage = new GraphicPropertyPage(m_graphicBox);
    m_graphicPage->setCompactMode(true);
    m_graphicPage->setTypeEnabled(false);
    m_graphicPage->setCreateTypeVisible(false);
    gl->addWidget(m_graphicPage);
    m_graphicBox->setVisible(false);
    if (ui->paramLayout)
    {
        const int sumIdx = ui->paramLayout->indexOf(ui->m_summary);
        ui->paramLayout->insertWidget(sumIdx >= 0 ? sumIdx : ui->paramLayout->count(), m_graphicBox, 1);
    }
    connect(m_graphicPage, &GraphicPropertyPage::graphicEdited, this, [this]() {
        if (ui->m_cloudView && ui->m_cloudView->canvas())
            ui->m_cloudView->canvas()->refreshShapes3D();
    });
    connect(ui->m_cloudView->canvas(), &PointCloudCanvas::shape3DEdited, this, [this](int) {
        showStatus(QString::fromUtf8("3D 图形已更新（执行时按新图形计算）"));
        if (m_graphicPage)
            m_graphicPage->refreshValues();
    });
    ui->m_runBtn->setEnabled(false);

    // 记录下拉：切换记录只切显示，不重新执行；用户手动选过后重建时保留
    connect(ui->m_recordCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
        this, [this](int) {
            if (m_updating)
                return;
            updateDisplay();
        });
    connect(ui->m_recordCombo, QOverload<int>::of(&QComboBox::activated),
        this, [this](int) { m_recordUserChosen = true; });

    // VisionPro 风格外观：经典灰页签/属性页 + 底部说明条（参数页内边距与行距收紧）
    vfskin::install(this, ui->m_help,
        QString::fromUtf8("就绪：将鼠标移到参数上查看说明；按 F5 或点「运行」执行工具"));
    // 左右结构：左参数栏（固定窄栏）+ 右显示窗口（吃掉剩余宽度）
    ui->m_bodyLayout->setStretchFactor(ui->m_paramPanel, 0);
    ui->m_bodyLayout->setStretchFactor(ui->m_displayStack, 1);
    ui->paramLayout->setStretchFactor(ui->m_stack, 1);
    ui->paramLayout->setStretchFactor(ui->m_summary, 0);
    for (int i = 0; i < ui->m_stack->count(); ++i)
    {
        QWidget* pg = ui->m_stack->widget(i);
        if (pg && pg->layout())
            pg->layout()->setContentsMargins(6, 6, 6, 6);
    }
    for (QFormLayout* fl : ui->m_stack->findChildren<QFormLayout*>())
    {
        if (!fl)
            continue;
        fl->setHorizontalSpacing(10);
        fl->setVerticalSpacing(5);
        fl->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        fl->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
        fl->setRowWrapPolicy(QFormLayout::DontWrapRows);
    }

    setupPages();
    setupRanges();
    loadFromTool();
    bindSignals();
    updateOutlierEnable();
    setupUnifiedLayout();
}

PointCloudToolWidget::~PointCloudToolWidget()
{
    delete ui;
}

PointCloudToolWidget::Kind PointCloudToolWidget::kindOf(const std::string& toolName)
{
    if (toolName == "PointCloudSourceTool") return Kind::Source;
    if (toolName == "PointCloudSaveTool") return Kind::Save;
    if (toolName == "PointCloudTransformTool") return Kind::Transform;
    if (toolName == "PointCloudMergeTool") return Kind::Merge;
    if (toolName == "PointCloudVoxelTool") return Kind::Voxel;
    if (toolName == "PointCloudPassThroughTool") return Kind::Pass;
    if (toolName == "PointCloudOutlierTool") return Kind::Outlier;
    if (toolName == "DepthToCloudTool") return Kind::Depth;
    if (toolName == "CloudToHeightTool") return Kind::Height;
    if (toolName == "PointCloudPlaneSegmentTool") return Kind::PlaneSeg;
    if (toolName == "PointCloudPlaneFitTool") return Kind::PlaneFit;
    if (toolName == "PointCloudClusterTool") return Kind::Cluster;
    if (toolName == "PointCloudShapeFitTool") return Kind::Shape;
    if (toolName == "PointCloudLineFitTool") return Kind::LineFit;
    if (toolName == "PointCloudSectionTool") return Kind::Section;
    if (toolName == "PointCloudRegistrationTool") return Kind::Registration;
    if (toolName == "PointCloudLineCaliperTool") return Kind::Caliper3D;
    if (toolName == "PointCloudCompareTool") return Kind::Compare;
    if (toolName == "PointCloudHeightTool") return Kind::HeightCalc;
    if (toolName == "PointCloudVolumeTool") return Kind::Volume;
    if (toolName == "PointCloudDistanceTool") return Kind::Distance;
    if (toolName == "PointCloudAngleTool") return Kind::Angle;
    return Kind::Unknown;
}

// ---------------------------------------------------------------------------
// 3D 模板匹配面板：与 2D 模板匹配一致的页签布局（终端 / 配准参数 / 模板框 / 结果）
// ---------------------------------------------------------------------------
namespace {
QString regPinTypeName(PinType t)
{
    switch (t)
    {
    case PinType::Image:      return QStringLiteral("Image");
    case PinType::Bool:       return QStringLiteral("Bool");
    case PinType::Int:        return QStringLiteral("Int");
    case PinType::Double:     return QStringLiteral("Double");
    case PinType::String:     return QStringLiteral("String");
    case PinType::PointCloud: return QStringLiteral("PointCloud");
    case PinType::Any:
    default:                  return QStringLiteral("Any");
    }
}

QColor regPinTypeColor(PinType t)
{
    switch (t)
    {
    case PinType::Image:      return QColor(0x4d, 0xb8, 0x4d);
    case PinType::Bool:       return QColor(0xd9, 0x4b, 0x4b);
    case PinType::Int:        return QColor(0x4b, 0xc6, 0xd9);
    case PinType::Double:     return QColor(0x4b, 0x7b, 0xd9);
    case PinType::String:     return QColor(0xe0, 0xa7, 0x00);
    case PinType::PointCloud: return QColor(0x9b, 0x59, 0xb6);
    case PinType::Any:
    default:                  return QColor(0x99, 0x99, 0x99);
    }
}

QString regFormatValue(const NodeData& data)
{
    if (const auto* c = std::any_cast<FPointCloudPtr>(&data))
        return (!c || !*c || (*c)->empty()) ? QString::fromUtf8("空点云")
                                            : QString::fromUtf8("%1 点").arg(qulonglong((*c)->size()));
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

void PointCloudToolWidget::setupUnifiedLayout()
{
    m_mainTabs = new QTabBar(this);
    m_mainTabs->setObjectName(QStringLiteral("m_tabBar")); // 复用 2D 面板同一套经典页签样式
    m_mainTabs->setDrawBase(false);
    m_mainTabs->setExpanding(false);
    m_mainPages = new QStackedWidget(this);
    m_mainPages->setObjectName(QStringLiteral("m_pages")); // 复用 2D 面板页容器样式
    m_mainPages->setMinimumHeight(240);

    // ---- 设置页：参数页（原 m_stack）+ 3D 图形属性（模板框 / 3D 卡尺）----
    m_settingsPage = new QWidget(m_mainPages);
    auto* setLay = new QVBoxLayout(m_settingsPage);
    setLay->setContentsMargins(0, 0, 0, 0);
    setLay->setSpacing(4);
    if (ui->paramLayout)
    {
        ui->paramLayout->removeWidget(ui->m_stack);
        ui->paramLayout->removeWidget(ui->m_summary);
        if (m_graphicBox)
            ui->paramLayout->removeWidget(m_graphicBox);
    }
    ui->m_stack->setParent(m_settingsPage);
    ui->m_stack->show();
    setLay->addWidget(ui->m_stack, 1);
    if (m_graphicBox)
    {
        m_graphicBox->setParent(m_settingsPage);
        if (m_kind == Kind::Registration)
        {
            for (QLabel* lb : m_graphicBox->findChildren<QLabel*>(QString(), Qt::FindDirectChildrenOnly))
                if (lb->text() == QString::fromUtf8("图形"))
                    lb->setText(QString::fromUtf8("模板框"));
            if (auto* gl = qobject_cast<QVBoxLayout*>(m_graphicBox->layout()))
            {
                auto* gHint = new QLabel(QString::fromUtf8(
                    "在点云视窗拖动角点调整模板框；选中图形后拖动中心三色旋转轴可绕轴旋转；"
                    "连接 Template 终端时取框内点作为模板。"), m_graphicBox);
                gHint->setWordWrap(true);
                gHint->setStyleSheet(QStringLiteral("color:#777;"));
                gl->addWidget(gHint);
                gl->addStretch(1);
            }
        }
        setLay->addWidget(m_graphicBox, 0);
    }
    m_mainPages->addWidget(m_settingsPage);
    m_mainTabs->addTab(QString::fromUtf8("设置"));

    // ---- 结果页：通用输出结果表 / 模板匹配 9 列位姿表 + 输出摘要 ----
    m_resultPage = new QWidget(m_mainPages);
    auto* resLay = new QVBoxLayout(m_resultPage);
    resLay->setContentsMargins(4, 6, 4, 4);
    resLay->setSpacing(6);
    m_resultInfo = new QLabel(QString::fromUtf8("尚未执行：点「运行」后在此查看结果。"), m_resultPage);
    m_resultInfo->setWordWrap(true);
    m_resultInfo->setStyleSheet(QStringLiteral("color:#555;"));
    resLay->addWidget(m_resultInfo);

    m_resultTable = new QTableWidget(m_resultPage);
    m_resultTable->setColumnCount(3);
    m_resultTable->setHorizontalHeaderLabels({ QString::fromUtf8("输出"), QString::fromUtf8("类型"),
                                               QString::fromUtf8("值") });
    m_resultTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_resultTable->setAlternatingRowColors(true);
    m_resultTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_resultTable->verticalHeader()->setVisible(false);
    m_resultTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_resultTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    resLay->addWidget(m_resultTable, 1);

    m_regResultTable = new QTableWidget(m_resultPage);
    m_regResultTable->setColumnCount(9);
    m_regResultTable->setHorizontalHeaderLabels({
        QStringLiteral("#"), QString::fromUtf8("收敛"), QString::fromUtf8("分数"),
        QStringLiteral("X (m)"), QStringLiteral("Y (m)"), QStringLiteral("Z (m)"),
        QString::fromUtf8("Roll (°)"), QString::fromUtf8("Pitch (°)"), QString::fromUtf8("Yaw (°)") });
    m_regResultTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_regResultTable->setAlternatingRowColors(true);
    m_regResultTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_regResultTable->verticalHeader()->setVisible(false);
    m_regResultTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_regResultTable->setVisible(false);
    resLay->addWidget(m_regResultTable, 1);

    m_regResultStatus = new QLabel(QString::fromUtf8(
        "运行后显示 3D 模板匹配结果（位姿为模板在实测坐标系中的位置）。"), m_resultPage);
    m_regResultStatus->setWordWrap(true);
    m_regResultStatus->setStyleSheet(QStringLiteral("color:#666;"));
    m_regResultStatus->setVisible(false);
    resLay->addWidget(m_regResultStatus);

    if (ui->m_summary)
    {
        ui->m_summary->setParent(m_resultPage);
        ui->m_summary->setWordWrap(true);
        resLay->addWidget(ui->m_summary, 0);
    }
    m_mainPages->addWidget(m_resultPage);
    m_mainTabs->addTab(QString::fromUtf8("结果"));

    // ---- 终端页（与 2D 面板一致：添加恢复 / 删除 / 重命名）----
    m_termPage = new QWidget(m_mainPages);
    auto* termLay = new QVBoxLayout(m_termPage);
    termLay->setContentsMargins(4, 6, 4, 4);
    termLay->setSpacing(6);
    auto* termBtns = new QHBoxLayout;
    termBtns->setSpacing(6);
    auto* addTermBtn = new QPushButton(QString::fromUtf8("添加终端"), m_termPage);
    auto* delTermBtn = new QPushButton(QString::fromUtf8("删除"), m_termPage);
    auto* renameTermBtn = new QPushButton(QString::fromUtf8("重命名"), m_termPage);
    termBtns->addWidget(addTermBtn);
    termBtns->addWidget(delTermBtn);
    termBtns->addWidget(renameTermBtn);
    termBtns->addStretch(1);
    termLay->addLayout(termBtns);

    m_termTable = new QTableWidget(m_termPage);
    m_termTable->setColumnCount(4);
    m_termTable->setHorizontalHeaderLabels({ QString::fromUtf8("终端"), QString::fromUtf8("方向"),
                                             QString::fromUtf8("类型"), QString::fromUtf8("值") });
    m_termTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_termTable->setAlternatingRowColors(true);
    m_termTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_termTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_termTable->verticalHeader()->setVisible(false);
    m_termTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_termTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    termLay->addWidget(m_termTable, 1);
    m_mainPages->addWidget(m_termPage);
    m_mainTabs->addTab(QString::fromUtf8("终端"));

    // 用统一页签替换原来的单页参数堆栈
    if (ui->paramLayout)
    {
        ui->paramLayout->insertWidget(0, m_mainTabs);
        ui->paramLayout->insertWidget(1, m_mainPages, 1);
        ui->paramLayout->setStretchFactor(m_mainPages, 1);
    }
    connect(m_mainTabs, &QTabBar::currentChanged, m_mainPages, &QStackedWidget::setCurrentIndex);
    connect(m_mainTabs, &QTabBar::currentChanged, this, [this](int idx) {
        if (idx == 1)
            refreshResultTable();
        else if (idx == 2)
            refreshTerminalPage();
    });
    m_mainTabs->setCurrentIndex(0); // 默认停在「设置」

    // 顶部「显示结果」开关（统一所有 3D 工具；偏好随工程保存）
    m_showResultCheck = new QCheckBox(QString::fromUtf8("显示结果"), this);
    m_showResultCheck->setToolTip(QString::fromUtf8("在点云视窗叠加结果图形（位姿标签 / 拟合中心等）"));
    m_showResultCheck->setChecked(PointCloudCanvas::displayPrefs().showResult3D);
    if (auto* toolLay = qobject_cast<QHBoxLayout*>(ui->m_toolbar->layout()))
    {
        const int at = toolLay->indexOf(ui->m_runBtn);
        toolLay->insertWidget(at >= 0 ? at + 1 : 0, m_showResultCheck);
    }
    connect(m_showResultCheck, &QCheckBox::toggled, this, [this](bool on) {
        PointCloudCanvas::displayPrefs().showResult3D = on;
        if (ui->m_cloudView && ui->m_cloudView->canvas())
            ui->m_cloudView->canvas()->setShowResult3D(on);
    });
    if (ui->m_cloudView && ui->m_cloudView->canvas())
        ui->m_cloudView->canvas()->setShowResult3D(m_showResultCheck->isChecked());

    // 终端页按钮：添加（恢复被删终端）/ 删除 / 重命名
    connect(addTermBtn, &QPushButton::clicked, this, [this]() {
        if (!m_host || !m_tool)
            return;
        QStringList labels;
        std::vector<std::string> pins;
        std::vector<PortInfo> all = m_host->allPorts();
        if (all.empty())
            all = m_host->ports();
        const std::vector<PortInfo> active = m_host->ports();
        for (const PortInfo& p : all)
        {
            bool present = false;
            for (const PortInfo& a : active)
                if (a.name == p.name) { present = true; break; }
            if (present)
                continue;
            const QString label = QString::fromStdString(p.label.empty() ? p.name : p.label);
            labels << QString::fromUtf8("%1（%2，%3）")
                          .arg(label, regPinTypeName(static_cast<PinType>(p.type)),
                               p.isInput ? QString::fromUtf8("输入") : QString::fromUtf8("输出"));
            pins.push_back(p.name);
        }
        if (pins.empty())
        {
            QMessageBox::information(this, QString::fromUtf8("添加终端"),
                                     QString::fromUtf8("没有可添加的终端：声明的终端都已在节点上。"));
            return;
        }
        bool ok = false;
        const QString pick = QInputDialog::getItem(this, QString::fromUtf8("添加终端"),
                                                   QString::fromUtf8("选择要添加到节点的终端："),
                                                   labels, 0, false, &ok);
        if (!ok || pick.isEmpty())
            return;
        const int i = labels.indexOf(pick);
        if (i < 0)
            return;
        m_host->setPortRemoved(pins[i], false);
        refreshTerminalPage();
    });
    connect(delTermBtn, &QPushButton::clicked, this, [this]() {
        if (!m_host || !m_termTable)
            return;
        const int row = m_termTable->currentRow();
        const QTableWidgetItem* item = row >= 0 ? m_termTable->item(row, 0) : nullptr;
        if (!item)
            return;
        const QString pin = item->data(Qt::UserRole).toString();
        if (pin.isEmpty())
            return;
        m_host->setPortRemoved(pin.toStdString(), true);
        refreshTerminalPage();
    });
    connect(renameTermBtn, &QPushButton::clicked, this, [this]() {
        if (!m_host || !m_termTable)
            return;
        const int row = m_termTable->currentRow();
        const QTableWidgetItem* item = row >= 0 ? m_termTable->item(row, 0) : nullptr;
        if (!item)
            return;
        const QString pin = item->data(Qt::UserRole).toString();
        if (pin.isEmpty())
            return;
        bool ok = false;
        const QString label = QInputDialog::getText(
            this, QString::fromUtf8("重命名终端"),
            QString::fromUtf8("显示名（终端名 %1 不变）：").arg(pin),
            QLineEdit::Normal, item->text(), &ok);
        if (!ok || label.trimmed().isEmpty())
            return;
        m_host->renamePort(pin.toStdString(), label.trimmed().toStdString());
        refreshTerminalPage();
    });

    refreshResultTable();
    refreshTerminalPage();
}

void PointCloudToolWidget::refreshTerminalPage()
{
    if (!m_termTable || !m_tool)
        return;

    std::vector<PortInfo> infos;
    if (m_host)
        infos = m_host->ports();
    if (infos.empty())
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

    m_termTable->setRowCount(static_cast<int>(infos.size()));
    for (int row = 0; row < static_cast<int>(infos.size()); ++row)
    {
        const PortInfo& info = infos[row];
        NodeData data;
        bool hasValue = false;
        if (m_host)
            hasValue = info.isInput ? m_host->fetchInput(info.name, &data)
                                    : m_host->fetchOutput(info.name, &data);

        auto* nameItem = new QTableWidgetItem(QString::fromStdString(info.label.empty() ? info.name : info.label));
        nameItem->setData(Qt::UserRole, QString::fromStdString(info.name));
        nameItem->setToolTip(QStringLiteral("%1.%2").arg(QString::fromStdString(m_tool->ToolName()),
                                                         QString::fromStdString(info.name)));
        m_termTable->setItem(row, 0, nameItem);
        m_termTable->setItem(row, 1, new QTableWidgetItem(info.isInput ? QString::fromUtf8("输入")
                                                                          : QString::fromUtf8("输出")));
        auto* typeItem = new QTableWidgetItem(regPinTypeName(static_cast<PinType>(info.type)));
        typeItem->setForeground(regPinTypeColor(static_cast<PinType>(info.type)));
        m_termTable->setItem(row, 2, typeItem);
        auto* valItem = new QTableWidgetItem(
            !m_host ? QStringLiteral("—") : (hasValue ? regFormatValue(data) : QString::fromUtf8("（无值）")));
        valItem->setForeground(hasValue ? QColor(0x1f, 0x7a, 0x3d) : QColor(0x88, 0x88, 0x88));
        m_termTable->setItem(row, 3, valItem);
    }
}

void PointCloudToolWidget::refreshRegistrationResult()
{
    if (!m_regResultTable || m_kind != Kind::Registration)
        return;
    m_regResultTable->setRowCount(0);
    auto setStatus = [this](const QString& text, bool warn = false) {
        if (!m_regResultStatus)
            return;
        m_regResultStatus->setText(text);
        m_regResultStatus->setStyleSheet(warn ? QStringLiteral("color:#b26a00;")
                                              : QStringLiteral("color:#666;"));
    };
    if (!m_host || !m_tool)
    {
        setStatus(QString::fromUtf8("未连接流程：连接后运行可查看配准结果。"));
        return;
    }
    auto fetchD = [this](const char* name, double& v) -> bool {
        NodeData d;
        if (!m_host->fetchOutput(name, &d))
            return false;
        if (const double* p = std::any_cast<double>(&d))
        {
            v = *p;
            return true;
        }
        return false;
    };
    auto fetchB = [this](const char* name, bool& v) -> bool {
        NodeData d;
        if (!m_host->fetchOutput(name, &d))
            return false;
        if (const bool* p = std::any_cast<bool>(&d))
        {
            v = *p;
            return true;
        }
        return false;
    };

    double x = 0, y = 0, z = 0, roll = 0, pitch = 0, yaw = 0, score = 0;
    bool conv = false;
    const bool hasX = fetchD("PoseX", x);
    const bool hasY = fetchD("PoseY", y);
    const bool hasZ = fetchD("PoseZ", z);
    if (!hasX && !hasY && !hasZ)
    {
        setStatus(QString::fromUtf8("尚未执行：点「运行」后在此查看位姿与 FitnessScore。"));
        return;
    }
    fetchD("Roll", roll);
    fetchD("Pitch", pitch);
    fetchD("Yaw", yaw);
    fetchD("FitnessScore", score);
    fetchB("Converged", conv);

    m_regResultTable->setRowCount(1);
    auto put = [this](int col, const QString& text) {
        m_regResultTable->setItem(0, col, new QTableWidgetItem(text));
    };
    put(0, QStringLiteral("1"));
    put(1, conv ? QString::fromUtf8("是") : QString::fromUtf8("否"));
    put(2, QString::number(score, 'f', 4));
    put(3, QString::number(x, 'f', 4));
    put(4, QString::number(y, 'f', 4));
    put(5, QString::number(z, 'f', 4));
    put(6, QString::number(roll, 'f', 2));
    put(7, QString::number(pitch, 'f', 2));
    put(8, QString::number(yaw, 'f', 2));

    if (conv)
        setStatus(QString::fromUtf8("配准完成：位姿 (%1, %2, %3) m，RPY (%4, %5, %6)°，FitnessScore %7")
                      .arg(x, 0, 'f', 3).arg(y, 0, 'f', 3).arg(z, 0, 'f', 3)
                      .arg(roll, 0, 'f', 1).arg(pitch, 0, 'f', 1).arg(yaw, 0, 'f', 1)
                      .arg(score, 0, 'f', 4));
    else
        setStatus(QString::fromUtf8("配准未收敛：可调大最大对应点距离或减小体素边长后重试。"), true);
}

void PointCloudToolWidget::refreshResultTable()
{
    if (!m_tool || !m_resultTable || !m_resultInfo)
        return;

    if (m_kind == Kind::Registration)
    {
        refreshRegistrationResult();
        m_resultTable->setVisible(false);
        m_regResultTable->setVisible(true);
        m_regResultStatus->setVisible(true);
    }
    else
    {
        m_resultTable->setVisible(true);
        m_regResultTable->setVisible(false);
        m_regResultStatus->setVisible(false);

        std::vector<FTerminal> ports;
        m_tool->GetTerminals(ports);
        std::vector<FTerminal> outs;
        for (const FTerminal& p : ports)
            if (!p.isInput)
                outs.push_back(p);
        m_resultTable->setRowCount(static_cast<int>(outs.size()));
        for (int row = 0; row < static_cast<int>(outs.size()); ++row)
        {
            const FTerminal& p = outs[row];
            auto* nameItem = new QTableWidgetItem(QString::fromStdString(p.name));
            nameItem->setToolTip(QStringLiteral("%1.%2").arg(QString::fromStdString(m_tool->ToolName()),
                                                             QString::fromStdString(p.name)));
            m_resultTable->setItem(row, 0, nameItem);
            auto* typeItem = new QTableWidgetItem(regPinTypeName(p.type));
            typeItem->setForeground(regPinTypeColor(p.type));
            m_resultTable->setItem(row, 1, typeItem);
            NodeData data;
            const bool has = m_host && m_host->fetchOutput(p.name, &data);
            auto* valItem = new QTableWidgetItem(
                has ? regFormatValue(data) : (m_host ? QString::fromUtf8("（无值）") : QStringLiteral("—")));
            valItem->setForeground(has ? QColor(0x1f, 0x7a, 0x3d) : QColor(0x88, 0x88, 0x88));
            m_resultTable->setItem(row, 2, valItem);
        }
    }

    // 输出摘要（读取/滤波/变换等工具：点数 + XYZ 范围 + 是否带颜色；对标 VisionPro 结果页）
    QString info;
    if (!m_host)
        info = QString::fromUtf8("未连接流程：连接后运行可查看结果。");
    else
    {
        std::vector<FTerminal> ports;
        m_tool->GetTerminals(ports);
        for (const FTerminal& p : ports)
        {
            if (p.isInput)
                continue;
            NodeData data;
            if (!m_host->fetchOutput(p.name, &data))
                continue;
            const auto* c = std::any_cast<FPointCloudPtr>(&data);
            if (!c || !*c || (*c)->empty())
                continue;
            const FPointCloud& cloud = **c;
            double xmin = 1e300, xmax = -1e300, ymin = 1e300, ymax = -1e300, zmin = 1e300, zmax = -1e300;
            const size_t cn = cloud.size();
            for (size_t i = 0; i < cn; ++i)
            {
                const double x = cloud.x(i), y = cloud.y(i), z = cloud.z(i);
                xmin = std::min(xmin, x); xmax = std::max(xmax, x);
                ymin = std::min(ymin, y); ymax = std::max(ymax, y);
                zmin = std::min(zmin, z); zmax = std::max(zmax, z);
            }
            info = QString::fromUtf8("输出点云：%1 点    X [%2, %3]    Y [%4, %5]    Z [%6, %7]    颜色：%8")
                       .arg(qulonglong(cn))
                       .arg(xmin, 0, 'f', 4).arg(xmax, 0, 'f', 4)
                       .arg(ymin, 0, 'f', 4).arg(ymax, 0, 'f', 4)
                       .arg(zmin, 0, 'f', 4).arg(zmax, 0, 'f', 4)
                       .arg(cloud.hasRgb() ? QString::fromUtf8("原始颜色") : QString::fromUtf8("无"));
            break;
        }
        if (info.isEmpty())
            info = QString::fromUtf8("尚未执行：点「运行」后在「输出」「值」列查看结果。");
    }
    m_resultInfo->setText(info);
}

void PointCloudToolWidget::setupPages()
{
    QWidget* page = ui->pageMerge;
    QString info;

    switch (m_kind)
    {
    case Kind::Source:
        page = ui->pageFile;
        break;
    case Kind::Save:
        page = ui->pageFile;
        ui->m_pathLabel->setText(QString::fromUtf8("保存路径"));
        ui->m_pathEdit->setPlaceholderText(QString::fromUtf8("选择或输入 .pcd / .ply / .xyz / .txt"));
        ui->m_fileHint->setText(QString::fromUtf8(
            "按扩展名写格式：.pcd（ASCII）、.ply（ASCII，带颜色时保留）、.xyz / .txt（每行 x y z）。"));
        break;
    case Kind::Transform:
        page = ui->pageTransform;
        break;
    case Kind::Voxel:
        page = ui->pageVoxel;
        break;
    case Kind::Pass:
        page = ui->pagePass;
        break;
    case Kind::Outlier:
        page = ui->pageOutlier;
        break;
    case Kind::Depth:
        page = ui->pageDepth;
        break;
    case Kind::Height:
        page = ui->pageHeight;
        // 伪彩图已移除：minZ/maxZ 只用于伪彩上色，不再需要（隐藏，高度数据本身就有 MinZ/MaxZ 输出）
        ui->minZLabel->hide();
        ui->m_minZSpin->hide();
        ui->maxZLabel->hide();
        ui->m_maxZSpin->hide();
        break;
    case Kind::PlaneSeg:
        page = ui->pagePlaneSeg;
        break;
    case Kind::Cluster:
        page = ui->pageCluster;
        break;
    case Kind::Shape:
        page = ui->pageShape;
        break;
    case Kind::Section:
        page = ui->pageSection;
        break;
    case Kind::Registration:
        page = ui->pageRegister;
        break;
    case Kind::Caliper3D:
        info = QString::fromUtf8("3D 直线卡尺：搜索框/方向/卡齿/极性/厚差在「图形...」属性页或点云视窗拖角点调整；"
                                 "执行后逐齿找最外侧点并拟合 3D 直线（结果显示在视窗里）。");
        break;
    case Kind::Compare:
        page = ui->pageCompare;
        break;
    case Kind::HeightCalc:
        page = ui->pageHeightCalc;
        break;
    case Kind::Volume:
        page = ui->pageVolume;
        break;
    case Kind::Merge:
        info = QString::fromUtf8("点云合并无参数：把 InputA、InputB 两路点云直接拼接输出（不去重、不配准）。两路都带颜色时才保留颜色。");
        break;
    case Kind::PlaneFit:
        info = QString::fromUtf8("平面拟合无参数：对输入点云做最小二乘平面拟合（PCA），输出质心、单位法向、平面度与 RMS。");
        break;
    case Kind::LineFit:
        info = QString::fromUtf8("直线拟合无参数：对输入点云做主成分直线拟合，输出质心、单位方向与点到直线 RMS 距离。");
        break;
    case Kind::Distance:
        info = QString::fromUtf8("点云距离量测无参数：统计 InputA 各点到 InputB 的最近距离（最小/平均/最大）。");
        break;
    case Kind::Angle:
        info = QString::fromUtf8("平面角度量测无参数：分别对 InputA、InputB 拟合平面，输出两平面夹角、质心距离与平行/垂直判定。");
        break;
    case Kind::Unknown:
    default:
        info = QString::fromUtf8("该工具没有可配置参数。");
        break;
    }
    if (page == ui->pageMerge)
        ui->m_mergeHint->setText(info);
    ui->m_stack->setCurrentWidget(page);

    if (m_kind == Kind::Pass)
    {
        ui->m_axisCombo->addItem(QString::fromUtf8("X 轴"), 0);
        ui->m_axisCombo->addItem(QString::fromUtf8("Y 轴"), 1);
        ui->m_axisCombo->addItem(QString::fromUtf8("Z 轴（高度）"), 2);
    }
    else if (m_kind == Kind::Outlier)
    {
        ui->m_outlierModeCombo->addItem(QString::fromUtf8("统计滤波（平均距离离群）"),
                                        PointCloudOutlierTool::Statistical);
        ui->m_outlierModeCombo->addItem(QString::fromUtf8("半径滤波（邻域点数不足）"),
                                        PointCloudOutlierTool::Radius);
    }
    else if (m_kind == Kind::Shape)
    {
        ui->m_shapeModeCombo->addItem(QString::fromUtf8("球"), PointCloudShapeFitTool::Sphere);
        ui->m_shapeModeCombo->addItem(QString::fromUtf8("圆柱"), PointCloudShapeFitTool::Cylinder);
        ui->m_shapeModeCombo->addItem(QString::fromUtf8("圆"), PointCloudShapeFitTool::Circle);
    }
    else if (m_kind == Kind::Section)
    {
        ui->m_sectionAxisCombo->addItem(QString::fromUtf8("X 轴"), 0);
        ui->m_sectionAxisCombo->addItem(QString::fromUtf8("Y 轴（XZ 截面）"), 1);
        ui->m_sectionAxisCombo->addItem(QString::fromUtf8("Z 轴（XY 截面）"), 2);
    }
}

void PointCloudToolWidget::setupRanges()
{
    auto setupDouble = [](QDoubleSpinBox* s, double lo, double hi, int decimals,
                          double step, const QString& suffix = QString())
    {
        if (!s)
            return;
        s->setRange(lo, hi);
        s->setDecimals(decimals);
        s->setSingleStep(step);
        if (!suffix.isEmpty())
            s->setSuffix(suffix);
    };
    auto setupInt = [](QSpinBox* s, int lo, int hi, int step)
    {
        if (!s)
            return;
        s->setRange(lo, hi);
        s->setSingleStep(step);
    };

    const QString m = QString::fromUtf8(" m");
    const QString deg = QString::fromUtf8(" °");

    // 变换
    for (QDoubleSpinBox* s : { ui->m_txSpin, ui->m_tySpin, ui->m_tzSpin })
        setupDouble(s, -10000.0, 10000.0, 4, 0.01, m);
    for (QDoubleSpinBox* s : { ui->m_rxSpin, ui->m_rySpin, ui->m_rzSpin })
        setupDouble(s, -360.0, 360.0, 2, 5.0, deg);
    // 体素
    setupDouble(ui->m_leafSpin, 0.0001, 100.0, 4, 0.002, m);
    // 直通
    setupDouble(ui->m_minSpin, -10000.0, 10000.0, 4, 0.005, m);
    setupDouble(ui->m_maxSpin, -10000.0, 10000.0, 4, 0.005, m);
    // 离群点
    setupInt(ui->m_meanKSpin, 2, 1000, 1);
    setupDouble(ui->m_stddevSpin, 0.01, 100.0, 2, 0.1);
    setupDouble(ui->m_radiusSpin, 0.0001, 100.0, 4, 0.005, m);
    setupInt(ui->m_minNeighborsSpin, 1, 1000, 1);
    // 深度图
    setupDouble(ui->m_fxSpin, 1.0, 100000.0, 2, 10.0);
    setupDouble(ui->m_fySpin, 1.0, 100000.0, 2, 10.0);
    setupDouble(ui->m_cxSpin, 0.0, 100000.0, 2, 1.0);
    setupDouble(ui->m_cySpin, 0.0, 100000.0, 2, 1.0);
    setupDouble(ui->m_depthScaleSpin, 0.0001, 1000.0, 4, 0.1);
    setupDouble(ui->m_minDepthSpin, 0.0, 1000000.0, 2, 10.0);
    setupDouble(ui->m_maxDepthSpin, 0.0, 1000000.0, 2, 10.0);
    setupInt(ui->m_stepSpin, 1, 64, 1);
    // 高度图（点云转高度图）
    setupDouble(ui->m_resolutionSpin, 0.00001, 1.0, 5, 0.001, QString::fromUtf8(" m/px"));
    // 平面分割
    setupDouble(ui->m_planeSegThreshSpin, 0.0001, 10.0, 4, 0.001, m);
    setupInt(ui->m_planeSegIterSpin, 1, 100000, 100);
    // 欧氏聚类
    setupDouble(ui->m_clusterTolSpin, 0.0001, 100.0, 4, 0.001, m);
    setupInt(ui->m_clusterMinSpin, 1, 1000000, 1);
    setupInt(ui->m_clusterMaxSpin, 1, 1000000, 10);
    // 几何体拟合
    setupDouble(ui->m_shapeThreshSpin, 0.0001, 10.0, 4, 0.001, m);
    setupInt(ui->m_shapeIterSpin, 1, 100000, 100);
    setupDouble(ui->m_shapeMinRSpin, 0.0, 100.0, 4, 0.001, m);
    setupDouble(ui->m_shapeMaxRSpin, 0.0, 100.0, 4, 0.001, m);
    // 截面
    setupDouble(ui->m_sectionPosSpin, -10000.0, 10000.0, 4, 0.005, m);
    setupDouble(ui->m_sectionThickSpin, 0.0001, 100.0, 4, 0.001, m);
    // 配准
    setupDouble(ui->m_regLeafSpin, 0.0005, 1.0, 4, 0.001, m);
    setupDouble(ui->m_regNormalRSpin, 0.001, 10.0, 3, 0.001, m);
    setupDouble(ui->m_regFpfhRSpin, 0.001, 10.0, 3, 0.001, m);
    setupDouble(ui->m_regCorrDistSpin, 0.001, 10.0, 4, 0.001, m);
    setupInt(ui->m_regIterSpin, 100, 100000, 500);
    setupInt(ui->m_regIcpIterSpin, 1, 1000, 5);
    // 比对
    setupDouble(ui->m_compareThreshSpin, 0.0001, 100.0, 4, 0.001, m);
    // 高度计算
    setupDouble(ui->m_heightThreshSpin, 0.0001, 10.0, 4, 0.001, m);
    // 体积
    setupDouble(ui->m_volumeResSpin, 0.0001, 1.0, 5, 0.0005, m);
    setupDouble(ui->m_volumeThreshSpin, 0.0001, 10.0, 4, 0.001, m);
}

void PointCloudToolWidget::loadFromTool()
{
    m_updating = true;
    if (m_tool)
    {
        switch (m_kind)
        {
        case Kind::Source:
            ui->m_pathEdit->setText(vfpath::toRelative(QString::fromStdString(static_cast<PointCloudSourceTool*>(m_tool)->path())));
            break;
        case Kind::Save:
            ui->m_pathEdit->setText(vfpath::toRelative(QString::fromStdString(static_cast<PointCloudSaveTool*>(m_tool)->path())));
            break;
        case Kind::Transform:
        {
            auto* t = static_cast<PointCloudTransformTool*>(m_tool);
            ui->m_txSpin->setValue(t->tx());
            ui->m_tySpin->setValue(t->ty());
            ui->m_tzSpin->setValue(t->tz());
            ui->m_rxSpin->setValue(t->rx());
            ui->m_rySpin->setValue(t->ry());
            ui->m_rzSpin->setValue(t->rz());
            break;
        }
        case Kind::Voxel:
            ui->m_leafSpin->setValue(static_cast<PointCloudVoxelTool*>(m_tool)->leafSize());
            break;
        case Kind::Pass:
        {
            auto* t = static_cast<PointCloudPassThroughTool*>(m_tool);
            const int idx = ui->m_axisCombo->findData(t->axis());
            ui->m_axisCombo->setCurrentIndex(idx < 0 ? 0 : idx);
            ui->m_minSpin->setValue(t->minValue());
            ui->m_maxSpin->setValue(t->maxValue());
            ui->m_negativeCheck->setChecked(t->negative());
            break;
        }
        case Kind::Outlier:
        {
            auto* t = static_cast<PointCloudOutlierTool*>(m_tool);
            const int idx = ui->m_outlierModeCombo->findData(t->mode());
            ui->m_outlierModeCombo->setCurrentIndex(idx < 0 ? 0 : idx);
            ui->m_meanKSpin->setValue(t->meanK());
            ui->m_stddevSpin->setValue(t->stddev());
            ui->m_radiusSpin->setValue(t->radius());
            ui->m_minNeighborsSpin->setValue(t->minNeighbors());
            break;
        }
        case Kind::Depth:
        {
            auto* t = static_cast<DepthToCloudTool*>(m_tool);
            ui->m_fxSpin->setValue(t->fx());
            ui->m_fySpin->setValue(t->fy());
            ui->m_cxSpin->setValue(t->cx());
            ui->m_cySpin->setValue(t->cy());
            ui->m_depthScaleSpin->setValue(t->depthScaleMm());
            ui->m_minDepthSpin->setValue(t->minDepthMm());
            ui->m_maxDepthSpin->setValue(t->maxDepthMm());
            ui->m_stepSpin->setValue(t->step());
            break;
        }
        case Kind::Height:
        {
            auto* t = static_cast<CloudToHeightTool*>(m_tool);
            ui->m_resolutionSpin->setValue(t->resolution());
            break;
        }
        case Kind::PlaneSeg:
        {
            auto* t = static_cast<PointCloudPlaneSegmentTool*>(m_tool);
            ui->m_planeSegThreshSpin->setValue(t->distanceThreshold());
            ui->m_planeSegIterSpin->setValue(t->maxIterations());
            break;
        }
        case Kind::Cluster:
        {
            auto* t = static_cast<PointCloudClusterTool*>(m_tool);
            ui->m_clusterTolSpin->setValue(t->clusterTolerance());
            ui->m_clusterMinSpin->setValue(t->minClusterSize());
            ui->m_clusterMaxSpin->setValue(t->maxClusterSize());
            break;
        }
        case Kind::Shape:
        {
            auto* t = static_cast<PointCloudShapeFitTool*>(m_tool);
            const int idx = ui->m_shapeModeCombo->findData(t->mode());
            ui->m_shapeModeCombo->setCurrentIndex(idx < 0 ? 0 : idx);
            ui->m_shapeThreshSpin->setValue(t->distanceThreshold());
            ui->m_shapeIterSpin->setValue(t->maxIterations());
            ui->m_shapeMinRSpin->setValue(t->minRadius());
            ui->m_shapeMaxRSpin->setValue(t->maxRadius());
            break;
        }
        case Kind::Section:
        {
            auto* t = static_cast<PointCloudSectionTool*>(m_tool);
            const int idx = ui->m_sectionAxisCombo->findData(t->axis());
            ui->m_sectionAxisCombo->setCurrentIndex(idx < 0 ? 0 : idx);
            ui->m_sectionPosSpin->setValue(t->position());
            ui->m_sectionThickSpin->setValue(t->thickness());
            break;
        }
        case Kind::Registration:
        {
            auto* t = static_cast<PointCloudRegistrationTool*>(m_tool);
            ui->m_tplPathEdit->setText(vfpath::toRelative(QString::fromStdString(t->templatePath())));
            ui->m_regLeafSpin->setValue(t->leafSize());
            ui->m_regNormalRSpin->setValue(t->normalRadius());
            ui->m_regFpfhRSpin->setValue(t->fpfhRadius());
            ui->m_regCorrDistSpin->setValue(t->maxCorrespondenceDistance());
            ui->m_regIterSpin->setValue(t->maxIterations());
            ui->m_regIcpIterSpin->setValue(t->icpMaxIterations());
            break;
        }
        case Kind::Compare:
            ui->m_compareThreshSpin->setValue(static_cast<PointCloudCompareTool*>(m_tool)->threshold());
            break;
        case Kind::HeightCalc:
            ui->m_heightThreshSpin->setValue(static_cast<PointCloudHeightTool*>(m_tool)->distanceThreshold());
            break;
        case Kind::Volume:
        {
            auto* t = static_cast<PointCloudVolumeTool*>(m_tool);
            ui->m_volumeResSpin->setValue(t->gridResolution());
            ui->m_volumeThreshSpin->setValue(t->distanceThreshold());
            break;
        }
        default:
            break;
        }
    }
    m_updating = false;
}

void PointCloudToolWidget::applyFromWidgets()
{
    if (!m_tool)
        return;

    switch (m_kind)
    {
    case Kind::Transform:
    {
        auto* t = static_cast<PointCloudTransformTool*>(m_tool);
        t->setTx(ui->m_txSpin->value());
        t->setTy(ui->m_tySpin->value());
        t->setTz(ui->m_tzSpin->value());
        t->setRx(ui->m_rxSpin->value());
        t->setRy(ui->m_rySpin->value());
        t->setRz(ui->m_rzSpin->value());
        break;
    }
    case Kind::Voxel:
        static_cast<PointCloudVoxelTool*>(m_tool)->setLeafSize(ui->m_leafSpin->value());
        break;
    case Kind::Pass:
    {
        auto* t = static_cast<PointCloudPassThroughTool*>(m_tool);
        t->setAxis(ui->m_axisCombo->currentData().toInt());
        t->setMinValue(ui->m_minSpin->value());
        t->setMaxValue(ui->m_maxSpin->value());
        t->setNegative(ui->m_negativeCheck->isChecked());
        break;
    }
    case Kind::Outlier:
    {
        auto* t = static_cast<PointCloudOutlierTool*>(m_tool);
        t->setMode(ui->m_outlierModeCombo->currentData().toInt());
        t->setMeanK(ui->m_meanKSpin->value());
        t->setStddev(ui->m_stddevSpin->value());
        t->setRadius(ui->m_radiusSpin->value());
        t->setMinNeighbors(ui->m_minNeighborsSpin->value());
        break;
    }
    case Kind::Depth:
    {
        auto* t = static_cast<DepthToCloudTool*>(m_tool);
        t->setFx(ui->m_fxSpin->value());
        t->setFy(ui->m_fySpin->value());
        t->setCx(ui->m_cxSpin->value());
        t->setCy(ui->m_cySpin->value());
        t->setDepthScaleMm(ui->m_depthScaleSpin->value());
        t->setMinDepthMm(ui->m_minDepthSpin->value());
        t->setMaxDepthMm(ui->m_maxDepthSpin->value());
        t->setStep(ui->m_stepSpin->value());
        break;
    }
    case Kind::Height:
    {
        auto* t = static_cast<CloudToHeightTool*>(m_tool);
        t->setResolution(ui->m_resolutionSpin->value());
        break;
    }
    case Kind::PlaneSeg:
    {
        auto* t = static_cast<PointCloudPlaneSegmentTool*>(m_tool);
        t->setDistanceThreshold(ui->m_planeSegThreshSpin->value());
        t->setMaxIterations(ui->m_planeSegIterSpin->value());
        break;
    }
    case Kind::Cluster:
    {
        auto* t = static_cast<PointCloudClusterTool*>(m_tool);
        t->setClusterTolerance(ui->m_clusterTolSpin->value());
        t->setMinClusterSize(ui->m_clusterMinSpin->value());
        t->setMaxClusterSize(ui->m_clusterMaxSpin->value());
        break;
    }
    case Kind::Shape:
    {
        auto* t = static_cast<PointCloudShapeFitTool*>(m_tool);
        t->setMode(ui->m_shapeModeCombo->currentData().toInt());
        t->setDistanceThreshold(ui->m_shapeThreshSpin->value());
        t->setMaxIterations(ui->m_shapeIterSpin->value());
        t->setMinRadius(ui->m_shapeMinRSpin->value());
        t->setMaxRadius(ui->m_shapeMaxRSpin->value());
        break;
    }
    case Kind::Section:
    {
        auto* t = static_cast<PointCloudSectionTool*>(m_tool);
        t->setAxis(ui->m_sectionAxisCombo->currentData().toInt());
        t->setPosition(ui->m_sectionPosSpin->value());
        t->setThickness(ui->m_sectionThickSpin->value());
        break;
    }
    case Kind::Registration:
    {
        auto* t = static_cast<PointCloudRegistrationTool*>(m_tool);
        t->setTemplatePath(vfpath::toAbsolute(ui->m_tplPathEdit->text()).toStdString());
        t->setLeafSize(ui->m_regLeafSpin->value());
        t->setNormalRadius(ui->m_regNormalRSpin->value());
        t->setFpfhRadius(ui->m_regFpfhRSpin->value());
        t->setMaxCorrespondenceDistance(ui->m_regCorrDistSpin->value());
        t->setMaxIterations(ui->m_regIterSpin->value());
        t->setIcpMaxIterations(ui->m_regIcpIterSpin->value());
        break;
    }
    case Kind::Compare:
        static_cast<PointCloudCompareTool*>(m_tool)->setThreshold(ui->m_compareThreshSpin->value());
        break;
    case Kind::HeightCalc:
        static_cast<PointCloudHeightTool*>(m_tool)->setDistanceThreshold(ui->m_heightThreshSpin->value());
        break;
    case Kind::Volume:
    {
        auto* t = static_cast<PointCloudVolumeTool*>(m_tool);
        t->setGridResolution(ui->m_volumeResSpin->value());
        t->setDistanceThreshold(ui->m_volumeThreshSpin->value());
        break;
    }
    default:
        break;
    }
}

void PointCloudToolWidget::bindSignals()
{
    connect(ui->m_runBtn, &QPushButton::clicked, this, [this]() { run(); });

    if (m_kind == Kind::Source || m_kind == Kind::Save)
    {
        connect(ui->m_browseBtn, &QPushButton::clicked, this, [this]() { browsePath(); });
        connect(ui->m_pathEdit, &QLineEdit::editingFinished, this, [this]() {
            if (m_updating)
                return;
            applyPath(m_kind == Kind::Source);
        });
        return;
    }
    if (m_kind == Kind::Registration)
    {
        connect(ui->m_tplBrowseBtn, &QPushButton::clicked, this, [this]() { browsePath(); });
        connect(ui->m_tplPathEdit, &QLineEdit::editingFinished, this, [this]() {
            if (m_updating)
                return;
            applyPath(true);
        });
    }
    if (m_kind == Kind::Merge || m_kind == Kind::PlaneFit || m_kind == Kind::LineFit ||
        m_kind == Kind::Distance || m_kind == Kind::Angle || m_kind == Kind::Caliper3D ||
        m_kind == Kind::Unknown)
        return;

    const auto onDouble = [this](double) {
        if (m_updating)
            return;
        applyFromWidgets();
        autoRunIfReady();
    };
    const auto onInt = [this](int) {
        if (m_updating)
            return;
        applyFromWidgets();
        autoRunIfReady();
    };
    const auto onCombo = [this](int) {
        if (m_updating)
            return;
        applyFromWidgets();
        autoRunIfReady();
    };

    switch (m_kind)
    {
    case Kind::Transform:
        for (QDoubleSpinBox* s : { ui->m_txSpin, ui->m_tySpin, ui->m_tzSpin,
                                  ui->m_rxSpin, ui->m_rySpin, ui->m_rzSpin })
            connect(s, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onDouble);
        break;
    case Kind::Voxel:
        connect(ui->m_leafSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onDouble);
        break;
    case Kind::Pass:
        connect(ui->m_axisCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, onCombo);
        connect(ui->m_minSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onDouble);
        connect(ui->m_maxSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onDouble);
        connect(ui->m_negativeCheck, &QCheckBox::toggled, this, [this](bool) {
            if (m_updating)
                return;
            applyFromWidgets();
            autoRunIfReady();
        });
        break;
    case Kind::Outlier:
        connect(ui->m_outlierModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
                if (m_updating)
                    return;
                updateOutlierEnable();
                applyFromWidgets();
                autoRunIfReady();
            });
        connect(ui->m_meanKSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, onInt);
        connect(ui->m_minNeighborsSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, onInt);
        connect(ui->m_stddevSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onDouble);
        connect(ui->m_radiusSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onDouble);
        break;
    case Kind::Depth:
        for (QDoubleSpinBox* s : { ui->m_fxSpin, ui->m_fySpin, ui->m_cxSpin, ui->m_cySpin,
                                  ui->m_depthScaleSpin, ui->m_minDepthSpin, ui->m_maxDepthSpin })
            connect(s, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onDouble);
        connect(ui->m_stepSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, onInt);
        break;
    case Kind::Height:
        for (QDoubleSpinBox* s : { ui->m_resolutionSpin })
            connect(s, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onDouble);
        break;
    case Kind::PlaneSeg:
        connect(ui->m_planeSegThreshSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onDouble);
        connect(ui->m_planeSegIterSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, onInt);
        break;
    case Kind::Cluster:
        connect(ui->m_clusterTolSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onDouble);
        connect(ui->m_clusterMinSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, onInt);
        connect(ui->m_clusterMaxSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, onInt);
        break;
    case Kind::Shape:
        connect(ui->m_shapeModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, onCombo);
        for (QDoubleSpinBox* s : { ui->m_shapeThreshSpin, ui->m_shapeMinRSpin, ui->m_shapeMaxRSpin })
            connect(s, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onDouble);
        connect(ui->m_shapeIterSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, onInt);
        break;
    case Kind::Section:
        connect(ui->m_sectionAxisCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, onCombo);
        connect(ui->m_sectionPosSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onDouble);
        connect(ui->m_sectionThickSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onDouble);
        break;
    case Kind::Registration:
        for (QDoubleSpinBox* s : { ui->m_regLeafSpin, ui->m_regNormalRSpin, ui->m_regFpfhRSpin,
                                  ui->m_regCorrDistSpin })
            connect(s, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onDouble);
        connect(ui->m_regIterSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, onInt);
        connect(ui->m_regIcpIterSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, onInt);
        break;
    case Kind::Compare:
        connect(ui->m_compareThreshSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onDouble);
        break;
    case Kind::HeightCalc:
        connect(ui->m_heightThreshSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onDouble);
        break;
    case Kind::Volume:
        connect(ui->m_volumeResSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onDouble);
        connect(ui->m_volumeThreshSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onDouble);
        break;
    default:
        break;
    }
}

void PointCloudToolWidget::updateOutlierEnable()
{
    if (m_kind != Kind::Outlier)
        return;
    const bool statistical = ui->m_outlierModeCombo->currentData().toInt() == PointCloudOutlierTool::Statistical;
    ui->m_meanKSpin->setEnabled(statistical);
    ui->m_stddevSpin->setEnabled(statistical);
    ui->m_radiusSpin->setEnabled(!statistical);
    ui->m_minNeighborsSpin->setEnabled(!statistical);
    ui->m_outlierHint->setText(statistical
        ? QString::fromUtf8("统计滤波：计算每点到 K 个近邻的平均距离，超过 全局均值 + 倍数×标准差 的点视为离群并剔除。")
        : QString::fromUtf8("半径滤波：搜索半径内邻居数少于「最少邻域点数」的点视为离群并剔除。"));
}

void PointCloudToolWidget::browsePath()
{
    const QString filter = QString::fromUtf8("点云文件 (*.pcd *.ply *.xyz *.txt);;所有文件 (*)");
    QLineEdit* edit = (m_kind == Kind::Registration) ? ui->m_tplPathEdit : ui->m_pathEdit;
    // 对话框起始位置按「软件目录 + 相对路径」展开后的实际路径给
    const QString initial = vfpath::toAbsolute(edit->text());
    QString path;
    if (m_kind == Kind::Save)
        path = QFileDialog::getSaveFileName(this, QString::fromUtf8("保存点云"), initial, filter);
    else if (m_kind == Kind::Registration)
        path = QFileDialog::getOpenFileName(this, QString::fromUtf8("选择模板点云"), initial, filter);
    else
        path = QFileDialog::getOpenFileName(this, QString::fromUtf8("选择点云文件"), initial, filter);
    if (path.isEmpty())
        return;
    edit->setText(vfpath::toRelative(path));
    applyPath(m_kind == Kind::Source || m_kind == Kind::Registration);
}

void PointCloudToolWidget::applyPath(bool autoRun)
{
    if (!m_tool)
        return;
    // UI 层拼接：相对路径按软件所在目录拼成绝对路径后交给工具本体读取/保存
    const std::string path = vfpath::toAbsolute(ui->m_pathEdit->text()).toStdString();
    if (m_kind == Kind::Source)
        static_cast<PointCloudSourceTool*>(m_tool)->setPath(path);
    else if (m_kind == Kind::Save)
        static_cast<PointCloudSaveTool*>(m_tool)->setPath(path);
    else if (m_kind == Kind::Registration)
        static_cast<PointCloudRegistrationTool*>(m_tool)->setTemplatePath(vfpath::toAbsolute(ui->m_tplPathEdit->text()).toStdString());

    if (autoRun)
        autoRunIfReady();
}

void PointCloudToolWidget::setHost(IToolEditorHost* host)
{
    m_host = host;
    ui->m_runBtn->setEnabled(m_host != nullptr);
    if (!m_host)
    {
        showStatus(QString::fromUtf8("未连接流程"));
        return;
    }
    if (!m_host->inputsReady())
        showStatus(QString::fromUtf8("上游无数据：先运行任务，或点「执行」尝试执行上游链路"));
    else
        showStatus(QString::fromUtf8("就绪"));
    refreshSummary();
    updateDisplay();
    // 读取工具对齐 VisionPro 文件工具：打开面板即按当前路径读取并在 3D 视窗显示
    if (m_kind == Kind::Source && !ui->m_pathEdit->text().trimmed().isEmpty())
        run();
}

void PointCloudToolWidget::setReadOnly(bool readOnly)
{
    // 对齐 2D 面板：只禁「设置」页（参数与图形），结果页、终端页仍可查看
    if (m_settingsPage)
        m_settingsPage->setEnabled(!readOnly);
    else
        setEnabled(!readOnly);
}

void PointCloudToolWidget::showStatus(const QString& text, bool error)
{
    ui->m_status->setText(text);
    ui->m_status->setStyleSheet(error ? QStringLiteral("color:#c0392b;") : QStringLiteral("color:#666;"));
}

void PointCloudToolWidget::autoRunIfReady()
{
    if (!m_host || !m_host->inputsReady())
        return;
    run();
}

void PointCloudToolWidget::run()
{
    if (!m_host)
    {
        showStatus(QString::fromUtf8("未连接流程，无法执行"), true);
        return;
    }

    showStatus(QString::fromUtf8("执行中..."));
    QApplication::setOverrideCursor(Qt::WaitCursor);
    ToolResult r = m_host->runOnce();
    if (r == ToolResult::ToolError && !m_host->inputsReady())
    {
        if (m_host->runUpstream() == ToolResult::ToolOk)
            r = m_host->runOnce();
    }
    QApplication::restoreOverrideCursor();

    if (r == ToolResult::ToolOk)
    {
        showStatus(QString::fromUtf8("执行完成"));
        refreshSummary();
        updateDisplay();
    }
    else
    {
        QString why;
        if (auto* base = dynamic_cast<PointCloudToolBase*>(m_tool))
            why = QString::fromStdString(base->lastError());
        if (why.isEmpty())
            why = QString::fromStdString(m_host->lastError());
        if (why.isEmpty())
            why = QString::fromUtf8("执行失败");
        showStatus(why, true);
    }
}

void PointCloudToolWidget::refreshSummary()
{
    if (!m_host || !m_tool)
        return;

    std::vector<FTerminal> ports;
    m_tool->GetTerminals(ports);

    QStringList parts;
    for (const FTerminal& p : ports)
    {
        if (p.isInput)
            continue;
        NodeData data;
        if (!m_host->fetchOutput(p.name, &data))
            continue;
        QString text;
        if (const auto* cloud = std::any_cast<FPointCloudPtr>(&data))
        {
            text = (!cloud || (*cloud)->empty())
                       ? QString::fromUtf8("空点云")
                       : QString::fromUtf8("%1 点").arg(qulonglong((*cloud)->size()));
        }
        else if (const auto* img = std::any_cast<cv::Mat>(&data))
        {
            text = img->empty() ? QString::fromUtf8("空图像")
                                : QString::fromUtf8("%1×%2").arg(img->cols).arg(img->rows);
        }
        else if (const auto* i = std::any_cast<int>(&data))
        {
            text = QString::number(*i);
        }
        else if (const auto* d = std::any_cast<double>(&data))
        {
            text = QString::number(*d, 'f', 4);
        }
        else if (const auto* b = std::any_cast<bool>(&data))
        {
            text = *b ? QStringLiteral("true") : QStringLiteral("false");
        }
        else if (const auto* s = std::any_cast<std::string>(&data))
        {
            text = QString::fromStdString(*s);
        }
        else
        {
            continue;
        }
        parts << QStringLiteral("%1: %2").arg(QString::fromStdString(p.name), text);
    }

    ui->m_summary->setText(parts.isEmpty() ? QString::fromUtf8("（尚无输出）")
                                           : parts.join(QStringLiteral("    ")));

    refreshResultTable();
    refreshTerminalPage();
}

void PointCloudToolWidget::refreshRecordCombo()
{
    if (!ui->m_recordCombo)
        return;
    if (!m_tool)
    {
        ui->m_recordCombo->blockSignals(true);
        ui->m_recordCombo->clear();
        ui->m_recordCombo->blockSignals(false);
        return;
    }

    struct Rec
    {
        QString pin;
        bool    isInput;
        bool    isCloud;
    };
    std::vector<Rec> recs;
    std::vector<FTerminal> ports;
    m_tool->GetTerminals(ports);
    for (int pass = 0; pass < 2; ++pass) // 输出在前，输入在后
    {
        for (const FTerminal& p : ports)
        {
            if (p.isInput != (pass == 1))
                continue;
            if (p.type != PinType::PointCloud && p.type != PinType::Image)
                continue;
            recs.push_back({ QString::fromStdString(p.name), p.isInput, p.type == PinType::PointCloud });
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

    const int n = static_cast<int>(recs.size());
    auto findRec = [&](const QString& pin, bool isInput) -> int {
        for (int i = 0; i < n; ++i)
            if (recs[i].pin == pin && recs[i].isInput == isInput)
                return i;
        return -1;
    };
    auto hasCloud = [this](const Rec& r) -> bool {
        NodeData d;
        const bool ok = m_host && (r.isInput ? m_host->fetchInput(r.pin.toStdString(), &d)
                                              : m_host->fetchOutput(r.pin.toStdString(), &d));
        if (!ok)
            return false;
        const auto* c = std::any_cast<FPointCloudPtr>(&d);
        return c && *c && !(*c)->empty();
    };
    auto hasImage = [this](const Rec& r) -> bool {
        NodeData d;
        const bool ok = m_host && (r.isInput ? m_host->fetchInput(r.pin.toStdString(), &d)
                                              : m_host->fetchOutput(r.pin.toStdString(), &d));
        if (!ok)
            return false;
        const auto* m = std::any_cast<cv::Mat>(&d);
        return m && !m->empty();
    };
    // 第一条有数据的图像记录（3D 工具已不再输出伪彩图，图像记录只剩高度图等数据输出）
    auto firstImage = [&](bool isInput, bool requireData) -> int {
        for (int i = 0; i < n; ++i)
        {
            if (recs[i].isInput != isInput || recs[i].isCloud)
                continue;
            if (requireData && !hasImage(recs[i]))
                continue;
            return i;
        }
        return -1;
    };
    auto firstCloud = [&](bool isInput, bool requireData) -> int {
        for (int i = 0; i < n; ++i)
            if (recs[i].isInput == isInput && recs[i].isCloud &&
                (!requireData || hasCloud(recs[i])))
                return i;
        return -1;
    };

    int pick = -1;
    if (m_recordUserChosen)
        pick = findRec(prevPin, prevInput);
    if (pick < 0)
    {
        // 默认记录优先级：输出点云 → 输入点云 → 输出图像（高度图等）→ 输入图像
        pick = firstCloud(false, true);
        if (pick < 0) pick = firstCloud(true, true);
        if (pick < 0) pick = firstImage(false, true);
        if (pick < 0) pick = firstImage(true, true);
        // 全部暂无数据：退回第一条输出记录（其次第一条记录）
        if (pick < 0)
            for (int i = 0; i < n; ++i)
                if (!recs[i].isInput) { pick = i; break; }
        if (pick < 0 && n > 0)
            pick = 0;
    }
    if (pick >= 0)
        ui->m_recordCombo->setCurrentIndex(pick);
    ui->m_recordCombo->blockSignals(false);
}

void PointCloudToolWidget::updateDisplay()
{
    if (!m_host || !m_tool)
        return;

    refreshRecordCombo();

    FPointCloudPtr showCloud;
    cv::Mat showImg;
    const int idx = ui->m_recordCombo->currentIndex();
    if (idx >= 0)
    {
        const QString pin = ui->m_recordCombo->itemData(idx).toString();
        const bool isInput = ui->m_recordCombo->itemData(idx, Qt::UserRole + 1).toBool();
        NodeData data;
        const bool ok = isInput ? m_host->fetchInput(pin.toStdString(), &data)
                                : m_host->fetchOutput(pin.toStdString(), &data);
        if (ok)
        {
            if (const auto* cp = std::any_cast<FPointCloudPtr>(&data))
            {
                if (cp && *cp && !(*cp)->empty())
                    showCloud = *cp;
            }
            else if (const auto* m = std::any_cast<cv::Mat>(&data))
            {
                if (m && !m->empty())
                    showImg = *m;
            }
        }
    }

    if (showCloud)
    {
        ui->m_displayStack->setCurrentWidget(ui->m_cloudView);
        // 颜色模式沿用界面显示偏好（默认「原始颜色」：无原色点云自动回退高度色带），不被切记录覆盖
        ui->m_cloudView->setCloud(showCloud);
        if (m_kind == Kind::Registration)
            static_cast<PointCloudRegistrationTool*>(m_tool)->alignBoxToCloud(*showCloud);
        sync3DGraphics();

        // 3D 图形叠加：几何体拟合画出中心点（圆柱/圆再画轴线）
        CloudGraphics g;
        if (m_kind == Kind::Shape)
        {
            auto fetchD = [this](const char* name, double& v) -> bool {
                NodeData d;
                if (!m_host->fetchOutput(name, &d))
                    return false;
                if (const double* x = std::any_cast<double>(&d))
                {
                    v = *x;
                    return true;
                }
                return false;
            };
            double cx = 0, cy = 0, cz = 0, r = 0, ax = 0, ay = 0, az = 0;
            if (fetchD("CenterX", cx) && fetchD("CenterY", cy) && fetchD("CenterZ", cz))
            {
                const QVector3D center(static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cz));
                CloudGraphics::Marker mk;
                mk.pos = center;
                mk.size = 10.0f;
                g.markers.append(mk);

                const auto* sf = static_cast<const PointCloudShapeFitTool*>(m_tool);
                if (sf->mode() != PointCloudShapeFitTool::Sphere &&
                    fetchD("AxisX", ax) && fetchD("AxisY", ay) && fetchD("AxisZ", az))
                {
                    QVector3D axis(static_cast<float>(ax), static_cast<float>(ay), static_cast<float>(az));
                    if (axis.lengthSquared() > 1e-12f)
                    {
                        axis.normalize();
                        const float len = (fetchD("Radius", r) && r > 0.0)
                                              ? static_cast<float>(r) * 1.8f
                                              : 0.03f;
                        CloudGraphics::Segment seg;
                        seg.a = center - axis * len;
                        seg.b = center + axis * len;
                        g.segments.append(seg);
                    }
                }
            }
        }
        ui->m_cloudView->setGraphics(g);
    }
    else if (!showImg.empty())
    {
        ui->m_displayStack->setCurrentWidget(ui->m_imageView);
        ui->m_imageView->setImage(matToQImage(showImg));
        ui->m_imageView->fitToWindow();
    }
    else
    {
        ui->m_cloudView->clear();
        ui->m_cloudView->setGraphics(CloudGraphics());
        ui->m_imageView->clearImage();
    }
}

void PointCloudToolWidget::sync3DGraphics()
{
    if (!m_tool)
        return;
    std::vector<Frame3DGraphicBase*> edit, res;
    for (int i = 0; i < m_tool->get3DGraphicCount(); ++i)
        if (auto* g = m_tool->get3DGraphicBase(i))
            edit.push_back(g);
    for (int i = 0; i < m_tool->get3DResultGraphicCount(); ++i)
        if (auto* g = m_tool->get3DResultGraphicBase(i))
            res.push_back(g);
    ui->m_cloudView->setShapes3D(edit, res);
    ui->m_cloudView->setEdit3DEnabled(!edit.empty());
    if (m_graphicBox && m_kind != Kind::Registration)
        m_graphicBox->setVisible(!edit.empty());
    if (m_graphicPage)
    {
        if (!edit.empty())
        {
            m_graphicPage->setSupportedTypes({ edit.front()->typeName() });
            const int sel = ui->m_cloudView->canvas() ? ui->m_cloudView->canvas()->selected3DShape() : 0;
            m_graphicPage->setGraphics3D(edit, sel < 0 ? 0 : sel);
        }
        else
        {
            m_graphicPage->setGraphics3D({}, -1);
        }
    }
}

// ---------------------------------------------------------------------------
// 按 typeId 把统一面板注册给 FramePointTools 的全部工具
// ---------------------------------------------------------------------------
namespace
{
const bool vf_reg_pointtools_editors = []
{
    bool ok = true;
    ok &= vfplugin::addToolEditor<PointCloudSourceTool, PointCloudToolWidget>("PointCloudSourceTool");
    ok &= vfplugin::addToolEditor<PointCloudSaveTool, PointCloudToolWidget>("PointCloudSaveTool");
    ok &= vfplugin::addToolEditor<PointCloudTransformTool, PointCloudToolWidget>("PointCloudTransformTool");
    ok &= vfplugin::addToolEditor<PointCloudMergeTool, PointCloudToolWidget>("PointCloudMergeTool");
    ok &= vfplugin::addToolEditor<PointCloudVoxelTool, PointCloudToolWidget>("PointCloudVoxelTool");
    ok &= vfplugin::addToolEditor<PointCloudPassThroughTool, PointCloudToolWidget>("PointCloudPassThroughTool");
    ok &= vfplugin::addToolEditor<PointCloudOutlierTool, PointCloudToolWidget>("PointCloudOutlierTool");
    ok &= vfplugin::addToolEditor<DepthToCloudTool, PointCloudToolWidget>("DepthToCloudTool");
    ok &= vfplugin::addToolEditor<CloudToHeightTool, PointCloudToolWidget>("CloudToHeightTool");
    ok &= vfplugin::addToolEditor<PointCloudPlaneSegmentTool, PointCloudToolWidget>("PointCloudPlaneSegmentTool");
    ok &= vfplugin::addToolEditor<PointCloudPlaneFitTool, PointCloudToolWidget>("PointCloudPlaneFitTool");
    ok &= vfplugin::addToolEditor<PointCloudClusterTool, PointCloudToolWidget>("PointCloudClusterTool");
    ok &= vfplugin::addToolEditor<PointCloudShapeFitTool, PointCloudToolWidget>("PointCloudShapeFitTool");
    ok &= vfplugin::addToolEditor<PointCloudLineFitTool, PointCloudToolWidget>("PointCloudLineFitTool");
    ok &= vfplugin::addToolEditor<PointCloudSectionTool, PointCloudToolWidget>("PointCloudSectionTool");
    ok &= vfplugin::addToolEditor<PointCloudRegistrationTool, PointCloudToolWidget>("PointCloudRegistrationTool");
    ok &= vfplugin::addToolEditor<PointCloudLineCaliperTool, PointCloudToolWidget>("PointCloudLineCaliperTool");
    ok &= vfplugin::addToolEditor<PointCloudCompareTool, PointCloudToolWidget>("PointCloudCompareTool");
    ok &= vfplugin::addToolEditor<PointCloudHeightTool, PointCloudToolWidget>("PointCloudHeightTool");
    ok &= vfplugin::addToolEditor<PointCloudVolumeTool, PointCloudToolWidget>("PointCloudVolumeTool");
    ok &= vfplugin::addToolEditor<PointCloudDistanceTool, PointCloudToolWidget>("PointCloudDistanceTool");
    ok &= vfplugin::addToolEditor<PointCloudAngleTool, PointCloudToolWidget>("PointCloudAngleTool");
    return ok;
}();
} // namespace
