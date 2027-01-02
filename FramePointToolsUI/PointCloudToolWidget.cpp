#include "PointCloudToolWidget.h"
#include "Plane3D.h"
#include "ui_PointCloudToolWidget.h"
#include "VisionProSkin.h"

#include "PointCloudToolBase.h"
#include "PointCloud.h"
#include "RangeImage.h"       // 5 主工具主输入 InputImage 是 RangeImage（toPointCloud 为内联，不链接工具 DLL）
#include "PointCloudView.h"
#include "ImageViewWidget.h"
#include "CloudGraphics.h"
#include "VtkCloudView.h"
#include "GraphicPropertyPage.h"
#include "TerminalPicker.h"   // 终端树（与 2D 面板/节点右键共用同一对话框）
#include "RecordStore.h"      // 记录库（批次 D：记录下拉/显示取值同源）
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
#include "PointCloudToRangeTool.h"
#include "DepthImageSourceTool.h"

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
#include <QTabWidget>
#include <QTableWidget>
#include <QGroupBox>
#include <QTableWidgetItem>
#include <QVector3D>
#include <QSpinBox>
#include <QScrollArea>
#include <QSplitter>
#include <QStringList>

#include <opencv2/core.hpp>
#include <algorithm>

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
    connect(ui->m_cloudView->canvas(), &VtkCloudView::shape3DEdited, this, [this](int) {
        showStatus(QString::fromUtf8("3D 图形已更新（执行时按新图形计算）"));
        if (m_graphicPage)
            m_graphicPage->refreshValues();
        syncGeometryFieldsFromTool();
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
        this, [this](int) {
            m_recordUserChosen = true;
            // 会话级当前记录：主显示窗口随之高亮同一 path（同 path 即同 FRecordPtr）
            const QString path = currentRecordPath();
            if (!path.isEmpty())
                RecordStore::instance().setCurrentPath(path.toStdString());
        });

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

    buildDynamicPages();
    setupPages();
    setupRanges();
    loadFromTool();
    bindSignals();
    updateOutlierEnable();
    updateDynEnable();
    setupUnifiedLayout();

    // 记录库监听：预览提交/回滚、运行刷新时同步本面板显示
    RecordStore::instance().addListener(this);
}

PointCloudToolWidget::~PointCloudToolWidget()
{
    RecordStore::instance().removeListener(this);
    delete ui;
}

QString PointCloudToolWidget::currentRecordPath() const
{
    if (!ui->m_recordCombo)
        return QString();
    const int idx = ui->m_recordCombo->currentIndex();
    if (idx < 0)
        return QString();
    return ui->m_recordCombo->itemData(idx, Qt::UserRole + 2).toString();
}

void PointCloudToolWidget::recordUpdated(const std::string& path)
{
    // 只有「当前显示的这条记录」被刷新才重画（其余与本面板无关）
    if (QString::fromStdString(path) == currentRecordPath())
        updateDisplay();
}

void PointCloudToolWidget::storeReset()
{
    if (!m_host || !m_tool)
        return;
    updateDisplay();
}

void PointCloudToolWidget::currentPathChanged(const std::string& path)
{
    // 主显示 / 其它处改选了记录 → 本面板高亮同一 path（同 path 即同 FRecordPtr）
    if (!ui->m_recordCombo)
        return;
    const QString want = QString::fromStdString(path);
    if (want.isEmpty() || want == currentRecordPath())
        return;
    for (int i = 0; i < ui->m_recordCombo->count(); ++i)
    {
        if (ui->m_recordCombo->itemData(i, Qt::UserRole + 2).toString() != want)
            continue;
        m_recordUserChosen = true;
        ui->m_recordCombo->blockSignals(true);
        ui->m_recordCombo->setCurrentIndex(i);
        ui->m_recordCombo->blockSignals(false);
        updateDisplay();
        return;
    }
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
    if (toolName == "PointCloudToRangeTool") return Kind::RangeConvert;
    if (toolName == "DepthImageSourceTool") return Kind::DepthSource;
    return Kind::Unknown;
}

// ---------------------------------------------------------------------------
// 3D 模板匹配面板：与 2D 模板匹配一致的页签布局（终端 / 配准参数 / 模板框 / 结果）
// ---------------------------------------------------------------------------
namespace {

// 取某终端的当前显示值（批次 D）：记录（RecordStore）优先，取不到再回落宿主 fetch。
// path = 「块名.节点标题.终端名」；空表示宿主没给出路径（老宿主）→ 直接用 fetch。
bool fetchDisplayValue(IToolEditorHost* host, const QString& path, const QString& pin,
                       bool isInput, NodeData* out)
{
    if (!out)
        return false;
    if (!path.isEmpty())
    {
        if (FRecordPtr rec = RecordStore::instance().find(path.toStdString()))
        {
            if (rec->value.has_value())
            {
                *out = rec->value;
                return true;
            }
        }
    }
    if (!host)
        return false;
    return isInput ? host->fetchInput(pin.toStdString(), out)
                   : host->fetchOutput(pin.toStdString(), out);
}

QString regPinTypeName(PinType t)
{    switch (t)
    {
    case PinType::Image:      return QStringLiteral("Image");
    case PinType::Bool:       return QStringLiteral("Bool");
    case PinType::Int:        return QStringLiteral("Int");
    case PinType::Double:     return QStringLiteral("Double");
    case PinType::String:     return QStringLiteral("String");
    case PinType::PointCloud: return QStringLiteral("PointCloud");
    case PinType::Plane:  return QStringLiteral("Plane");
    case PinType::RangeImage: return QStringLiteral("RangeImage");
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
    case PinType::Plane:      return QColor(0x2f, 0x9e, 0x8f);
    case PinType::RangeImage: return QColor(0xc9, 0x7a, 0x3d);
    case PinType::Any:
    default:                  return QColor(0x99, 0x99, 0x99);
    }
}

// 深度图摘要（终端/结果页显示用）：未标定必须显式标出，否则用户看不出为何预览不了点云
QString rangeImageText(const FRangeImagePtr& r)
{
    if (!r || r->empty())
        return QString::fromUtf8("空深度图");
    size_t valid = 0;
    for (float d : r->depth)
        if (d == d)
            ++valid;
    return QString::fromUtf8("%1×%2 深度图 · 有效 %3%4")
        .arg(r->width).arg(r->height).arg(qulonglong(valid))
        .arg(r->calibrated() ? QString() : QString::fromUtf8(" · 未标定"));
}

// 深度图 → 点云（内联 toPointCloud），供面板预览与取景用。
// 4M 像素上限：换算在 UI 线程执行，整幅超大深度图宁可只提示不预览。
bool rangeImageToCloud(const FRangeImagePtr& r, FPointCloudPtr* out, QString* why = nullptr)
{
    if (out)
        out->reset();
    if (!r || r->empty())
    {
        if (why)
            *why = QString::fromUtf8("深度图为空");
        return false;
    }
    if (static_cast<qint64>(r->width) * r->height > 4 * 1024 * 1024)
    {
        if (why)
            *why = QString::fromUtf8("深度图过大（%1×%2），暂不预览").arg(r->width).arg(r->height);
        return false;
    }
    FPointCloudPtr cloud;
    std::string err;
    if (!r->toPointCloud(&cloud, &err) || !cloud || cloud->empty())
    {
        if (why)
            *why = err.empty() ? QString::fromUtf8("深度图无有效像素") : QString::fromStdString(err);
        return false;
    }
    if (out)
        *out = cloud;
    return true;
}

// 终端取值 → 点云：点云终端直接取，深度图终端内联换算（未标定/过大/空 → 空指针）
FPointCloudPtr cloudFromNodeData(const NodeData& data, QString* why = nullptr)
{
    if (const auto* c = std::any_cast<FPointCloudPtr>(&data))
        return c ? *c : FPointCloudPtr();
    if (const auto* r = std::any_cast<FRangeImagePtr>(&data))
    {
        FPointCloudPtr cloud;
        rangeImageToCloud(r ? *r : FRangeImagePtr(), &cloud, why);
        return cloud;
    }
    return FPointCloudPtr();
}

// 5 主工具主输入：先 InputImage（深度图，内联换算点云），没有再回落 InputCloud（点云直连）
FPointCloudPtr fetchMainInputCloud(IToolEditorHost* host, QString* why = nullptr)
{
    if (!host)
        return FPointCloudPtr();
    NodeData d;
    if (host->fetchInput("InputImage", &d))
    {
        FPointCloudPtr cloud = cloudFromNodeData(d, why);
        if (cloud && !cloud->empty())
            return cloud;
    }
    if (host->fetchInput("InputCloud", &d))
    {
        FPointCloudPtr cloud = cloudFromNodeData(d);
        if (cloud && !cloud->empty())
            return cloud;
    }
    return FPointCloudPtr();
}

QString regFormatValue(const NodeData& data)
{
    if (const auto* c = std::any_cast<FPointCloudPtr>(&data))
        return (!c || !*c || (*c)->empty()) ? QString::fromUtf8("空点云")
                                            : QString::fromUtf8("%1 点").arg(qulonglong((*c)->size()));
    if (const auto* r = std::any_cast<FRangeImagePtr>(&data))
        return rangeImageText(r ? *r : FRangeImagePtr());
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

// ---------------------------------------------------------------------------
// 动态参数页：对齐 VP 9.5 后新增的参数较多，直接在代码里构建表单（QScrollArea 防溢出）
// ---------------------------------------------------------------------------
namespace {
constexpr double kVpPi = 3.14159265358979323846;

QString opStatusName(int st)
{
    switch (st)
    {
    case PointCloudSectionTool::StatusPassed: return QString::fromUtf8("通过");
    case PointCloudSectionTool::StatusFailedTolerance: return QString::fromUtf8("超出公差");
    case PointCloudSectionTool::StatusFeatureNotComputed: return QString::fromUtf8("特征未计算");
    case PointCloudSectionTool::StatusFeatureNotExtracted: return QString::fromUtf8("特征未提取");
    case PointCloudSectionTool::StatusFailedToMeasure: return QString::fromUtf8("测量失败");
    case PointCloudSectionTool::StatusInputFeatureMissing: return QString::fromUtf8("输入特征缺失");
    case PointCloudSectionTool::StatusNotRun:
    default: return QString::fromUtf8("未运行");
    }
}

QString opResultText(int type, const PointCloudSectionTool::OpResult* r)
{
    if (!r || r->status != PointCloudSectionTool::StatusPassed)
        return QStringLiteral("—");
    switch (PointCloudSectionTool::operatorOutputType(type))
    {
    case PointCloudSectionTool::OutputPoint:
        return QString::fromUtf8("(%1, %2)").arg(r->point.x, 0, 'f', 4).arg(r->point.y, 0, 'f', 4);
    case PointCloudSectionTool::OutputLineSegment:
        if (type == PointCloudSectionTool::OpExtractLineSegment)
            return QString::fromUtf8("rmse=%1  angle=%2°  (%3, %4)-(%5, %6)")
                .arg(r->line.rmse, 0, 'f', 5)
                .arg(r->line.angle * 180.0 / kVpPi, 0, 'f', 2)
                .arg(r->line.x1, 0, 'f', 4).arg(r->line.y1, 0, 'f', 4)
                .arg(r->line.x2, 0, 'f', 4).arg(r->line.y2, 0, 'f', 4);
        return QString::fromUtf8("angle=%1°").arg(r->line.angle * 180.0 / kVpPi, 0, 'f', 2);
    case PointCloudSectionTool::OutputCircle:
        return QString::fromUtf8("r=%1  center=(%2, %3)  rms=%4")
            .arg(r->circle.r, 0, 'f', 4).arg(r->circle.cx, 0, 'f', 4)
            .arg(r->circle.cy, 0, 'f', 4).arg(r->circle.rms, 0, 'f', 5);
    case PointCloudSectionTool::OutputAreaResult:
        return QString::fromUtf8("area=%1").arg(r->area.area, 0, 'f', 6);
    case PointCloudSectionTool::OutputAngle:
        return QString::fromUtf8("%1 rad (%2°)")
            .arg(r->value, 0, 'f', 5).arg(r->value * 180.0 / kVpPi, 0, 'f', 2);
    case PointCloudSectionTool::OutputValue:
    default:
        return QString::number(r->value, 'f', 5);
    }
}
} // namespace

// ---------------------------------------------------------------------------
// 字段构造辅助
// ---------------------------------------------------------------------------
PointCloudToolWidget::FieldSpec PointCloudToolWidget::fsD(const char* key, const QString& label, double lo, double hi,
                                                          double def, int dec, double step, const QString& suffix,
                                                          const QString& tip)
{
    FieldSpec s;
    s.key = QString::fromLatin1(key);
    s.label = label;
    s.type = 0;
    s.lo = lo;
    s.hi = hi;
    s.def = def;
    s.decimals = dec;
    s.step = step;
    s.suffix = suffix;
    s.tip = tip;
    return s;
}

PointCloudToolWidget::FieldSpec PointCloudToolWidget::fsI(const char* key, const QString& label, int lo, int hi,
                                                          int def, int step, const QString& tip)
{
    FieldSpec s;
    s.key = QString::fromLatin1(key);
    s.label = label;
    s.type = 1;
    s.lo = lo;
    s.hi = hi;
    s.def = def;
    s.step = step;
    s.tip = tip;
    return s;
}

PointCloudToolWidget::FieldSpec PointCloudToolWidget::fsB(const char* key, const QString& label, bool def,
                                                          const QString& tip)
{
    FieldSpec s;
    s.key = QString::fromLatin1(key);
    s.label = label;
    s.type = 2;
    s.def = def ? 1.0 : 0.0;
    s.tip = tip;
    return s;
}

PointCloudToolWidget::FieldSpec PointCloudToolWidget::fsC(const char* key, const QString& label,
                                                          const QList<QPair<QString, int>>& items, int def,
                                                          const QString& tip)
{
    FieldSpec s;
    s.key = QString::fromLatin1(key);
    s.label = label;
    s.type = 3;
    s.def = def;
    s.items = items;
    s.tip = tip;
    return s;
}

PointCloudToolWidget::FieldSpec PointCloudToolWidget::fsS(const char* key, const QString& label, const QString& def,
                                                          const QString& tip)
{
    FieldSpec s;
    s.key = QString::fromLatin1(key);
    s.label = label;
    s.type = 4;
    s.value = def;
    s.tip = tip;
    return s;
}

QFormLayout* PointCloudToolWidget::newForm()
{
    auto* form = new QFormLayout;
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(5);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    form->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
    form->setRowWrapPolicy(QFormLayout::DontWrapRows);
    return form;
}

QWidget* PointCloudToolWidget::createFieldWidget(const FieldSpec& f, QWidget* parent)
{
    switch (f.type)
    {
    case 0:
    {
        auto* s = new QDoubleSpinBox(parent);
        s->setRange(f.lo, f.hi);
        s->setDecimals(f.decimals);
        s->setSingleStep(f.step);
        if (!f.suffix.isEmpty())
            s->setSuffix(f.suffix);
        s->setValue(f.def);
        return s;
    }
    case 1:
    {
        auto* s = new QSpinBox(parent);
        s->setRange(static_cast<int>(f.lo), static_cast<int>(f.hi));
        s->setSingleStep(static_cast<int>(f.step));
        s->setValue(static_cast<int>(f.def));
        return s;
    }
    case 2:
    {
        auto* c = new QCheckBox(parent);
        c->setChecked(f.def != 0.0);
        return c;
    }
    case 4:
    {
        auto* e = new QLineEdit(parent);
        e->setText(f.value);
        return e;
    }
    case 3:
    default:
    {
        auto* c = new QComboBox(parent);
        for (const auto& it : f.items)
            c->addItem(it.first, it.second);
        const int idx = c->findData(static_cast<int>(f.def));
        c->setCurrentIndex(idx < 0 ? 0 : idx);
        return c;
    }
    }
}

void PointCloudToolWidget::appendSpecs(QFormLayout* form, QWidget* parent, const QList<FieldSpec>& specs)
{
    for (const FieldSpec& f : specs)
    {
        QWidget* w = createFieldWidget(f, parent);
        if (!w)
            continue;
        if (!f.tip.isEmpty())
            w->setToolTip(f.tip);
        m_dyn.insert(f.key, w);
        form->addRow(f.label, w);
    }
}

QWidget* PointCloudToolWidget::makeScrollPage(QWidget* inner)
{
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(inner);
    return scroll;
}

QWidget* PointCloudToolWidget::makeFormPage(const QList<FieldSpec>& specs, const QString& hint)
{
    auto* inner = new QWidget;
    auto* vl = new QVBoxLayout(inner);
    vl->setContentsMargins(6, 6, 6, 6);
    vl->setSpacing(5);
    auto* form = newForm();
    appendSpecs(form, inner, specs);
    vl->addLayout(form);
    if (!hint.isEmpty())
    {
        auto* h = new QLabel(hint, inner);
        h->setWordWrap(true);
        h->setStyleSheet(QStringLiteral("color:#777;"));
        vl->addWidget(h);
    }
    vl->addStretch(1);
    return makeScrollPage(inner);
}

QWidget* PointCloudToolWidget::makeGraphicTab(const QString& hint)
{
    m_vpGraphicTab = new QWidget;
    auto* vl = new QVBoxLayout(m_vpGraphicTab);
    vl->setContentsMargins(6, 6, 6, 6);
    vl->setSpacing(4);
    auto* h = new QLabel(hint, m_vpGraphicTab);
    h->setWordWrap(true);
    h->setStyleSheet(QStringLiteral("color:#777;"));
    vl->addWidget(h);
    return m_vpGraphicTab;
}

QWidget* PointCloudToolWidget::makeVpResultTab(bool withPoseOptions)
{
    auto* page = new QWidget;
    auto* vl = new QVBoxLayout(page);
    vl->setContentsMargins(6, 6, 6, 6);
    vl->setSpacing(6);
    if (withPoseOptions)
    {
        auto* opt = new QHBoxLayout;
        auto addChk = [this, opt, page](const char* key, const QString& label) {
            auto* c = new QCheckBox(label, page);
            m_dyn.insert(QString::fromLatin1(key), c);
            opt->addWidget(c);
        };
        addChk("showPose", QString::fromUtf8("显示位姿"));
        addChk("showBoundingBox", QString::fromUtf8("显示边界框"));
        addChk("showTrainedModel", QString::fromUtf8("显示训练模型"));
        vl->addLayout(opt);
        auto* h = new QLabel(QString::fromUtf8(
            "显示位姿=位姿三轴与标签；显示边界框=结果边界框；训练模型点集由 Output 输出（对应 GetVisionData）。"), page);
        h->setWordWrap(true);
        h->setStyleSheet(QStringLiteral("color:#777;"));
        vl->addWidget(h);
    }
    m_vpResultTable = new QTableWidget(page);
    m_vpResultTable->setColumnCount(3);
    m_vpResultTable->setHorizontalHeaderLabels({ QString::fromUtf8("结果属性"), QString::fromUtf8("类型"),
                                                 QString::fromUtf8("值") });
    m_vpResultTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_vpResultTable->setAlternatingRowColors(true);
    m_vpResultTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_vpResultTable->verticalHeader()->setVisible(false);
    m_vpResultTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_vpResultTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    vl->addWidget(m_vpResultTable, 1);
    return page;
}

// ---------------------------------------------------------------------------
// 3D 工具面板：按 VP 9.5 编辑控件页签结构构建（平面估计 / 高度 / 体积 / 截面 / 3D PatMax）
// ---------------------------------------------------------------------------
void PointCloudToolWidget::buildDynamicPages()
{
    QWidget* page = nullptr;
    switch (m_kind)
    {
    case Kind::PlaneFit:     page = buildPlaneFitPage(); break;
    case Kind::HeightCalc:   page = buildHeightCalcPage(); break;
    case Kind::Volume:       page = buildVolumePage(); break;
    case Kind::Section:      page = buildSectionPage(); break;
    case Kind::Registration: page = buildRegistrationPage(); break;
    case Kind::DepthSource:  page = buildDepthSourcePage(); break;
    case Kind::RangeConvert:
        page = makeFormPage({
            fsD("xScale", QString::fromUtf8("X 尺度（米/像素）"), 0.0, 1.0, 0.0, 6, 0.0001,
                QStringLiteral(" m/px"), QString::fromUtf8("X = xOffset + u*xScale；为 0 直接报错（不做隐式尺度推断）")),
            fsD("yScale", QString::fromUtf8("Y 尺度（米/像素）"), 0.0, 1.0, 0.0, 6, 0.0001,
                QStringLiteral(" m/px"), QString::fromUtf8("Y = yOffset + v*yScale；为 0 直接报错")),
            fsD("xOffset", QString::fromUtf8("X 偏移"), -1000.0, 1000.0, 0.0, 4, 0.01, QStringLiteral(" m")),
            fsD("yOffset", QString::fromUtf8("Y 偏移"), -1000.0, 1000.0, 0.0, 4, 0.01, QStringLiteral(" m")),
            fsD("zScale", QString::fromUtf8("Z 尺度（米/原始单位）"), 0.0, 1000.0, 0.0, 6, 0.0001,
                QString(), QString::fromUtf8("写入结果深度图的量化信息，导出 16 位时用于还原 raw")),
            fsD("zOffset", QString::fromUtf8("Z 偏移"), -1000.0, 1000.0, 0.0, 4, 0.01, QStringLiteral(" m")),
            fsD("invalidRaw", QString::fromUtf8("无效原始值（invalidRaw）"), -1e9, 1e9, 0.0, 0, 1.0,
                QString(), QString::fromUtf8("写入深度图元数据（常见 0 或 65535）")),
            fsS("coordinateSpace", QString::fromUtf8("坐标空间"), QStringLiteral("Sensor3D")),
            fsI("width", QString::fromUtf8("宽度（像素，0=自动推导）"), 0, 65536, 0, 1),
            fsI("height", QString::fromUtf8("高度（像素，0=自动推导）"), 0, 65536, 0, 1),
        }, QString::fromUtf8(
            "把 Input 点云栅格化成深度图（X = xOffset + u*xScale，Y = yOffset + v*yScale）；"
            "同一像素落到多个点时取最小 Z（相机视线最近可见面），遮挡/重叠点用更细栅格规避。"
            "width/height 填 0 按投影上界自动推导。"));
        break;
    default: break;
    }
    if (page)
    {
        m_dynPages.insert(static_cast<int>(m_kind), page);
        if (ui->m_stack)
            ui->m_stack->addWidget(page);
    }
}

// ---- 平面估计器（Cog3DRangeImagePlaneEstimatorTool / Cog3DRobustFitParameters）----
QWidget* PointCloudToolWidget::buildPlaneFitPage()
{
    const QString mUnit = QString::fromUtf8(" m");
    const QString degUnit = QString::fromUtf8(" °");
    auto* tabs = new QTabWidget;
    m_vpTabs = tabs;

    // ---- 采样 ----
    auto* inner = new QWidget;
    auto* vl = new QVBoxLayout(inner);
    vl->setContentsMargins(6, 6, 6, 6);
    vl->setSpacing(5);
    auto* topForm = newForm();
    appendSpecs(topForm, inner, {
        fsC("fitMethod", QString::fromUtf8("拟合方法（FitMethod）"), {
                { QString::fromUtf8("Points（采样点）"), PointCloudPlaneFitTool::FitPoints },
                { QString::fromUtf8("Area（区域）"), PointCloudPlaneFitTool::FitArea } },
            PointCloudPlaneFitTool::FitArea,
            QString::fromUtf8("Area=按区域形状（整个图像=全部点）拟合；Points=按采样点列表查 Z 后拟合（≥3 个点）")) });
    vl->addLayout(topForm);

    auto* areaBox = new QGroupBox(QString::fromUtf8("区域（Area 模式）"), inner);
    auto* areaForm = newForm();
    appendSpecs(areaForm, areaBox, {
        fsC("regionShape", QString::fromUtf8("区域形状"), {
                { QString::fromUtf8("整个图像"), PointCloudPlaneFitTool::WholeImage },
                { QString::fromUtf8("CogRectangleAffine"), PointCloudPlaneFitTool::RectangleAffine } },
            PointCloudPlaneFitTool::WholeImage),
        fsC("regionMode", QString::fromUtf8("区域模式"), {
                { QStringLiteral("PixelAlignedBoundingBox"), PointCloudPlaneFitTool::PixelAlignedBoundingBox },
                { QStringLiteral("PixelAlignedBoundingBoxAdjustMask"), PointCloudPlaneFitTool::PixelAlignedBoundingBoxAdjustMask } },
            PointCloudPlaneFitTool::PixelAlignedBoundingBoxAdjustMask),
        fsD("regionCenterX", QString::fromUtf8("中心 X"), -1000.0, 1000.0, 0.0, 4, 0.005, mUnit),
        fsD("regionCenterY", QString::fromUtf8("中心 Y"), -1000.0, 1000.0, 0.0, 4, 0.005, mUnit),
        fsD("regionSideXLength", QString::fromUtf8("边长 X"), 0.0001, 100.0, 0.1, 4, 0.005, mUnit),
        fsD("regionSideYLength", QString::fromUtf8("边长 Y"), 0.0001, 100.0, 0.1, 4, 0.005, mUnit),
        fsD("regionRotationDeg", QString::fromUtf8("旋转（绕 Z）"), -180.0, 180.0, 0.0, 2, 1.0, degUnit),
    });
    areaBox->setLayout(areaForm);
    vl->addWidget(areaBox);

    auto* ptsBox = new QGroupBox(QString::fromUtf8("采样点（Points 模式，至少 3 个点）"), inner);
    auto* pvl = new QVBoxLayout(ptsBox);
    m_sampleTable = new QTableWidget(0, 2, ptsBox);
    m_sampleTable->setHorizontalHeaderLabels({ QStringLiteral("X (m)"), QStringLiteral("Y (m)") });
    m_sampleTable->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    m_sampleTable->setAlternatingRowColors(true);
    m_sampleTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_sampleTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_sampleTable->verticalHeader()->setVisible(false);
    m_sampleTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_sampleTable->setMinimumHeight(100);
    pvl->addWidget(m_sampleTable);
    auto* btnRow = new QHBoxLayout;
    auto* addBtn = new QPushButton(QString::fromUtf8("添加点"), ptsBox);
    auto* delBtn = new QPushButton(QString::fromUtf8("删除选中"), ptsBox);
    btnRow->addWidget(addBtn);
    btnRow->addWidget(delBtn);
    btnRow->addStretch(1);
    pvl->addLayout(btnRow);
    auto* pform = newForm();
    appendSpecs(pform, ptsBox, {
        fsC("zLookupMethod", QString::fromUtf8("Z 查找方式"), {
                { QString::fromUtf8("SinglePixel（单像素）"), PointCloudPlaneFitTool::SinglePixel },
                { QString::fromUtf8("NeighborhoodMedian（邻域中值）"), PointCloudPlaneFitTool::NeighborhoodMedian },
                { QString::fromUtf8("Neighborhood（邻域全部点）"), PointCloudPlaneFitTool::Neighborhood } },
            PointCloudPlaneFitTool::Neighborhood),
        fsI("neighborhoodSizeXInPixels", QString::fromUtf8("邻域宽 X（像素）"), 1, 99, 3, 1),
        fsI("neighborhoodSizeYInPixels", QString::fromUtf8("邻域高 Y（像素）"), 1, 99, 3, 1),
    });
    pvl->addLayout(pform);
    vl->addWidget(ptsBox);
    vl->addStretch(1);

    connect(addBtn, &QPushButton::clicked, this, [this]() { addSamplePoint(); });
    connect(delBtn, &QPushButton::clicked, this, [this]() { deleteSamplePoint(); });
    connect(m_sampleTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem*) {
        if (m_updating || m_kind != Kind::PlaneFit || !m_tool)
            return;
        auto* t = static_cast<PointCloudPlaneFitTool*>(m_tool);
        const int row = m_sampleTable->currentRow();
        if (row < 0 || row >= t->numPoints())
            return;
        auto cell = [this, row](int c) {
            const QTableWidgetItem* it = m_sampleTable->item(row, c);
            bool ok = false;
            const double v = it ? it->text().toDouble(&ok) : 0.0;
            return ok ? v : 0.0;
        };
        t->setPoint(row, cell(0), cell(1));
        if (Frame3DGraphicBase* g = t->get3DGraphicBase(row))
            g->setNumber("centerZ", 0.0);
        sync3DGraphics();
        autoRunIfReady();
    });
    tabs->addTab(makeScrollPage(inner), QString::fromUtf8("采样"));

    // ---- 配件 ----
    tabs->addTab(makeFormPage({
        fsC("planeDirection", QString::fromUtf8("平面方向（PlaneDirection）"), {
                { QString::fromUtf8("PositivePixelSpaceZ（+Z）"), PointCloudPlaneFitTool::PositivePixelSpaceZ },
                { QString::fromUtf8("NegativePixelSpaceZ（-Z）"), PointCloudPlaneFitTool::NegativePixelSpaceZ } },
            PointCloudPlaneFitTool::PositivePixelSpaceZ),
        fsC("robustFitTechnique", QString::fromUtf8("鲁棒拟合技术（RobustFitTechnique）"), {
                { QStringLiteral("AllPoints"), PointCloudPlaneFitTool::AllPoints },
                { QStringLiteral("AdaptiveRANSAC"), PointCloudPlaneFitTool::AdaptiveRANSAC } },
            PointCloudPlaneFitTool::AllPoints),
        fsD("distanceThreshold", QString::fromUtf8("距离阈值（DistanceThreshold）"), 0.00001, 10.0, 0.001, 5, 0.0005, mUnit,
            QString::fromUtf8("AdaptiveRANSAC 内点距离阈值")),
        fsD("assurance", QString::fromUtf8("Assurance"), 0.0, 1.0, 1.0, 4, 0.05, QString(),
            QString::fromUtf8("RANSAC 置信概率（0~1）")),
        fsD("worstCaseProportionOutliers", QString::fromUtf8("最坏离群比例（WorstCaseProportionOutliers）"), 0.0, 1.0, 0.0, 4, 0.01,
            QString(), QString::fromUtf8("为 0 时与 VP 一致强制 AllPoints")),
        fsC("worstCaseProportionOutliersMode", QString::fromUtf8("离群比例模式"), {
                { QStringLiteral("Standard"), PointCloudPlaneFitTool::Standard },
                { QStringLiteral("Legacy"), PointCloudPlaneFitTool::Legacy } },
            PointCloudPlaneFitTool::Standard),
        fsB("timeoutEnabled", QString::fromUtf8("启用超时"), false),
        fsD("timeout", QString::fromUtf8("超时（Timeout）"), 1.0, 600000.0, 60000.0, 0, 1000.0, QStringLiteral(" ms")),
        fsD("residualsRMSThreshold", QString::fromUtf8("残差 RMS 阈值（ResidualsRMSThreshold）"), 0.0, 1e9, 1e9, 4, 0.001, mUnit,
            QString::fromUtf8("拟合 RMS 超过阈值时执行失败；1e9 视为不限制（内部 HUGE_VAL）")),
    }, QString::fromUtf8(
        "RobustFitTechnique=AdaptiveRANSAC 且 WorstCaseProportionOutliers>0 时启用 RANSAC 选内点，否则 AllPoints 最小二乘。"
        "Timeout 超时后执行失败。InputImageMask / InputImageMaskOffsetX/Y 仅保存（点云无 range image 掩膜，未支持）。")),
        QString::fromUtf8("配件"));

    // ---- 图形 ----
    tabs->addTab(makeGraphicTab(QString::fromUtf8(
        "Points 模式：每个采样点为可拖动 Marker（拖拽改变 X/Y，执行后回填 Z）；"
        "Area 模式且区域形状=CogRectangleAffine 时显示可拖动/缩放/绕 Z 旋转的 Rect。"
        "只读结果图形：拟合平面 Plane 与结果标签 Label。")), QString::fromUtf8("图形"));

    // ---- 结果 ----
    tabs->addTab(makeVpResultTab(false), QString::fromUtf8("结果"));
    return tabs;
}

// ---- 高度计算器（Cog3DRangeImageHeightCalculatorTool）----
QWidget* PointCloudToolWidget::buildHeightCalcPage()
{
    const QString mUnit = QString::fromUtf8(" m");
    const QString degUnit = QString::fromUtf8(" °");
    auto* tabs = new QTabWidget;
    m_vpTabs = tabs;

    tabs->addTab(makeFormPage({
        fsD("lowTailFrac", QString::fromUtf8("低尾比例（LowTailFrac）"), 0.0, 0.5, 0.01, 4, 0.005),
        fsD("highTailFrac", QString::fromUtf8("高尾比例（HighTailFrac）"), 0.0, 0.5, 0.01, 4, 0.005),
        fsD("stdDevMult", QString::fromUtf8("标准差倍数（StdDevMult）"), 0.0, 100.0, 0.0, 3, 0.1),
        fsB("heightRangeFilterEnabled", QString::fromUtf8("启用高度范围过滤（HeightRangeFilterEnabled）"), false),
        fsD("heightRangeFilterLow", QString::fromUtf8("高度范围下限（Low）"), -10000.0, 10000.0, 10.0, 4, 1.0, mUnit),
        fsD("heightRangeFilterHigh", QString::fromUtf8("高度范围上限（High）"), -10000.0, 10000.0, 100.0, 4, 1.0, mUnit),
        fsC("heightRangeFilterMode", QString::fromUtf8("过滤模式（HeightRangeFilterMode）"), {
                { QString::fromUtf8("IncludeValuesInRange（保留区间内）"), PointCloudHeightTool::IncludeValuesInRange },
                { QString::fromUtf8("ExcludeValuesInRange（剔除区间内）"), PointCloudHeightTool::ExcludeValuesInRange } },
            PointCloudHeightTool::IncludeValuesInRange),
        fsB("includeHistogramInResult", QString::fromUtf8("结果包含直方图（IncludeHistogramInResult）"), true),
        fsB("computePixelCountsDiagImage", QString::fromUtf8("输出像素计数诊断图（ComputePixelCountsDiagImage）"), true,
            QString::fromUtf8("点云无 range image 像素网格：仅保存参数；像素计数按点云 XY 间距栅格估算")),
    }, QString::fromUtf8(
        "BasePlane 输入必填（通常连接平面估计器的 Plane 输出）；高度沿基准面法向按 PlaneSide 取值。"
        "LowTail/HighTail 由 LowTailFrac/HighTailFrac 分位数得出，MeanPlusStdDevMult = Mean + StdDevMult×标准差。")),
        QString::fromUtf8("设置"));

    tabs->addTab(makeFormPage({
        fsC("planeSide", QString::fromUtf8("高度方向（PlaneSide）"), {
                { QString::fromUtf8("IncreasingPlaneNormal（沿法向 +）"), PointCloudHeightTool::IncreasingPlaneNormal },
                { QString::fromUtf8("DecreasingPlaneNormal（沿法向 -）"), PointCloudHeightTool::DecreasingPlaneNormal } },
            PointCloudHeightTool::IncreasingPlaneNormal),
        fsC("regionMode", QString::fromUtf8("区域模式（RegionMode）"), {
                { QStringLiteral("PixelAlignedBoundingBox"), PointCloudHeightTool::PixelAlignedBoundingBox },
                { QStringLiteral("PixelAlignedBoundingBoxAdjustMask"), PointCloudHeightTool::PixelAlignedBoundingBoxAdjustMask } },
            PointCloudHeightTool::PixelAlignedBoundingBoxAdjustMask),
        fsC("regionShape", QString::fromUtf8("区域形状"), {
                { QString::fromUtf8("整个图像"), PointCloudHeightTool::WholeImage },
                { QString::fromUtf8("CogRectangleAffine"), PointCloudHeightTool::RectangleAffine } },
            PointCloudHeightTool::WholeImage),
        fsD("regionCenterX", QString::fromUtf8("中心 X"), -1000.0, 1000.0, 0.0, 4, 0.005, mUnit),
        fsD("regionCenterY", QString::fromUtf8("中心 Y"), -1000.0, 1000.0, 0.0, 4, 0.005, mUnit),
        fsD("regionSideXLength", QString::fromUtf8("边长 X"), 0.0001, 100.0, 0.1, 4, 0.005, mUnit),
        fsD("regionSideYLength", QString::fromUtf8("边长 Y"), 0.0001, 100.0, 0.1, 4, 0.005, mUnit),
        fsD("regionRotationDeg", QString::fromUtf8("旋转（绕 Z）"), -180.0, 180.0, 0.0, 2, 1.0, degUnit),
    }, QString::fromUtf8(
        "区域形状=CogRectangleAffine 时在点云视窗显示 Rect 区域图形（XY 面内：中心/边长/旋转）。"
        "区域模式与 InputImageMask 仅保存（点云无掩膜，FitToImage 未支持）。")), QString::fromUtf8("区域"));

    tabs->addTab(makeGraphicTab(QString::fromUtf8(
        "区域形状=CogRectangleAffine 时显示可拖动/缩放/绕 Z 旋转的 Rect 区域图形。")), QString::fromUtf8("图形"));
    tabs->addTab(makeVpResultTab(false), QString::fromUtf8("结果"));
    return tabs;
}

// ---- 体积计算器（Cog3DRangeImageVolumeCalculatorTool）----
QWidget* PointCloudToolWidget::buildVolumePage()
{
    const QString mUnit = QString::fromUtf8(" m");
    const QString degUnit = QString::fromUtf8(" °");
    auto* tabs = new QTabWidget;
    m_vpTabs = tabs;

    tabs->addTab(makeFormPage({
        fsD("minimumHeightThreshold", QString::fromUtf8("最小高度阈值（MinimumHeightThreshold）"), -10000.0, 10000.0, 0.0, 4, 0.001, mUnit,
            QString::fromUtf8("基准面选定侧高度不小于该阈值且大于 0 的点才计入体积")),
        fsB("computePixelCountsDiagImage", QString::fromUtf8("输出像素计数诊断图（ComputePixelCountsDiagImage）"), true,
            QString::fromUtf8("点云无 range image 像素网格：仅保存参数；体积按每点一个像素（像素面积=点云间距²）积分")),
    }, QString::fromUtf8(
        "BasePlane 输入必填（通常连接平面估计器的 Plane 输出）；体积 = Σ(基准面选定侧高度 ≥ MinimumHeightThreshold 的点高度 × 像素面积)。")),
        QString::fromUtf8("设置"));

    tabs->addTab(makeFormPage({
        fsC("planeSide", QString::fromUtf8("体积方向（PlaneSide）"), {
                { QString::fromUtf8("IncreasingPlaneNormal（沿法向 +）"), PointCloudVolumeTool::IncreasingPlaneNormal },
                { QString::fromUtf8("DecreasingPlaneNormal（沿法向 -）"), PointCloudVolumeTool::DecreasingPlaneNormal } },
            PointCloudVolumeTool::IncreasingPlaneNormal),
        fsC("regionMode", QString::fromUtf8("区域模式（RegionMode）"), {
                { QStringLiteral("PixelAlignedBoundingBox"), PointCloudVolumeTool::PixelAlignedBoundingBox },
                { QStringLiteral("PixelAlignedBoundingBoxAdjustMask"), PointCloudVolumeTool::PixelAlignedBoundingBoxAdjustMask } },
            PointCloudVolumeTool::PixelAlignedBoundingBoxAdjustMask),
        fsC("regionShape", QString::fromUtf8("区域形状"), {
                { QString::fromUtf8("整个图像"), PointCloudVolumeTool::WholeImage },
                { QString::fromUtf8("CogRectangleAffine"), PointCloudVolumeTool::RectangleAffine } },
            PointCloudVolumeTool::WholeImage),
        fsD("regionCenterX", QString::fromUtf8("中心 X"), -1000.0, 1000.0, 0.0, 4, 0.005, mUnit),
        fsD("regionCenterY", QString::fromUtf8("中心 Y"), -1000.0, 1000.0, 0.0, 4, 0.005, mUnit),
        fsD("regionSideXLength", QString::fromUtf8("边长 X"), 0.0001, 100.0, 0.1, 4, 0.005, mUnit),
        fsD("regionSideYLength", QString::fromUtf8("边长 Y"), 0.0001, 100.0, 0.1, 4, 0.005, mUnit),
        fsD("regionRotationDeg", QString::fromUtf8("旋转（绕 Z）"), -180.0, 180.0, 0.0, 2, 1.0, degUnit),
    }, QString::fromUtf8(
        "区域形状=CogRectangleAffine 时在点云视窗显示 Rect 区域图形；区域模式与 InputImageMask 仅保存（点云无掩膜）。")),
        QString::fromUtf8("区域"));

    tabs->addTab(makeGraphicTab(QString::fromUtf8(
        "区域形状=CogRectangleAffine 时显示可拖动/缩放/绕 Z 旋转的 Rect 区域图形。")), QString::fromUtf8("图形"));
    tabs->addTab(makeVpResultTab(false), QString::fromUtf8("结果"));
    return tabs;
}

// ---- 横截面（Cog3DRangeImageCrossSectionTool）----
QWidget* PointCloudToolWidget::buildSectionPage()
{
    const QString mUnit = QString::fromUtf8(" m");
    const QString degUnit = QString::fromUtf8(" °");
    auto* tabs = new QTabWidget;
    m_vpTabs = tabs;

    // ---- 个人资料（Profile）----
    tabs->addTab(makeFormPage({
        fsC("profileRegionShape", QString::fromUtf8("区域形状"), {
                { QString::fromUtf8("CogRectangleAffine"), PointCloudSectionTool::RegionRectangleAffine },
                { QString::fromUtf8("整个图像"), PointCloudSectionTool::RegionWholeImage } },
            PointCloudSectionTool::RegionRectangleAffine),
        fsD("profileCenterX", QString::fromUtf8("中心 X"), -1000.0, 1000.0, 0.0, 4, 0.005, mUnit),
        fsD("profileCenterY", QString::fromUtf8("中心 Y"), -1000.0, 1000.0, 0.0, 4, 0.005, mUnit),
        fsD("profileSideXLength", QString::fromUtf8("边长 X（切割长度）"), 0.0001, 100.0, 0.06, 4, 0.005, mUnit),
        fsD("profileSideYLength", QString::fromUtf8("边长 Y（投影带宽）"), 0.0001, 100.0, 0.004, 4, 0.001, mUnit),
        fsD("profileRotationDeg", QString::fromUtf8("旋转（绕 Z）"), -180.0, 180.0, 0.0, 2, 1.0, degUnit,
            QString::fromUtf8("切割方向相对世界 +X 的旋转角")),
        fsS("profileDefaultSpaceName", QString::fromUtf8("默认空间名（ProfileDefaultSpaceName）"), QStringLiteral("Profile2D")),
        fsB("useInputProfile", QString::fromUtf8("使用输入轮廓（UseInputProfile / InputProfile 终端）"), false,
            QString::fromUtf8("勾选后使用 InputProfile 输入点云（X=轮廓位置, Y=轮廓高度）作为轮廓来源")),
    }, QString::fromUtf8(
        "区域映射为 XY 平面 Rect 图形（沿矩形局部 X 轴切割、按边长 Y 带宽投影），得到截面点云 Output 与轮廓 Profile；"
        "轮廓点云 Profile 坐标：X=沿切割位置、Y=高度。")), QString::fromUtf8("个人资料"));

    // ---- 夹具 ----
    tabs->addTab(makeFormPage({
        fsC("profileSpaceSelection", QString::fromUtf8("空间选择（ProfileSpaceSelection）"), {
                { QString::fromUtf8("Default（默认空间）"), PointCloudSectionTool::ProfileSpaceDefault },
                { QString::fromUtf8("Existing（已有空间）"), PointCloudSectionTool::ProfileSpaceExisting },
                { QString::fromUtf8("New（新建空间）"), PointCloudSectionTool::ProfileSpaceNew } },
            PointCloudSectionTool::ProfileSpaceDefault),
        fsS("profileExistingSpaceName", QString::fromUtf8("已有空间名")),
        fsS("profileNewSpaceName", QString::fromUtf8("新建空间名")),
        fsB("pinRegions", QString::fromUtf8("PinRegions"), false),
        fsD("profileSpaceOffsetX", QString::fromUtf8("新空间偏移 X"), -1000.0, 1000.0, 0.0, 4, 0.005, mUnit),
        fsD("profileSpaceOffsetY", QString::fromUtf8("新空间偏移 Y"), -1000.0, 1000.0, 0.0, 4, 0.005, mUnit),
        fsD("profileSpaceRotationDeg", QString::fromUtf8("新空间旋转"), -360.0, 360.0, 0.0, 2, 1.0, degUnit),
    }, QString::fromUtf8("夹具（Profile Space）：Default 直接用轮廓空间；New 时按偏移/旋转建立新空间，算子结果在该空间报告。")),
        QString::fromUtf8("夹具"));

    // ---- 运算符 ----
    auto* opInner = new QWidget;
    auto* opVl = new QVBoxLayout(opInner);
    opVl->setContentsMargins(6, 6, 6, 6);
    opVl->setSpacing(5);
    auto* topRow = new QHBoxLayout;
    m_opTypeCombo = new QComboBox(opInner);
    for (int ty = PointCloudSectionTool::OpExtractPoint; ty <= PointCloudSectionTool::OpPointAreaResult; ++ty)
        m_opTypeCombo->addItem(QString::fromLatin1(PointCloudSectionTool::operatorTypeName(ty)), ty);
    auto* addOpBtn = new QPushButton(QString::fromUtf8("添加"), opInner);
    auto* delOpBtn = new QPushButton(QString::fromUtf8("删除"), opInner);
    auto* upOpBtn = new QPushButton(QString::fromUtf8("上移"), opInner);
    auto* downOpBtn = new QPushButton(QString::fromUtf8("下移"), opInner);
    topRow->addWidget(m_opTypeCombo, 1);
    topRow->addWidget(addOpBtn);
    topRow->addWidget(delOpBtn);
    topRow->addWidget(upOpBtn);
    topRow->addWidget(downOpBtn);
    opVl->addLayout(topRow);

    m_opTable = new QTableWidget(0, 5, opInner);
    m_opTable->setHorizontalHeaderLabels({ QStringLiteral("#"), QString::fromUtf8("类型"), QString::fromUtf8("名称"),
                                           QString::fromUtf8("状态"), QString::fromUtf8("结果") });
    m_opTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_opTable->setAlternatingRowColors(true);
    m_opTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_opTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_opTable->verticalHeader()->setVisible(false);
    m_opTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_opTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    m_opTable->setMinimumHeight(120);
    opVl->addWidget(m_opTable, 1);

    auto* opParamBox = new QGroupBox(QString::fromUtf8("算子参数"), opInner);
    m_opParamBox = opParamBox;
    auto* opForm = newForm();
    opParamBox->setLayout(opForm);

    auto hookField = [this](QWidget* w) {
        if (auto* s = qobject_cast<QDoubleSpinBox*>(w))
            connect(s, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) { onOperatorFieldChanged(); });
        else if (auto* s = qobject_cast<QSpinBox*>(w))
            connect(s, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) { onOperatorFieldChanged(); });
        else if (auto* c = qobject_cast<QCheckBox*>(w))
            connect(c, &QCheckBox::toggled, this, [this](bool) { onOperatorFieldChanged(); });
        else if (auto* c = qobject_cast<QComboBox*>(w))
            connect(c, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { onOperatorFieldChanged(); });
        else if (auto* e = qobject_cast<QLineEdit*>(w))
            connect(e, &QLineEdit::editingFinished, this, [this]() { onOperatorFieldChanged(); });
    };
    auto addOpField = [&](const FieldSpec& f) {
        QWidget* w = createFieldWidget(f, opParamBox);
        if (!f.tip.isEmpty())
            w->setToolTip(f.tip);
        m_opDyn.insert(f.key, w);
        auto* lab = new QLabel(f.label, opParamBox);
        opForm->addRow(lab, w);
        m_opRows.insert(f.key, qMakePair(static_cast<QWidget*>(lab), w));
        hookField(w);
    };
    auto addOpCombo = [&](const char* key, const QString& label, const QString& tip) {
        auto* c = new QComboBox(opParamBox);
        if (!tip.isEmpty())
            c->setToolTip(tip);
        const QString k = QString::fromLatin1(key);
        m_opDyn.insert(k, c);
        auto* lab = new QLabel(label, opParamBox);
        opForm->addRow(lab, c);
        m_opRows.insert(k, qMakePair(static_cast<QWidget*>(lab), static_cast<QWidget*>(c)));
        hookField(c);
    };

    addOpField(fsS("op.name", QString::fromUtf8("名称（终端按此命名）")));
    addOpCombo("op.input1", QString::fromUtf8("输入 1（上游算子名）"), QString::fromUtf8("引用排在前面的算子名称"));
    addOpCombo("op.input2", QString::fromUtf8("输入 2（上游算子名）"), QString::fromUtf8("引用排在前面的算子名称"));
    addOpField(fsD("op.regionCenterX", QString::fromUtf8("区域中心 X"), -1000.0, 1000.0, 0.0, 4, 0.005, mUnit));
    addOpField(fsD("op.regionCenterY", QString::fromUtf8("区域中心 Y"), -1000.0, 1000.0, 0.0, 4, 0.005, mUnit));
    addOpField(fsD("op.regionSideX", QString::fromUtf8("区域边长 X"), 0.0, 1000.0, 0.0, 4, 0.005, mUnit,
                   QString::fromUtf8("边长 X/Y ≤ 0 表示使用整个轮廓")));
    addOpField(fsD("op.regionSideY", QString::fromUtf8("区域边长 Y"), 0.0, 1000.0, 0.0, 4, 0.005, mUnit));
    addOpField(fsD("op.regionRotationDeg", QString::fromUtf8("区域旋转"), -180.0, 180.0, 0.0, 2, 1.0, degUnit));
    addOpField(fsC("op.pointType", QString::fromUtf8("点类型（PointType）"), {
        { QStringLiteral("Top"), 0 }, { QStringLiteral("Bottom"), 1 }, { QStringLiteral("Left"), 2 },
        { QStringLiteral("Right"), 3 }, { QStringLiteral("Mean"), 4 }, { QStringLiteral("TopLeft"), 5 },
        { QStringLiteral("TopRight"), 6 }, { QStringLiteral("BottomLeft"), 7 }, { QStringLiteral("BottomRight"), 8 } },
        0));
    addOpField(fsC("op.directionMode", QString::fromUtf8("方向模式（ExtractPoint）"), {
        { QString::fromUtf8("PredefinedList（预定义点类型）"), PointCloudSectionTool::DirectionPredefinedList },
        { QString::fromUtf8("FromAngle（按角度）"), PointCloudSectionTool::DirectionFromAngle },
        { QString::fromUtf8("FromLineSegment（按线段）"), PointCloudSectionTool::DirectionFromLineSegment } },
        PointCloudSectionTool::DirectionPredefinedList));
    addOpField(fsD("op.directionAngleDeg", QString::fromUtf8("方向角（度）"), -360.0, 360.0, 0.0, 2, 5.0, degUnit,
                   QString::fromUtf8("界面按度，内部弧度保存")));
    addOpField(fsC("op.lineSegmentDirection", QString::fromUtf8("线段方向（Around/…）"), {
        { QStringLiteral("AroundLineSegment"), 0 }, { QStringLiteral("OppositeOfLineSegment"), 1 },
        { QStringLiteral("PerpendicularLeft"), 2 }, { QStringLiteral("PerpendicularRight"), 3 } }, 0));
    addOpField(fsC("op.cornerType", QString::fromUtf8("角点类型（CornerType）"), {
        { QString::fromUtf8("Peak（峰）"), PointCloudSectionTool::CornerPeak },
        { QString::fromUtf8("Valley（谷）"), PointCloudSectionTool::CornerValley },
        { QString::fromUtf8("Top"), PointCloudSectionTool::CornerTop },
        { QString::fromUtf8("Left"), PointCloudSectionTool::CornerLeft },
        { QString::fromUtf8("Right"), PointCloudSectionTool::CornerRight } }, PointCloudSectionTool::CornerPeak));
    addOpField(fsD("op.lineFitLength", QString::fromUtf8("拟合长度（LineFitLength）"), 0.0, 1000.0, 0.0, 4, 0.005, mUnit,
                   QString::fromUtf8("0=自动")));
    addOpField(fsD("op.lineFitSpacing", QString::fromUtf8("拟合间隔（LineFitSpacing）"), 0.0, 1000.0, 0.0, 4, 0.001, mUnit,
                   QString::fromUtf8("0=自动")));
    addOpField(fsD("op.minCornerAngle", QString::fromUtf8("最小角（度）"), 0.0, 180.0, 0.0, 2, 1.0, degUnit));
    addOpField(fsD("op.maxCornerAngle", QString::fromUtf8("最大角（度）"), 0.0, 180.0, 180.0, 2, 1.0, degUnit));
    addOpField(fsI("op.cornerIndex", QString::fromUtf8("角点序号（CornerIndex）"), 0, 1000, 0, 1));
    addOpField(fsC("op.sortType", QString::fromUtf8("排序方式（SortType）"), {
        { QString::fromUtf8("Sharpeness（锐度）"), 0 }, { QString::fromUtf8("LeftToRight"), 1 },
        { QString::fromUtf8("RightToLeft"), 2 } }, 0));
    addOpField(fsD("op.maxGapToFill", QString::fromUtf8("最大填充间隔（MaxGapToFill）"), 0.0, 1000.0, 0.0005, 4, 0.0005, mUnit));
    addOpField(fsB("op.stopLineFitAtGap", QString::fromUtf8("遇到间隔停止拟合（StopLineFitAtGap）"), false));
    addOpField(fsC("op.distanceType", QString::fromUtf8("距离类型（DistanceType）"), {
        { QString::fromUtf8("Euclidean"), PointCloudSectionTool::DistanceEuclidean },
        { QString::fromUtf8("X"), PointCloudSectionTool::DistanceX },
        { QString::fromUtf8("Y"), PointCloudSectionTool::DistanceY } }, PointCloudSectionTool::DistanceEuclidean));
    addOpField(fsC("op.nearestType", QString::fromUtf8("最近点类型（NearestType）"), {
        { QString::fromUtf8("NearestToLine（无限直线）"), PointCloudSectionTool::NearestToLine },
        { QString::fromUtf8("NearestToLineSegment（线段）"), PointCloudSectionTool::NearestToLineSegment } },
        PointCloudSectionTool::NearestToLine));
    addOpField(fsC("op.lineSegmentPoint", QString::fromUtf8("线段取点（Start/End/Middle）"), {
        { QStringLiteral("Start"), PointCloudSectionTool::LinePointStart },
        { QStringLiteral("End"), PointCloudSectionTool::LinePointEnd },
        { QStringLiteral("Middle"), PointCloudSectionTool::LinePointMiddle } }, PointCloudSectionTool::LinePointStart));
    addOpField(fsB("op.supplementaryAngle", QString::fromUtf8("补角（SupplementaryAngle）"), false));
    addOpField(fsS("op.lineSegmentNames", QString::fromUtf8("线段名列表（逗号分隔）"),
                   QString(), QString::fromUtf8("AreaLineSegments：逗号分隔的上游线段算子名")));
    addOpField(fsC("op.areaReference", QString::fromUtf8("参考包络"), {
        { QString::fromUtf8("最高线段包络"), 0 }, { QString::fromUtf8("最低线段包络"), 1 } }, 0));
    addOpField(fsC("op.areaSide", QString::fromUtf8("面积方向（AreaSide）"), {
        { QString::fromUtf8("AboveReference（参考线上方）"), PointCloudSectionTool::AreaAboveReference },
        { QString::fromUtf8("BelowReference（参考线下方）"), PointCloudSectionTool::AreaBelowReference },
        { QString::fromUtf8("AboveAndBelow（两侧）"), PointCloudSectionTool::AreaAboveAndBelow } },
        PointCloudSectionTool::AreaAboveReference));
    addOpField(fsD("op.areaHeightThreshold", QString::fromUtf8("高度阈值（AreaHeightThreshold）"), 0.0, 1000.0, 0.0, 4, 0.001, mUnit));
    addOpField(fsD("op.areaMaxFillLength", QString::fromUtf8("最大填充长度（仅保存）"), 0.0, 1000.0, 0.0, 4, 0.001, mUnit));
    addOpField(fsB("op.tol0Enabled", QString::fromUtf8("公差 1（主结果）启用"), false));
    addOpField(fsD("op.tol0Min", QString::fromUtf8("公差 1 下限"), -1000000.0, 1000000.0, 0.0, 5, 0.001));
    addOpField(fsD("op.tol0Max", QString::fromUtf8("公差 1 上限"), -1000000.0, 1000000.0, 0.0, 5, 0.001));
    addOpField(fsB("op.tol1Enabled", QString::fromUtf8("公差 2（次结果 Y/RMS/角度）启用"), false));
    addOpField(fsD("op.tol1Min", QString::fromUtf8("公差 2 下限"), -1000000.0, 1000000.0, 0.0, 5, 0.001));
    addOpField(fsD("op.tol1Max", QString::fromUtf8("公差 2 上限"), -1000000.0, 1000000.0, 0.0, 5, 0.001));
    addOpField(fsB("op.combineGraphicsEnabled", QString::fromUtf8("合并图形显示"), true));
    addOpField(fsB("op.inputGraphicsEnabled", QString::fromUtf8("显示输入图形"), false));
    addOpField(fsB("op.outputGraphicsEnabled", QString::fromUtf8("显示输出图形"), true));

    opVl->addWidget(opParamBox);
    auto* opHint = new QLabel(QString::fromUtf8(
        "运算符按顺序执行，多输入算子按算子名称引用上游结果；状态：通过/超出公差/特征未计算/特征未提取/测量失败/输入特征缺失。"
        "结果终端：<算子名>(主结果)、<算子名>.Y(次结果)、<算子名>.Status(状态)。"), opInner);
    opHint->setWordWrap(true);
    opHint->setStyleSheet(QStringLiteral("color:#777;"));
    opVl->addWidget(opHint);
    opVl->addStretch(1);
    tabs->addTab(makeScrollPage(opInner), QString::fromUtf8("运算符"));

    connect(addOpBtn, &QPushButton::clicked, this, [this]() { addOperatorFromUi(); });
    connect(delOpBtn, &QPushButton::clicked, this, [this]() { removeOperatorFromUi(); });
    connect(upOpBtn, &QPushButton::clicked, this, [this]() { moveOperatorFromUi(-1); });
    connect(downOpBtn, &QPushButton::clicked, this, [this]() { moveOperatorFromUi(1); });
    connect(m_opTable, &QTableWidget::currentCellChanged, this, [this](int curRow, int, int, int) {
        if (m_updating)
            return;
        reloadOperatorFields(curRow);
    });

    // ---- 图形 ----
    tabs->addTab(makeGraphicTab(QString::fromUtf8(
        "区域形状=CogRectangleAffine 时显示可拖动/缩放/绕 Z 旋转的 Rect 切割区域图形；"
        "只读结果图形：切割平面 CuttingPlane 与状态标签。")), QString::fromUtf8("图形"));
    // ---- 结果 ----
    tabs->addTab(makeVpResultTab(false), QString::fromUtf8("结果"));
    return tabs;
}

// ---- 3D PatMax（Cog3DPatMaxTool）----
QWidget* PointCloudToolWidget::buildRegistrationPage()
{
    const QString mUnit = QString::fromUtf8(" m");
    const QString degUnit = QString::fromUtf8(" °");
    auto* tabs = new QTabWidget;
    m_vpTabs = tabs;

    // ---- 训练参数 ----
    auto* trainInner = new QWidget;
    auto* tvl = new QVBoxLayout(trainInner);
    tvl->setContentsMargins(6, 6, 6, 6);
    tvl->setSpacing(5);
    auto* tform = newForm();
    {
        auto* row = new QHBoxLayout;
        m_dynPathEdit = new QLineEdit(trainInner);
        m_dynPathEdit->setPlaceholderText(QString::fromUtf8("训练视觉数据文件（.pcd/.ply/.xyz/.txt），留空则用 TrainVisionData 终端/抓取"));
        m_dynPathBrowse = new QPushButton(QString::fromUtf8("浏览..."), trainInner);
        m_dynPathBrowse->setMaximumWidth(64);
        row->addWidget(m_dynPathEdit, 1);
        row->addWidget(m_dynPathBrowse, 0);
        tform->addRow(new QLabel(QString::fromUtf8("训练视觉数据"), trainInner), row);
        connect(m_dynPathBrowse, &QPushButton::clicked, this, [this]() { browsePath(); });
        connect(m_dynPathEdit, &QLineEdit::editingFinished, this, [this]() {
            if (m_updating)
                return;
            applyPath(true);
        });
    }
    appendSpecs(tform, trainInner, {
        fsB("trainFromInput", QString::fromUtf8("抓取训练视觉数据（TrainVisionData 引用 Input）"), false,
            QString::fromUtf8("勾选后训练视觉数据取自 Input 终端点云")),
        fsB("granularityAutoSelect", QString::fromUtf8("粒度自动选择（GranularityAutoSelect）"), true),
        fsD("granularity", QString::fromUtf8("Granularity（粒度）"), 0.0001, 0.1, 0.003, 4, 0.0005, mUnit,
            QString::fromUtf8("模型降采样/特征尺度（法线=2×、FPFH=4×、对应点距离=4×）；自动选择时忽略")),
        fsD("granularityFineFraction", QString::fromUtf8("GranularityFineFraction"), 0.05, 1.0, 0.25, 3, 0.05),
        fsD("trainTimeoutMs", QString::fromUtf8("训练超时（TrainTimeout）"), 0.0, 600000.0, 6000.0, 0, 500.0, QStringLiteral(" ms")),
        fsB("trainTimeoutEnabled", QString::fromUtf8("启用训练超时"), true),
    });
    tvl->addLayout(tform);
    auto* trainBtnRow = new QHBoxLayout;
    auto* trainBtn = new QPushButton(QString::fromUtf8("训练（Train）"), trainInner);
    auto* untrainBtn = new QPushButton(QString::fromUtf8("清除训练（Untrain）"), trainInner);
    trainBtnRow->addWidget(trainBtn);
    trainBtnRow->addWidget(untrainBtn);
    trainBtnRow->addStretch(1);
    tvl->addLayout(trainBtnRow);
    m_trainStatusLabel = new QLabel(trainInner);
    m_trainStatusLabel->setWordWrap(true);
    tvl->addWidget(m_trainStatusLabel);
    auto* trainHint = new QLabel(QString::fromUtf8(
        "训练流程：指定训练视觉数据（抓取 Input / 连接 TrainVisionData 终端 / 设置文件路径）并调整训练区域 → 点“训练”使 Trained=是；"
        "执行时以训练区域内的点集为模型，用 FPFH 粗配准 + ICP 精配准定位。"), trainInner);
    trainHint->setWordWrap(true);
    trainHint->setStyleSheet(QStringLiteral("color:#777;"));
    tvl->addWidget(trainHint);
    tvl->addStretch(1);
    tabs->addTab(makeScrollPage(trainInner), QString::fromUtf8("训练参数"));
    connect(trainBtn, &QPushButton::clicked, this, [this]() { trainFromUi(); });
    connect(untrainBtn, &QPushButton::clicked, this, [this]() { untrainFromUi(); });

    // ---- 训练区域 ----
    tabs->addTab(makeFormPage({
        fsC("trainRegionShape", QString::fromUtf8("训练区域形状"), {
                { QString::fromUtf8("Cog3DBox（框选）"), PointCloudRegistrationTool::TrainRegionBox },
                { QString::fromUtf8("整个 TrainImage（整幅）"), PointCloudRegistrationTool::TrainRegionWholeImage } },
            PointCloudRegistrationTool::TrainRegionBox),
    }, QString::fromUtf8(
        "训练区域为点云视窗中的可拖动 Box 图形（TrainRegion，默认中心 (0,0,75)、尺寸 (100,100,150) mm）；"
        "选“整个 TrainImage”时使用全部训练视觉数据点。")), QString::fromUtf8("训练区域"));

    // ---- 原点 ----
    auto* originInner = new QWidget;
    auto* ovl = new QVBoxLayout(originInner);
    ovl->setContentsMargins(6, 6, 6, 6);
    ovl->setSpacing(5);
    auto* oform = newForm();
    appendSpecs(oform, originInner, {
        fsD("originX", QString::fromUtf8("原点 X"), -1000.0, 1000.0, 0.0, 4, 0.005, mUnit),
        fsD("originY", QString::fromUtf8("原点 Y"), -1000.0, 1000.0, 0.0, 4, 0.005, mUnit),
        fsD("originZ", QString::fromUtf8("原点 Z"), -1000.0, 1000.0, 0.0, 4, 0.005, mUnit),
        fsD("originRx", QString::fromUtf8("原点 Rx"), -360.0, 360.0, 0.0, 2, 5.0, degUnit),
        fsD("originRy", QString::fromUtf8("原点 Ry"), -360.0, 360.0, 0.0, 2, 5.0, degUnit),
        fsD("originRz", QString::fromUtf8("原点 Rz"), -360.0, 360.0, 0.0, 2, 5.0, degUnit),
    });
    ovl->addLayout(oform);
    auto* obtn = new QHBoxLayout;
    auto* centerBtn = new QPushButton(QString::fromUtf8("中心原点"), originInner);
    auto* alignBtn = new QPushButton(QString::fromUtf8("对齐原点（到点云中心）"), originInner);
    obtn->addWidget(centerBtn);
    obtn->addWidget(alignBtn);
    obtn->addStretch(1);
    ovl->addLayout(obtn);
    auto* ohint = new QLabel(QString::fromUtf8(
        "Origin 定义模型 Pattern Space → 训练数据空间的变换；报告位姿 = (实测→训练)⁻¹ × Origin。"), originInner);
    ohint->setWordWrap(true);
    ohint->setStyleSheet(QStringLiteral("color:#777;"));
    ovl->addWidget(ohint);
    ovl->addStretch(1);
    tabs->addTab(makeScrollPage(originInner), QString::fromUtf8("原点"));
    connect(centerBtn, &QPushButton::clicked, this, [this]() { resetOriginFromUi(false); });
    connect(alignBtn, &QPushButton::clicked, this, [this]() { resetOriginFromUi(true); });

    // ---- 运行参数 ----
    QList<FieldSpec> runSpecs;
    runSpecs << fsI("numberToFind", QString::fromUtf8("查找数量（NumberToFind）"), 1, 8, 1, 1,
                    QString::fromUtf8("最多输出 8 个实例（超出按 8 处理）；>1 时结果追加 Count 与 Result{i}.*"))
             << fsD("acceptThreshold", QString::fromUtf8("接受阈值（AcceptThreshold）"), 0.0, 1.0, 0.5, 4, 0.05)
             << fsD("clutterMultiplier", QString::fromUtf8("杂波惩罚系数（ClutterMultiplier）"), 0.0, 1.0, 0.2, 4, 0.05)
             << fsD("timeoutMs", QString::fromUtf8("超时（Timeout）"), 0.0, 600000.0, 60000.0, 0, 1000.0, QStringLiteral(" ms"))
             << fsB("timeoutEnabled", QString::fromUtf8("启用超时"), false)
             << fsC("locationConstraintMode", QString::fromUtf8("位置约束（LocationConstraintMode）"), {
                    { QString::fromUtf8("Origin（原点在搜索区域）"), PointCloudRegistrationTool::ConstraintOrigin },
                    { QString::fromUtf8("BoundingBoxCorners（边界框 8 角）"), PointCloudRegistrationTool::ConstraintBoundingBoxCorners },
                    { QString::fromUtf8("None（无约束）"), PointCloudRegistrationTool::ConstraintNone } },
                    PointCloudRegistrationTool::ConstraintNone)
             << fsC("runMode", QString::fromUtf8("运行模式（RunMode）"), {
                    { QString::fromUtf8("SearchImage（全图搜索）"), PointCloudRegistrationTool::RunSearchImage },
                    { QString::fromUtf8("RefineStartPose（从起始位姿细化）"), PointCloudRegistrationTool::RunRefineStartPose } },
                    PointCloudRegistrationTool::RunSearchImage)
             << fsC("scoreMode", QString::fromUtf8("评分方式（ScoreMode）"), {
                    { QStringLiteral("CoverageAndClutter"), PointCloudRegistrationTool::ScoreCoverageAndClutter },
                    { QStringLiteral("Coverage"), PointCloudRegistrationTool::ScoreCoverage },
                    { QStringLiteral("ApproximateCoverage"), PointCloudRegistrationTool::ScoreApproximateCoverage } },
                    PointCloudRegistrationTool::ScoreCoverageAndClutter)
             << fsB("saveTrainedVisionDataInResults", QString::fromUtf8("结果保存训练后的视觉数据（SaveTrainedVisionDataInResults）"), true,
                    QString::fromUtf8("勾选时 Output 输出匹配到的训练模型点集（对应 GetVisionData）"))
             << fsC("zoneAngleDecomposition", QString::fromUtf8("角度区域分解（ZoneAngleDecomposition）"), {
                    { QStringLiteral("EulerXYZ"), PointCloudRegistrationTool::EulerXYZ },
                    { QStringLiteral("EulerZYZMovingAxes"), PointCloudRegistrationTool::EulerZYZMovingAxes } },
                    PointCloudRegistrationTool::EulerXYZ)
             << fsD("xyzOverlap", QString::fromUtf8("体积重叠阈值（XYZOverlap）"), 0.0, 1.0, 0.0, 4, 0.05,
                    QString(), QString::fromUtf8("多结果体积重叠去重（当前单结果仅保存）"));
    const char* zoneNames[3] = { "zoneAngleFirst", "zoneAngleSecond", "zoneAngleThird" };
    for (int i = 0; i < 3; ++i)
    {
        const QString base = QString::fromLatin1(zoneNames[i]);
        const QString tag = QString::number(i + 1);
        runSpecs << fsD((base + "Low").toLatin1().constData(), QString::fromUtf8("角度区域 %1 下限（Low）").arg(tag),
                        -360.0, 360.0, -180.0, 2, 5.0, degUnit)
                 << fsD((base + "High").toLatin1().constData(), QString::fromUtf8("角度区域 %1 上限（High）").arg(tag),
                        -360.0, 360.0, 180.0, 2, 5.0, degUnit)
                 << fsD((base + "Overlap").toLatin1().constData(), QString::fromUtf8("角度区域 %1 重叠（Overlap）").arg(tag),
                        0.0, 360.0, 0.0, 2, 5.0, degUnit);
    }
    const char* poseNames[6] = { "startPoseX", "startPoseY", "startPoseZ", "startPoseRx", "startPoseRy", "startPoseRz" };
    const char* poseLabels[6] = { "起始位姿 X", "起始位姿 Y", "起始位姿 Z",
                                  "起始位姿 Rx", "起始位姿 Ry", "起始位姿 Rz" };
    for (int i = 0; i < 6; ++i)
    {
        if (i < 3)
            runSpecs << fsD(poseNames[i], QString::fromUtf8(poseLabels[i]), -1000.0, 1000.0, 0.0, 4, 0.005, mUnit);
        else
            runSpecs << fsD(poseNames[i], QString::fromUtf8(poseLabels[i]), -360.0, 360.0, 0.0, 2, 5.0, degUnit);
    }
    tabs->addTab(makeFormPage(runSpecs, QString::fromUtf8(
        "角度区域：三个角度轴（EulerXYZ 为 Rx/Ry/Rz；EulerZYZMovingAxes 为 ZYZ 欧拉角）的 Low/High/Overlap，"
        "界面单位为度、内部按弧度保存。起始位姿仅在 RunMode=RefineStartPose 时使用。")), QString::fromUtf8("运行参数"));

    // ---- 搜索区域 ----
    tabs->addTab(makeFormPage({
        fsC("searchRegionShape", QString::fromUtf8("搜索区域形状"), {
                { QString::fromUtf8("整个输入（SearchWholeInput）"), PointCloudRegistrationTool::SearchWholeInput },
                { QString::fromUtf8("Cog3DBox（框选）"), PointCloudRegistrationTool::SearchBox } },
            PointCloudRegistrationTool::SearchWholeInput),
    }, QString::fromUtf8("搜索区域形状=Cog3DBox 时只使用搜索框内的输入点，并在点云视窗显示可拖动搜索框（SearchRegion）；"
                  "位置约束 Origin/BoundingBoxCorners 也以该搜索框判定。")), QString::fromUtf8("搜索区域"));

    // ---- 图形 ----
    tabs->addTab(makeGraphicTab(QString::fromUtf8(
        "训练区域框（TrainRegion）始终可编辑；搜索区域形状=Cog3DBox 时另有可编辑搜索框（SearchRegion）。"
        "在点云视窗拖动角点调整；选中图形后可在下方属性中精确修改。结果图形：位姿三轴、位姿标签、结果边界框。")),
        QString::fromUtf8("图形"));

    // ---- 结果 ----
    tabs->addTab(makeVpResultTab(true), QString::fromUtf8("结果"));
    return tabs;
}

// ---- 深度图读取（DepthImageSourceTool）：路径控件 + 按 model 联动两组尺度/内参 ----
QWidget* PointCloudToolWidget::buildDepthSourcePage()
{
    auto* inner = new QWidget;
    auto* vl = new QVBoxLayout(inner);
    vl->setContentsMargins(6, 6, 6, 6);
    vl->setSpacing(5);
    auto* form = newForm();

    auto addPathRow = [this, form, inner](const char* key, const QString& label, const QString& placeholder) {
        auto* row = new QHBoxLayout;
        auto* edit = new QLineEdit(inner);
        edit->setPlaceholderText(placeholder);
        auto* btn = new QPushButton(QString::fromUtf8("浏览..."), inner);
        btn->setMaximumWidth(64);
        row->addWidget(edit, 1);
        row->addWidget(btn, 0);
        form->addRow(new QLabel(label, inner), row);
        m_dyn.insert(QString::fromLatin1(key), edit);
        connect(btn, &QPushButton::clicked, this, [this, edit]() {
            const QString path = QFileDialog::getOpenFileName(
                this, QString::fromUtf8("选择图像文件"), vfpath::toAbsolute(edit->text()),
                QString::fromUtf8("图像文件 (*.png *.tif *.tiff *.bmp);;所有文件 (*)"));
            if (path.isEmpty())
                return;
            edit->setText(vfpath::toRelative(path));
            // 程序 setText 不触发 editingFinished：这里显式应用，colorPath 变了还会重建终端
            applyFromWidgets();
            updateDynEnable();
            autoRunIfReady();
        });
    };
    addPathRow("depthPath", QString::fromUtf8("深度图路径（depthPath）"),
               QString::fromUtf8("16U / 32F 单通道 PNG"));
    addPathRow("colorPath", QString::fromUtf8("彩色图路径（colorPath，可选）"),
               QString::fromUtf8("对齐彩色图；非空才声明 ColorImage 输出"));

    appendSpecs(form, inner, {
        fsC("model", QString::fromUtf8("坐标模型（model）"), {
                { QString::fromUtf8("ScaleOffset（栅格尺度）"), DepthImageSourceTool::ModelScaleOffset },
                { QString::fromUtf8("Pinhole（针孔内参）"), DepthImageSourceTool::ModelPinhole } },
            DepthImageSourceTool::ModelScaleOffset,
            QString::fromUtf8("ScaleOffset 用 xScale/yScale/xOffset/yOffset；Pinhole 用 fx/fy/cx/cy")),
        fsD("xScale", QString::fromUtf8("X 尺度（米/像素）"), 0.0, 1.0, 0.0, 6, 0.0001, QStringLiteral(" m/px")),
        fsD("yScale", QString::fromUtf8("Y 尺度（米/像素）"), 0.0, 1.0, 0.0, 6, 0.0001, QStringLiteral(" m/px")),
        fsD("xOffset", QString::fromUtf8("X 偏移"), -1000.0, 1000.0, 0.0, 4, 0.01, QStringLiteral(" m")),
        fsD("yOffset", QString::fromUtf8("Y 偏移"), -1000.0, 1000.0, 0.0, 4, 0.01, QStringLiteral(" m")),
        fsD("fx", QString::fromUtf8("fx（像素）"), 0.0, 1e7, 0.0, 3, 1.0),
        fsD("fy", QString::fromUtf8("fy（像素）"), 0.0, 1e7, 0.0, 3, 1.0),
        fsD("cx", QString::fromUtf8("cx（像素）"), -1e7, 1e7, 0.0, 3, 1.0),
        fsD("cy", QString::fromUtf8("cy（像素）"), -1e7, 1e7, 0.0, 3, 1.0),
        fsD("zScale", QString::fromUtf8("Z 尺度（米/原始单位）"), 0.0, 1000.0, 0.0, 6, 0.0001,
            QString(), QString::fromUtf8("depth(米) = raw * zScale + zOffset；8U/16U 必须填")),
        fsD("zOffset", QString::fromUtf8("Z 偏移"), -1000.0, 1000.0, 0.0, 4, 0.01, QStringLiteral(" m")),
        fsD("invalidRaw", QString::fromUtf8("无效原始值（invalidRaw）"), -1e9, 1e9, 0.0, 0, 1.0,
            QString(), QString::fromUtf8("等于该原始值的像素记为无效（常见 0 或 65535）")),
        fsS("coordinateSpace", QString::fromUtf8("坐标空间"), QStringLiteral("Sensor3D")),
    });

    auto* hint = new QLabel(QString::fromUtf8(
        "读 16U / 32F 单通道 PNG 生成深度图（32F 直接作 Z，NaN 保留；16U/8U 按 zScale/zOffset 换算，"
        "raw==invalidRaw 记无效）。尺度与内参全显式，不填就执行报错；colorPath 非空才在输出里声明 ColorImage。"),
        inner);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#777;"));
    vl->addLayout(form);
    vl->addWidget(hint);
    vl->addStretch(1);
    return makeScrollPage(inner);
}

double PointCloudToolWidget::dynD(const QString& key) const
{
    if (const auto* s = qobject_cast<QDoubleSpinBox*>(m_dyn.value(key)))
        return s->value();
    return 0.0;
}

int PointCloudToolWidget::dynI(const QString& key) const
{
    if (const auto* s = qobject_cast<QSpinBox*>(m_dyn.value(key)))
        return s->value();
    return 0;
}

bool PointCloudToolWidget::dynB(const QString& key) const
{
    if (const auto* c = qobject_cast<QCheckBox*>(m_dyn.value(key)))
        return c->isChecked();
    return false;
}

int PointCloudToolWidget::dynC(const QString& key) const
{
    if (const auto* c = qobject_cast<QComboBox*>(m_dyn.value(key)))
        return c->currentData().toInt();
    return 0;
}

QString PointCloudToolWidget::dynS(const QString& key) const
{
    if (const auto* e = qobject_cast<QLineEdit*>(m_dyn.value(key)))
        return e->text();
    return QString();
}

void PointCloudToolWidget::dynSetD(const QString& key, double v)
{
    if (auto* s = qobject_cast<QDoubleSpinBox*>(m_dyn.value(key)))
        s->setValue(v);
}

void PointCloudToolWidget::dynSetI(const QString& key, int v)
{
    if (auto* s = qobject_cast<QSpinBox*>(m_dyn.value(key)))
        s->setValue(v);
}

void PointCloudToolWidget::dynSetB(const QString& key, bool v)
{
    if (auto* c = qobject_cast<QCheckBox*>(m_dyn.value(key)))
        c->setChecked(v);
}

void PointCloudToolWidget::dynSetC(const QString& key, int v)
{
    if (auto* c = qobject_cast<QComboBox*>(m_dyn.value(key)))
    {
        const int idx = c->findData(v);
        c->setCurrentIndex(idx < 0 ? 0 : idx);
    }
}

void PointCloudToolWidget::dynSetS(const QString& key, const QString& v)
{
    if (auto* e = qobject_cast<QLineEdit*>(m_dyn.value(key)))
        e->setText(v);
}

// ---------------------------------------------------------------------------
// 平面估计：采样点表
// ---------------------------------------------------------------------------
void PointCloudToolWidget::refreshSampleTable()
{
    if (!m_sampleTable)
        return;
    auto* t = dynamic_cast<PointCloudPlaneFitTool*>(m_tool);
    if (!t)
        return;
    const bool prev = m_updating;
    m_updating = true;
    const int n = t->numPoints();
    m_sampleTable->setRowCount(n);
    for (int i = 0; i < n; ++i)
    {
        m_sampleTable->setItem(i, 0, new QTableWidgetItem(QString::number(t->getPointX(i), 'f', 4)));
        m_sampleTable->setItem(i, 1, new QTableWidgetItem(QString::number(t->getPointY(i), 'f', 4)));
    }
    m_updating = prev;
}

void PointCloudToolWidget::addSamplePoint()
{
    auto* t = dynamic_cast<PointCloudPlaneFitTool*>(m_tool);
    if (!t)
        return;
    double x = 0.0, y = 0.0;
    {
        const FPointCloudPtr cp = fetchMainInputCloud(m_host);
        if (cp && !cp->empty())
        {
            const FPointCloud& c = *cp;
            double mnx = 1e300, mxx = -1e300, mny = 1e300, mxy = -1e300;
            for (size_t i = 0; i < c.size(); ++i)
            {
                const double px = static_cast<double>(c.x(i));
                const double py = static_cast<double>(c.y(i));
                mnx = std::min(mnx, px); mxx = std::max(mxx, px);
                mny = std::min(mny, py); mxy = std::max(mxy, py);
            }
            x = (mnx + mxx) * 0.5;
            y = (mny + mxy) * 0.5;
        }
    }
    t->addPoint(x, y);
    refreshSampleTable();
    if (m_sampleTable)
        m_sampleTable->selectRow(t->numPoints() - 1);
    sync3DGraphics();
}

void PointCloudToolWidget::deleteSamplePoint()
{
    auto* t = dynamic_cast<PointCloudPlaneFitTool*>(m_tool);
    if (!t || !m_sampleTable)
        return;
    const int row = m_sampleTable->currentRow();
    if (row < 0 || row >= t->numPoints())
        return;
    t->deletePoint(row);
    refreshSampleTable();
    sync3DGraphics();
}

// ---------------------------------------------------------------------------
// 横截面：运算符表与算子参数
// ---------------------------------------------------------------------------
int PointCloudToolWidget::selectedOperatorRow() const
{
    if (!m_opTable)
        return -1;
    return m_opTable->currentRow();
}

void PointCloudToolWidget::setOpRowVisible(const QString& key, bool on)
{
    const auto it = m_opRows.constFind(key);
    if (it == m_opRows.constEnd())
        return;
    if (it.value().first)
        it.value().first->setVisible(on);
    if (it.value().second)
        it.value().second->setVisible(on);
}

void PointCloudToolWidget::refreshOperatorTable()
{
    if (!m_opTable)
        return;
    auto* t = dynamic_cast<PointCloudSectionTool*>(m_tool);
    if (!t)
        return;
    const bool prev = m_updating;
    m_updating = true;
    const int count = t->operatorCount();
    m_opTable->setRowCount(count);
    for (int i = 0; i < count; ++i)
    {
        const auto* op = t->operatorAt(i);
        const auto* res = t->opResult(i);
        m_opTable->setItem(i, 0, new QTableWidgetItem(QString::number(i + 1)));
        m_opTable->setItem(i, 1, new QTableWidgetItem(QString::fromLatin1(PointCloudSectionTool::operatorTypeName(op->type))));
        m_opTable->setItem(i, 2, new QTableWidgetItem(QString::fromStdString(op->name)));
        const int st = res ? res->status : PointCloudSectionTool::StatusNotRun;
        auto* stItem = new QTableWidgetItem(opStatusName(st));
        stItem->setForeground(st == PointCloudSectionTool::StatusPassed
                                  ? QColor(0x1f, 0x7a, 0x3d)
                                  : (st == PointCloudSectionTool::StatusNotRun ? QColor(0x88, 0x88, 0x88)
                                                                               : QColor(0xb2, 0x6a, 0x00)));
        m_opTable->setItem(i, 3, stItem);
        m_opTable->setItem(i, 4, new QTableWidgetItem(opResultText(op->type, res)));
    }
    m_updating = prev;
}

void PointCloudToolWidget::updateOperatorRows()
{
    for (auto it = m_opRows.constBegin(); it != m_opRows.constEnd(); ++it)
        setOpRowVisible(it.key(), false);
    auto* t = dynamic_cast<PointCloudSectionTool*>(m_tool);
    const int row = selectedOperatorRow();
    if (!t || row < 0 || row >= t->operatorCount())
    {
        if (m_opParamBox)
            m_opParamBox->setVisible(false);
        return;
    }
    if (m_opParamBox)
        m_opParamBox->setVisible(true);
    const auto* op = t->operatorAt(row);
    const int ty = op->type;
    if (auto* pc = qobject_cast<QComboBox*>(m_opDyn.value(QStringLiteral("op.pointType"))))
    {
        const int cur = pc->currentData().toInt();
        const bool prev = m_updating;
        m_updating = true;
        pc->clear();
        if (ty == PointCloudSectionTool::OpPointAreaResult)
        {
            pc->addItem(QStringLiteral("Left"), 0);
            pc->addItem(QStringLiteral("Right"), 1);
            pc->addItem(QStringLiteral("FarthestAbove"), 2);
            pc->addItem(QStringLiteral("ClosestAbove"), 3);
            pc->addItem(QStringLiteral("FarthestBelow"), 4);
            pc->addItem(QStringLiteral("ClosestBelow"), 5);
        }
        else
        {
            pc->addItem(QStringLiteral("Top"), 0);
            pc->addItem(QStringLiteral("Bottom"), 1);
            pc->addItem(QStringLiteral("Left"), 2);
            pc->addItem(QStringLiteral("Right"), 3);
            pc->addItem(QStringLiteral("Mean"), 4);
            pc->addItem(QStringLiteral("TopLeft"), 5);
            pc->addItem(QStringLiteral("TopRight"), 6);
            pc->addItem(QStringLiteral("BottomLeft"), 7);
            pc->addItem(QStringLiteral("BottomRight"), 8);
        }
        const int idx = pc->findData(cur);
        pc->setCurrentIndex(idx < 0 ? 0 : idx);
        m_updating = prev;
    }
    auto show = [this](std::initializer_list<const char*> keys) {
        for (const char* k : keys)
            setOpRowVisible(QString::fromLatin1(k), true);
    };
    show({ "op.name", "op.tol0Enabled", "op.tol0Min", "op.tol0Max",
           "op.tol1Enabled", "op.tol1Min", "op.tol1Max",
           "op.combineGraphicsEnabled", "op.inputGraphicsEnabled", "op.outputGraphicsEnabled" });
    switch (ty)
    {
    case PointCloudSectionTool::OpExtractPoint:
        show({ "op.regionCenterX", "op.regionCenterY", "op.regionSideX", "op.regionSideY", "op.regionRotationDeg",
               "op.pointType", "op.directionMode" });
        if (op->directionMode == PointCloudSectionTool::DirectionFromAngle)
            show({ "op.directionAngleDeg" });
        else if (op->directionMode == PointCloudSectionTool::DirectionFromLineSegment)
            show({ "op.input1", "op.lineSegmentDirection" });
        break;
    case PointCloudSectionTool::OpExtractLineSegment:
    case PointCloudSectionTool::OpExtractCircleFit:
        show({ "op.regionCenterX", "op.regionCenterY", "op.regionSideX", "op.regionSideY", "op.regionRotationDeg" });
        break;
    case PointCloudSectionTool::OpExtractCornerV2:
        show({ "op.regionCenterX", "op.regionCenterY", "op.regionSideX", "op.regionSideY", "op.regionRotationDeg",
               "op.cornerType", "op.lineFitLength", "op.lineFitSpacing", "op.minCornerAngle", "op.maxCornerAngle",
               "op.cornerIndex", "op.sortType", "op.maxGapToFill", "op.stopLineFitAtGap" });
        break;
    case PointCloudSectionTool::OpDistancePointPoint:
        show({ "op.input1", "op.input2", "op.distanceType" });
        break;
    case PointCloudSectionTool::OpDistancePointLine:
        show({ "op.input1", "op.input2", "op.nearestType" });
        break;
    case PointCloudSectionTool::OpAngleLineLine:
        show({ "op.input1", "op.input2", "op.supplementaryAngle" });
        break;
    case PointCloudSectionTool::OpAreaLineSegments:
        show({ "op.lineSegmentNames", "op.areaReference", "op.areaSide", "op.areaHeightThreshold",
               "op.areaMaxFillLength", "op.regionCenterX", "op.regionCenterY", "op.regionSideX",
               "op.regionSideY", "op.regionRotationDeg" });
        break;
    case PointCloudSectionTool::OpIntersectLineLine:
    case PointCloudSectionTool::OpLineSegmentPointPoint:
    case PointCloudSectionTool::OpMidpointPointPoint:
        show({ "op.input1", "op.input2" });
        break;
    case PointCloudSectionTool::OpPointLineSegment:
        show({ "op.input1", "op.lineSegmentPoint" });
        break;
    case PointCloudSectionTool::OpNearestPoint:
        show({ "op.input1", "op.input2", "op.nearestType" });
        break;
    case PointCloudSectionTool::OpPointCircle:
        show({ "op.input1" });
        break;
    case PointCloudSectionTool::OpPointAreaResult:
        show({ "op.input1", "op.pointType" });
        break;
    default:
        break;
    }
}

void PointCloudToolWidget::reloadOperatorFields(int row)
{
    auto* t = dynamic_cast<PointCloudSectionTool*>(m_tool);
    if (!t)
        return;
    const bool prev = m_updating;
    m_updating = true;
    const auto* op = (row >= 0 && row < t->operatorCount()) ? t->operatorAt(row) : nullptr;
    if (!op)
    {
        m_updating = prev;
        updateOperatorRows();
        return;
    }
    auto setD = [this](const char* k, double v) {
        if (auto* s = qobject_cast<QDoubleSpinBox*>(m_opDyn.value(QString::fromLatin1(k))))
            s->setValue(v);
    };
    auto setI = [this](const char* k, int v) {
        if (auto* s = qobject_cast<QSpinBox*>(m_opDyn.value(QString::fromLatin1(k))))
            s->setValue(v);
    };
    auto setB = [this](const char* k, bool v) {
        if (auto* c = qobject_cast<QCheckBox*>(m_opDyn.value(QString::fromLatin1(k))))
            c->setChecked(v);
    };
    auto setC = [this](const char* k, int v) {
        if (auto* c = qobject_cast<QComboBox*>(m_opDyn.value(QString::fromLatin1(k))))
        {
            const int i = c->findData(v);
            c->setCurrentIndex(i < 0 ? 0 : i);
        }
    };
    auto setT = [this](const char* k, const QString& v) {
        if (auto* e = qobject_cast<QLineEdit*>(m_opDyn.value(QString::fromLatin1(k))))
            e->setText(v);
    };
    auto setInput = [&](const char* k, const std::string& cur) {
        auto* c = qobject_cast<QComboBox*>(m_opDyn.value(QString::fromLatin1(k)));
        if (!c)
            return;
        c->clear();
        c->addItem(QString::fromUtf8("（无）"), QString());
        for (int j = 0; j < row; ++j)
        {
            const QString nm = QString::fromStdString(t->operatorAt(j)->name);
            c->addItem(nm, nm);
        }
        int idx = c->findData(QString::fromStdString(cur));
        if (idx < 0 && !cur.empty())
        {
            c->addItem(QString::fromStdString(cur), QString::fromStdString(cur));
            idx = c->count() - 1;
        }
        c->setCurrentIndex(idx < 0 ? 0 : idx);
    };

    setT("op.name", QString::fromStdString(op->name));
    setInput("op.input1", op->input1);
    setInput("op.input2", op->input2);
    setD("op.regionCenterX", op->regionCenterX);
    setD("op.regionCenterY", op->regionCenterY);
    setD("op.regionSideX", op->regionSideX);
    setD("op.regionSideY", op->regionSideY);
    setD("op.regionRotationDeg", op->regionRotationDeg);
    setC("op.pointType", op->pointType);
    setC("op.directionMode", op->directionMode);
    setD("op.directionAngleDeg", op->directionAngle * 180.0 / kVpPi);
    setC("op.lineSegmentDirection", op->lineSegmentDirection);
    setC("op.cornerType", op->cornerType);
    setD("op.lineFitLength", op->lineFitLength);
    setD("op.lineFitSpacing", op->lineFitSpacing);
    setD("op.minCornerAngle", op->minCornerAngle);
    setD("op.maxCornerAngle", op->maxCornerAngle);
    setI("op.cornerIndex", op->cornerIndex);
    setC("op.sortType", op->sortType);
    setD("op.maxGapToFill", op->maxGapToFill);
    setB("op.stopLineFitAtGap", op->stopLineFitAtGap);
    setC("op.distanceType", op->distanceType);
    setC("op.nearestType", op->nearestType);
    setC("op.lineSegmentPoint", op->lineSegmentPoint);
    setB("op.supplementaryAngle", op->supplementaryAngle);
    setT("op.lineSegmentNames", QString::fromStdString(op->lineSegmentNames));
    setC("op.areaReference", op->areaReference);
    setC("op.areaSide", op->areaSide);
    setD("op.areaHeightThreshold", op->areaHeightThreshold);
    setD("op.areaMaxFillLength", op->areaMaxFillLength);
    setB("op.tol0Enabled", op->tol[0].enabled);
    setD("op.tol0Min", op->tol[0].min);
    setD("op.tol0Max", op->tol[0].max);
    setB("op.tol1Enabled", op->tol[1].enabled);
    setD("op.tol1Min", op->tol[1].min);
    setD("op.tol1Max", op->tol[1].max);
    setB("op.combineGraphicsEnabled", op->combineGraphicsEnabled);
    setB("op.inputGraphicsEnabled", op->inputGraphicsEnabled);
    setB("op.outputGraphicsEnabled", op->outputGraphicsEnabled);
    m_updating = prev;
    updateOperatorRows();
}

void PointCloudToolWidget::applyOperatorFields()
{
    auto* t = dynamic_cast<PointCloudSectionTool*>(m_tool);
    if (!t)
        return;
    const int row = selectedOperatorRow();
    auto* op = (row >= 0 && row < t->operatorCount()) ? t->operatorAt(row) : nullptr;
    if (!op)
        return;
    auto D = [this](const char* k) {
        auto* s = qobject_cast<QDoubleSpinBox*>(m_opDyn.value(QString::fromLatin1(k)));
        return s ? s->value() : 0.0;
    };
    auto I = [this](const char* k) {
        auto* s = qobject_cast<QSpinBox*>(m_opDyn.value(QString::fromLatin1(k)));
        return s ? s->value() : 0;
    };
    auto B = [this](const char* k) {
        auto* c = qobject_cast<QCheckBox*>(m_opDyn.value(QString::fromLatin1(k)));
        return c ? c->isChecked() : false;
    };
    auto C = [this](const char* k) {
        auto* c = qobject_cast<QComboBox*>(m_opDyn.value(QString::fromLatin1(k)));
        return c ? c->currentData().toInt() : 0;
    };
    auto TXT = [this](const char* k) -> QString {
        const QWidget* w = m_opDyn.value(QString::fromLatin1(k));
        if (const auto* c = qobject_cast<const QComboBox*>(w))
            return c->currentData().toString();
        if (const auto* e = qobject_cast<const QLineEdit*>(w))
            return e->text();
        return QString();
    };
    op->name = TXT("op.name").trimmed().toStdString();
    op->input1 = TXT("op.input1").toStdString();
    op->input2 = TXT("op.input2").toStdString();
    op->regionCenterX = D("op.regionCenterX");
    op->regionCenterY = D("op.regionCenterY");
    op->regionSideX = D("op.regionSideX");
    op->regionSideY = D("op.regionSideY");
    op->regionRotationDeg = D("op.regionRotationDeg");
    op->pointType = C("op.pointType");
    op->directionMode = C("op.directionMode");
    op->directionAngle = D("op.directionAngleDeg") * kVpPi / 180.0;
    op->lineSegmentDirection = C("op.lineSegmentDirection");
    op->cornerType = C("op.cornerType");
    op->lineFitLength = D("op.lineFitLength");
    op->lineFitSpacing = D("op.lineFitSpacing");
    op->minCornerAngle = D("op.minCornerAngle");
    op->maxCornerAngle = D("op.maxCornerAngle");
    op->cornerIndex = I("op.cornerIndex");
    op->sortType = C("op.sortType");
    op->maxGapToFill = D("op.maxGapToFill");
    op->stopLineFitAtGap = B("op.stopLineFitAtGap");
    op->distanceType = C("op.distanceType");
    op->nearestType = C("op.nearestType");
    op->lineSegmentPoint = C("op.lineSegmentPoint");
    op->supplementaryAngle = B("op.supplementaryAngle");
    op->lineSegmentNames = TXT("op.lineSegmentNames").trimmed().toStdString();
    op->areaReference = C("op.areaReference");
    op->areaSide = C("op.areaSide");
    op->areaHeightThreshold = D("op.areaHeightThreshold");
    op->areaMaxFillLength = D("op.areaMaxFillLength");
    op->tol[0].enabled = B("op.tol0Enabled");
    op->tol[0].min = D("op.tol0Min");
    op->tol[0].max = D("op.tol0Max");
    op->tol[1].enabled = B("op.tol1Enabled");
    op->tol[1].min = D("op.tol1Min");
    op->tol[1].max = D("op.tol1Max");
    op->combineGraphicsEnabled = B("op.combineGraphicsEnabled");
    op->inputGraphicsEnabled = B("op.inputGraphicsEnabled");
    op->outputGraphicsEnabled = B("op.outputGraphicsEnabled");
}

void PointCloudToolWidget::onOperatorFieldChanged()
{
    if (m_updating || m_kind != Kind::Section || !m_tool)
        return;
    applyOperatorFields();
    refreshOperatorTable();
    updateOperatorRows();
    sync3DGraphics();
    autoRunIfReady();
}

void PointCloudToolWidget::addOperatorFromUi()
{
    auto* t = dynamic_cast<PointCloudSectionTool*>(m_tool);
    if (!t || !m_opTypeCombo)
        return;
    const int idx = t->addOperator(m_opTypeCombo->currentData().toInt());
    refreshOperatorTable();
    if (m_opTable)
        m_opTable->selectRow(idx);
    reloadOperatorFields(idx);
    autoRunIfReady();
}

void PointCloudToolWidget::removeOperatorFromUi()
{
    auto* t = dynamic_cast<PointCloudSectionTool*>(m_tool);
    const int row = selectedOperatorRow();
    if (!t || row < 0 || row >= t->operatorCount())
        return;
    t->removeOperator(row);
    refreshOperatorTable();
    const int n = t->operatorCount();
    const int next = n == 0 ? -1 : std::min(row, n - 1);
    if (next >= 0 && m_opTable)
    {
        m_opTable->selectRow(next);
        reloadOperatorFields(next);
    }
    else
    {
        reloadOperatorFields(-1);
    }
    autoRunIfReady();
}

void PointCloudToolWidget::moveOperatorFromUi(int delta)
{
    auto* t = dynamic_cast<PointCloudSectionTool*>(m_tool);
    const int row = selectedOperatorRow();
    if (!t || row < 0 || row >= t->operatorCount())
        return;
    const int target = row + delta;
    if (target < 0 || target >= t->operatorCount())
        return;
    t->moveOperator(row, delta);
    refreshOperatorTable();
    if (m_opTable)
        m_opTable->selectRow(target);
    reloadOperatorFields(target);
    autoRunIfReady();
}

// ---------------------------------------------------------------------------
// 3D PatMax：训练 / 原点
// ---------------------------------------------------------------------------
void PointCloudToolWidget::updateTrainStatus()
{
    if (!m_trainStatusLabel || m_kind != Kind::Registration)
        return;
    auto* t = dynamic_cast<PointCloudRegistrationTool*>(m_tool);
    if (!t)
        return;
    const bool ok = t->trained();
    const QString note = QString::fromStdString(t->trainNote());
    m_trainStatusLabel->setText(QString::fromUtf8("Trained：%1%2")
                                    .arg(ok ? QString::fromUtf8("是") : QString::fromUtf8("否"),
                                         note.isEmpty() ? QString() : QString::fromUtf8("（%1）").arg(note)));
    m_trainStatusLabel->setStyleSheet(ok ? QStringLiteral("color:#1f7a3d;") : QStringLiteral("color:#b26a00;"));
}

void PointCloudToolWidget::trainFromUi()
{
    auto* t = dynamic_cast<PointCloudRegistrationTool*>(m_tool);
    if (!t)
        return;
    auto fetchCloud = [this](const char* pin) -> FPointCloudPtr {
        if (!m_host)
            return FPointCloudPtr();
        NodeData d;
        if (!m_host->fetchInput(pin, &d))
            return FPointCloudPtr();
        return cloudFromNodeData(d);
    };
    FPointCloudPtr cloud;
    if (t->trainFromInput())
        cloud = fetchMainInputCloud(m_host); // InputImage 优先，回落 InputCloud
    else
        cloud = fetchCloud("TrainVisionData");
    std::string err;
    const bool ok = t->trainWithCloud(cloud, &err);
    updateTrainStatus();
    if (ok)
        showStatus(QString::fromStdString(t->trainNote()));
    else
        showStatus(QString::fromStdString(err.empty() ? t->trainNote() : err), true);
}

void PointCloudToolWidget::untrainFromUi()
{
    auto* t = dynamic_cast<PointCloudRegistrationTool*>(m_tool);
    if (!t)
        return;
    t->untrain();
    updateTrainStatus();
    showStatus(QString::fromUtf8("已清除训练状态（Trained=false）"));
}

void PointCloudToolWidget::resetOriginFromUi(bool alignToCloud)
{
    auto* t = dynamic_cast<PointCloudRegistrationTool*>(m_tool);
    if (!t)
        return;
    double x = 0.0, y = 0.0, z = 0.0;
    if (alignToCloud)
    {
        const FPointCloudPtr cp = fetchMainInputCloud(m_host);
        if (cp && !cp->empty())
        {
            const FPointCloud& c = *cp;
            double mn[3] = { 1e300, 1e300, 1e300 }, mx[3] = { -1e300, -1e300, -1e300 };
            for (size_t i = 0; i < c.size(); ++i)
            {
                const double v[3] = { c.x(i), c.y(i), c.z(i) };
                for (int k = 0; k < 3; ++k)
                {
                    mn[k] = std::min(mn[k], v[k]);
                    mx[k] = std::max(mx[k], v[k]);
                }
            }
            x = (mn[0] + mx[0]) * 0.5;
            y = (mn[1] + mx[1]) * 0.5;
            z = (mn[2] + mx[2]) * 0.5;
        }
    }
    t->setOrigin(x, y, z, 0.0, 0.0, 0.0);
    const bool prev = m_updating;
    m_updating = true;
    dynSetD("originX", x);
    dynSetD("originY", y);
    dynSetD("originZ", z);
    dynSetD("originRx", 0.0);
    dynSetD("originRy", 0.0);
    dynSetD("originRz", 0.0);
    m_updating = prev;
    sync3DGraphics();
    autoRunIfReady();
}

void PointCloudToolWidget::syncGeometryFieldsFromTool()
{
    if (!m_tool || m_dyn.isEmpty())
        return;
    const bool prev = m_updating;
    m_updating = true;
    switch (m_kind)
    {
    case Kind::PlaneFit:
    {
        auto* t = static_cast<PointCloudPlaneFitTool*>(m_tool);
        dynSetC("regionShape", t->regionShape());
        dynSetD("regionCenterX", t->regionCenterX());
        dynSetD("regionCenterY", t->regionCenterY());
        dynSetD("regionSideXLength", t->regionSideX());
        dynSetD("regionSideYLength", t->regionSideY());
        dynSetD("regionRotationDeg", t->regionRotationDeg());
        m_updating = prev;
        refreshSampleTable();
        break;
    }
    case Kind::HeightCalc:
    {
        auto* t = static_cast<PointCloudHeightTool*>(m_tool);
        dynSetC("regionShape", t->regionShape());
        dynSetD("regionCenterX", t->regionCenterX());
        dynSetD("regionCenterY", t->regionCenterY());
        dynSetD("regionSideXLength", t->regionSideX());
        dynSetD("regionSideYLength", t->regionSideY());
        dynSetD("regionRotationDeg", t->regionRotationDeg());
        break;
    }
    case Kind::Volume:
    {
        auto* t = static_cast<PointCloudVolumeTool*>(m_tool);
        dynSetC("regionShape", t->regionShape());
        dynSetD("regionCenterX", t->regionCenterX());
        dynSetD("regionCenterY", t->regionCenterY());
        dynSetD("regionSideXLength", t->regionSideX());
        dynSetD("regionSideYLength", t->regionSideY());
        dynSetD("regionRotationDeg", t->regionRotationDeg());
        break;
    }
    case Kind::Section:
    {
        auto* t = static_cast<PointCloudSectionTool*>(m_tool);
        dynSetC("profileRegionShape", t->profileRegionShape());
        dynSetD("profileCenterX", t->profileCenterX());
        dynSetD("profileCenterY", t->profileCenterY());
        dynSetD("profileSideXLength", t->profileSideX());
        dynSetD("profileSideYLength", t->profileSideY());
        dynSetD("profileRotationDeg", t->profileRotationDeg());
        break;
    }
    default:
        break;
    }
    m_updating = prev;
    updateDynEnable();
}


void PointCloudToolWidget::updateDynEnable()
{
    auto setEn = [this](const char* key, bool on) {
        if (QWidget* w = m_dyn.value(QString::fromLatin1(key)))
            w->setEnabled(on);
    };
    if (m_kind == Kind::PlaneFit)
    {
        const bool area = dynC("fitMethod") == PointCloudPlaneFitTool::FitArea;
        const bool rect = area && dynC("regionShape") == PointCloudPlaneFitTool::RectangleAffine;
        setEn("regionShape", area);
        setEn("regionMode", rect);
        for (const char* k : { "regionCenterX", "regionCenterY", "regionSideXLength",
                               "regionSideYLength", "regionRotationDeg" })
            setEn(k, rect);
        const bool points = !area;
        setEn("zLookupMethod", points);
        const bool nb = points && dynC("zLookupMethod") != PointCloudPlaneFitTool::SinglePixel;
        setEn("neighborhoodSizeXInPixels", nb);
        setEn("neighborhoodSizeYInPixels", nb);
        const bool ransac = dynC("robustFitTechnique") == PointCloudPlaneFitTool::AdaptiveRANSAC;
        for (const char* k : { "distanceThreshold", "assurance", "worstCaseProportionOutliers",
                               "worstCaseProportionOutliersMode" })
            setEn(k, ransac);
        setEn("timeout", dynB("timeoutEnabled"));
    }
    else if (m_kind == Kind::HeightCalc)
    {
        const bool en = dynB("heightRangeFilterEnabled");
        for (const char* k : { "heightRangeFilterLow", "heightRangeFilterHigh", "heightRangeFilterMode" })
            setEn(k, en);
        const bool rect = dynC("regionShape") == PointCloudHeightTool::RectangleAffine;
        setEn("regionMode", rect);
        for (const char* k : { "regionCenterX", "regionCenterY", "regionSideXLength",
                               "regionSideYLength", "regionRotationDeg" })
            setEn(k, rect);
    }
    else if (m_kind == Kind::Volume)
    {
        const bool rect = dynC("regionShape") == PointCloudVolumeTool::RectangleAffine;
        setEn("regionMode", rect);
        for (const char* k : { "regionCenterX", "regionCenterY", "regionSideXLength",
                               "regionSideYLength", "regionRotationDeg" })
            setEn(k, rect);
    }
    else if (m_kind == Kind::Section)
    {
        const bool rect = dynC("profileRegionShape") == PointCloudSectionTool::RegionRectangleAffine;
        for (const char* k : { "profileCenterX", "profileCenterY", "profileSideXLength",
                               "profileSideYLength", "profileRotationDeg" })
            setEn(k, rect);
        const int sel = dynC("profileSpaceSelection");
        setEn("profileExistingSpaceName", sel == PointCloudSectionTool::ProfileSpaceExisting);
        const bool isNew = sel == PointCloudSectionTool::ProfileSpaceNew;
        for (const char* k : { "profileNewSpaceName", "profileSpaceOffsetX", "profileSpaceOffsetY",
                               "profileSpaceRotationDeg" })
            setEn(k, isNew);
    }
    else if (m_kind == Kind::Registration)
    {
        setEn("granularity", !dynB("granularityAutoSelect"));
        setEn("trainTimeoutMs", dynB("trainTimeoutEnabled"));
        setEn("timeoutMs", dynB("timeoutEnabled"));
        const bool refine = dynC("runMode") == PointCloudRegistrationTool::RunRefineStartPose;
        for (const char* k : { "startPoseX", "startPoseY", "startPoseZ",
                               "startPoseRx", "startPoseRy", "startPoseRz" })
            setEn(k, refine);
    }
    else if (m_kind == Kind::DepthSource)
    {
        // model 决定用哪一组标定参数：ScaleOffset 用栅格尺度，Pinhole 用内参
        const bool pinhole = dynC("model") == DepthImageSourceTool::ModelPinhole;
        for (const char* k : { "xScale", "yScale", "xOffset", "yOffset" })
            setEn(k, !pinhole);
        for (const char* k : { "fx", "fy", "cx", "cy" })
            setEn(k, pinhole);
    }
}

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
        if (m_vpGraphicTab && m_vpGraphicTab->layout())
        {
            // VP 页签工具：图形属性嵌入「图形」子页签
            m_graphicBox->setParent(m_vpGraphicTab);
            if (auto* gl = qobject_cast<QVBoxLayout*>(m_vpGraphicTab->layout()))
                gl->insertWidget(0, m_graphicBox, 1);
            m_graphicBox->show();
        }
    }
    m_mainPages->addWidget(m_settingsPage);
    m_mainTabs->addTab(QString::fromUtf8("设置"));

    // 其余（非 VP 页签）3D 工具：图形属性单独成「图形」页签 → 设置/图形/结果/终端，
    // 与 5 主工具的「各自 VP 页签 + 图形子页签」结构对齐（21 个工具一个骨架）。
    if (m_graphicBox && !(m_vpGraphicTab && m_vpGraphicTab->layout()))
    {
        QWidget* graphicPage = new QWidget(m_mainPages);
        auto* gLay = new QVBoxLayout(graphicPage);
        gLay->setContentsMargins(6, 6, 6, 6);
        gLay->setSpacing(4);
        gLay->addWidget(m_graphicBox, 1);
        m_graphicBox->show();
        m_mainPages->addWidget(graphicPage);
        m_mainTabs->addTab(QString::fromUtf8("图形"));
    }

    // ---- 结果页：上半通用输出结果表 / 模板匹配 9 列位姿表 + 输出摘要，
    //      下半 3D 预览（输出点云 + 结果图形，仅当有 3D 数据时显示）----
    m_resultPage = new QWidget(m_mainPages);
    auto* resPageLay = new QVBoxLayout(m_resultPage);
    resPageLay->setContentsMargins(0, 0, 0, 0);
    resPageLay->setSpacing(0);
    auto* resSplit = new QSplitter(Qt::Vertical, m_resultPage);
    resSplit->setChildrenCollapsible(false);
    QWidget* resTop = new QWidget(resSplit);
    auto* resLay = new QVBoxLayout(resTop);
    resLay->setContentsMargins(4, 6, 4, 4);
    resLay->setSpacing(6);
    m_resultInfo = new QLabel(QString::fromUtf8("尚未执行：点「运行」后在此查看结果。"), resTop);
    m_resultInfo->setWordWrap(true);
    m_resultInfo->setStyleSheet(QStringLiteral("color:#555;"));
    resLay->addWidget(m_resultInfo);

    m_resultTable = new QTableWidget(resTop);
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

    m_regResultTable = new QTableWidget(resTop);
    m_regResultTable->setColumnCount(9);
    m_regResultTable->setHorizontalHeaderLabels({
        QStringLiteral("#"), QString::fromUtf8("接受"), QStringLiteral("Score"),
        QStringLiteral("X (m)"), QStringLiteral("Y (m)"), QStringLiteral("Z (m)"),
        QStringLiteral("Rx (°)"), QStringLiteral("Ry (°)"), QStringLiteral("Rz (°)") });
    m_regResultTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_regResultTable->setAlternatingRowColors(true);
    m_regResultTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_regResultTable->verticalHeader()->setVisible(false);
    m_regResultTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_regResultTable->setVisible(false);
    resLay->addWidget(m_regResultTable, 1);

    m_regResultStatus = new QLabel(QString::fromUtf8(
        "运行后显示 3D 模板匹配结果（位姿为模板在实测坐标系中的位置）。"), resTop);
    m_regResultStatus->setWordWrap(true);
    m_regResultStatus->setStyleSheet(QStringLiteral("color:#666;"));
    m_regResultStatus->setVisible(false);
    resLay->addWidget(m_regResultStatus);

    if (ui->m_summary)
    {
        ui->m_summary->setParent(resTop);
        ui->m_summary->setWordWrap(true);
        resLay->addWidget(ui->m_summary, 0);
    }

    // 结果页 3D 预览：显示该工具的输出点云与结果图形（只读，可旋转/平移/缩放）
    m_resultCloud = new PointCloudView(resSplit);
    m_resultCloud->setMinimumHeight(170);
    m_resultCloud->setEdit3DEnabled(false);
    if (m_resultCloud->canvas())
    {
        m_resultCloud->canvas()->setEdit3DEnabled(false);
        m_resultCloud->canvas()->setShowResult3D(VtkCloudView::displayPrefs().showResult3D);
    }
    m_resultCloud->setVisible(false);
    resSplit->addWidget(resTop);
    resSplit->addWidget(m_resultCloud);
    resSplit->setStretchFactor(0, 2);
    resSplit->setStretchFactor(1, 1);
    resSplit->setSizes({ 360, 220 });
    resPageLay->addWidget(resSplit, 1);

    m_mainPages->addWidget(m_resultPage);
    m_mainTabs->addTab(QString::fromUtf8("结果"));

    // ---- 终端页（VisionPro 风格：名称 / 方向 / 类型 / 值 / 描述）----
    m_termPage = new QWidget(m_mainPages);
    auto* termLay = new QVBoxLayout(m_termPage);
    termLay->setContentsMargins(4, 6, 4, 4);
    termLay->setSpacing(6);
    auto* termBtns = new QHBoxLayout;
    termBtns->setSpacing(6);
    auto* addTermBtn = new QPushButton(QString::fromUtf8("添加终端"), m_termPage);
    addTermBtn->setToolTip(QString::fromUtf8("从终端树里挑一个当前隐藏的终端显示到节点上"));
    auto* delTermBtn = new QPushButton(QString::fromUtf8("显示/隐藏"), m_termPage);
    delTermBtn->setToolTip(QString::fromUtf8("切换选中终端在节点上的显示 / 隐藏"));
    auto* renameTermBtn = new QPushButton(QString::fromUtf8("改显示名"), m_termPage);
    renameTermBtn->setToolTip(QString::fromUtf8("只改显示名，终端名不变（连线与记录不受影响）"));
    termBtns->addWidget(addTermBtn);
    termBtns->addWidget(delTermBtn);
    termBtns->addWidget(renameTermBtn);
    termBtns->addStretch(1);
    termLay->addLayout(termBtns);

    m_termTable = new QTableWidget(m_termPage);
    m_termTable->setColumnCount(5);
    m_termTable->setHorizontalHeaderLabels({ QString::fromUtf8("名称"), QString::fromUtf8("方向"),
                                             QString::fromUtf8("类型"), QString::fromUtf8("值"),
                                             QString::fromUtf8("描述") });
    m_termTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_termTable->setAlternatingRowColors(true);
    m_termTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_termTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_termTable->verticalHeader()->setVisible(false);
    m_termTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_termTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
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
        // 用页指针判定而非下标：「图形」页签只在非 VP 页签的工具上存在，下标会错位
        QWidget* page = m_mainPages->widget(idx);
        if (page == m_resultPage)
            refreshResultTable();
        else if (page == m_termPage)
            refreshTerminalPage();
    });
    m_mainTabs->setCurrentIndex(0); // 默认停在「设置」

    // 顶部「显示结果」开关（统一所有 3D 工具；偏好随工程保存）
    m_showResultCheck = new QCheckBox(QString::fromUtf8("显示结果"), this);
    m_showResultCheck->setToolTip(QString::fromUtf8("在点云视窗叠加结果图形（位姿标签 / 拟合中心等）"));
    m_showResultCheck->setChecked(VtkCloudView::displayPrefs().showResult3D);
    if (auto* toolLay = qobject_cast<QHBoxLayout*>(ui->m_toolbar->layout()))
    {
        const int at = toolLay->indexOf(ui->m_runBtn);
        toolLay->insertWidget(at >= 0 ? at + 1 : 0, m_showResultCheck);
    }
    connect(m_showResultCheck, &QCheckBox::toggled, this, [this](bool on) {
        VtkCloudView::displayPrefs().showResult3D = on;
        if (ui->m_cloudView && ui->m_cloudView->canvas())
            ui->m_cloudView->canvas()->setShowResult3D(on);
        if (m_resultCloud && m_resultCloud->canvas())
            m_resultCloud->canvas()->setShowResult3D(on);
    });
    if (ui->m_cloudView && ui->m_cloudView->canvas())
        ui->m_cloudView->canvas()->setShowResult3D(m_showResultCheck->isChecked());

    // 终端页按钮：添加（从终端树挑隐藏终端）/ 显示-隐藏 / 改显示名
    // 添加终端统一走 TerminalPicker（与 2D 面板、节点右键菜单同一个终端树对话框）。
    connect(addTermBtn, &QPushButton::clicked, this, [this]() {
        if (!m_host || !m_tool)
            return;
        std::vector<PortInfo> all = m_host->terminals();
        if (all.empty())
            return;
        const QString toolName = QString::fromStdString(m_tool->ToolName());
        TerminalPicker::Options opt;
        opt.hint = QString::fromUtf8("选中一个当前隐藏的终端，把它显示到节点上。");
        const TerminalPickResult res = TerminalPicker::pickEx(this, toolName, all, opt);
        if (res.kind != TerminalPickResult::Kind::Existing || res.name.isEmpty())
            return;
        m_host->setTerminalVisible(res.name.toStdString(), true);
        notifyPortsChanged();
    });
    connect(delTermBtn, &QPushButton::clicked, this, [this]() {
        if (!m_host || !m_termTable)
            return;
        const int row = m_termTable->currentRow();
        const QTableWidgetItem* item = row >= 0 ? m_termTable->item(row, 0) : nullptr;
        if (!item)
            return;
        const QString pin = item->data(Qt::UserRole).toString();
        const bool visible = item->data(Qt::UserRole + 1).toBool();
        if (pin.isEmpty())
            return;
        m_host->setTerminalVisible(pin.toStdString(), !visible);
        notifyPortsChanged();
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
            this, QString::fromUtf8("改显示名"),
            QString::fromUtf8("显示名（终端名 %1 不变）：").arg(pin),
            QLineEdit::Normal, item->text(), &ok);
        if (!ok || label.trimmed().isEmpty())
            return;
        m_host->renameTerminal(pin.toStdString(), label.trimmed().toStdString());
        notifyPortsChanged();
    });

    refreshResultTable();
    refreshTerminalPage();
}

void PointCloudToolWidget::notifyPortsChanged()
{
    // 宿主关闭参数对话框后经 takePortsChanged() 重建节点终端并清理失效连线
    m_portsChanged = true;
    refreshTerminalPage();
    refreshRecordCombo();
}

void PointCloudToolWidget::refreshTerminalPage()
{
    if (!m_termTable || !m_tool)
        return;

    // 全量终端（含隐藏项，隐藏行置灰），与 2D 面板一致
    std::vector<PortInfo> infos;
    if (m_host)
        infos = m_host->terminals();
    if (infos.empty())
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

    m_termTable->setRowCount(static_cast<int>(infos.size()));
    for (int row = 0; row < static_cast<int>(infos.size()); ++row)
    {
        const PortInfo& info = infos[row];
        const QString key = QString::fromStdString(info.id.empty() ? info.name : info.id);
        const bool shown = info.visible && !info.removed;

        auto* nameItem = new QTableWidgetItem(QString::fromStdString(
            info.label.empty() ? info.name : info.label));
        nameItem->setData(Qt::UserRole, QString::fromStdString(info.name));
        nameItem->setData(Qt::UserRole + 1, shown);
        nameItem->setToolTip(QStringLiteral("%1.%2（%3）")
                                 .arg(QString::fromStdString(m_tool->ToolName()),
                                      QString::fromStdString(info.name),
                                      shown ? QString::fromUtf8("显示中") : QString::fromUtf8("已隐藏")));
        m_termTable->setItem(row, 0, nameItem);
        m_termTable->setItem(row, 1, new QTableWidgetItem(info.isInput ? QString::fromUtf8("输入")
                                                                          : QString::fromUtf8("输出")));
        auto* typeItem = new QTableWidgetItem(regPinTypeName(static_cast<PinType>(info.type)));
        typeItem->setForeground(regPinTypeColor(static_cast<PinType>(info.type)));
        m_termTable->setItem(row, 2, typeItem);

        // 值列：优先取记录值（Record 接入后），否则回落到当前输入/输出缓存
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
                    valueText = regFormatValue(data);
            }
        }
        auto* valItem = new QTableWidgetItem(!m_host
                                                 ? QStringLiteral("—")
                                                 : (hasValue ? valueText
                                                             : QString::fromUtf8("（无值）")));
        valItem->setForeground(hasValue ? QColor(0x1f, 0x7a, 0x3d) : QColor(0x88, 0x88, 0x88));
        m_termTable->setItem(row, 3, valItem);

        m_termTable->setItem(row, 4, new QTableWidgetItem(QString::fromStdString(info.description)));

        if (!shown)
        {
            for (int c = 0; c < 5; ++c)
                if (QTableWidgetItem* cell = m_termTable->item(row, c))
                    if (c != 2)
                        cell->setForeground(QColor(0xa8, 0xa8, 0xa8));
        }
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
    double coverage = 0, clutter = 0;
    bool accepted = false;
    const bool hasX = fetchD("PoseX", x);
    const bool hasY = fetchD("PoseY", y);
    const bool hasZ = fetchD("PoseZ", z);
    if (!hasX && !hasY && !hasZ)
    {
        setStatus(QString::fromUtf8("尚未执行：点「运行」后在此查看位姿与 Score。"));
        return;
    }
    fetchD("Rx", roll);
    fetchD("Ry", pitch);
    fetchD("Rz", yaw);
    fetchD("Score", score);
    fetchD("Coverage", coverage);
    fetchD("Clutter", clutter);
    fetchB("Accepted", accepted);
    QString note;
    if (const auto* reg = static_cast<const PointCloudRegistrationTool*>(m_tool))
        note = QString::fromStdString(reg->lastAcceptNote());

    m_regResultTable->setRowCount(1);
    auto put = [this](int col, const QString& text) {
        m_regResultTable->setItem(0, col, new QTableWidgetItem(text));
    };
    put(0, QStringLiteral("0"));
    put(1, accepted ? QString::fromUtf8("是") : QString::fromUtf8("否"));
    put(2, QString::number(score, 'f', 4));
    put(3, QString::number(x, 'f', 4));
    put(4, QString::number(y, 'f', 4));
    put(5, QString::number(z, 'f', 4));
    put(6, QString::number(roll, 'f', 2));
    put(7, QString::number(pitch, 'f', 2));
    put(8, QString::number(yaw, 'f', 2));

    if (accepted)
        setStatus(QString::fromUtf8("匹配接受：位姿 (%1, %2, %3) m，RPY (%4, %5, %6)°，Score %7，Coverage %8，Clutter %9")
                      .arg(x, 0, 'f', 3).arg(y, 0, 'f', 3).arg(z, 0, 'f', 3)
                      .arg(roll, 0, 'f', 1).arg(pitch, 0, 'f', 1).arg(yaw, 0, 'f', 1)
                      .arg(score, 0, 'f', 4).arg(coverage, 0, 'f', 4).arg(clutter, 0, 'f', 4));
    else
        setStatus(note.isEmpty()
                      ? QString::fromUtf8("配准未接受：可调大对应点距离或减小体素边长后重试。")
                      : QString::fromUtf8("未接受：%1").arg(note), true);
}

void PointCloudToolWidget::refreshVpResultTable()
{
    if (!m_vpResultTable || !m_tool)
        return;
    std::vector<FTerminal> ports;
    m_tool->GetTerminals(ports);
    std::vector<FTerminal> outs;
    for (const FTerminal& p : ports)
        if (!p.isInput)
            outs.push_back(p);
    m_vpResultTable->setRowCount(static_cast<int>(outs.size()));
    for (int row = 0; row < static_cast<int>(outs.size()); ++row)
    {
        const FTerminal& p = outs[row];
        m_vpResultTable->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(p.name)));
        auto* ti = new QTableWidgetItem(regPinTypeName(p.type));
        ti->setForeground(regPinTypeColor(p.type));
        m_vpResultTable->setItem(row, 1, ti);
        NodeData data;
        const bool has = m_host && m_host->fetchOutput(p.name, &data);
        auto* vi = new QTableWidgetItem(
            has ? regFormatValue(data) : (m_host ? QString::fromUtf8("（无值）") : QStringLiteral("—")));
        vi->setForeground(has ? QColor(0x1f, 0x7a, 0x3d) : QColor(0x88, 0x88, 0x88));
        m_vpResultTable->setItem(row, 2, vi);
    }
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

    if (m_kind == Kind::Section)
        refreshOperatorTable();
    if (m_kind == Kind::Registration)
        updateTrainStatus();
    refreshVpResultTable();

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
    refreshResultPreview();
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
        page = m_dynPages.value(static_cast<int>(Kind::Section), ui->pageSection);
        break;
    case Kind::Registration:
        page = m_dynPages.value(static_cast<int>(Kind::Registration), ui->pageRegister);
        break;
    case Kind::Caliper3D:
        info = QString::fromUtf8("3D 直线卡尺：搜索框/方向/卡齿/极性/厚差在「图形...」属性页或点云视窗拖角点调整；"
                                 "执行后逐齿找最外侧点并拟合 3D 直线（结果显示在视窗里）。");
        break;
    case Kind::Compare:
        page = ui->pageCompare;
        break;
    case Kind::HeightCalc:
        page = m_dynPages.value(static_cast<int>(Kind::HeightCalc), ui->pageHeightCalc);
        break;
    case Kind::Volume:
        page = m_dynPages.value(static_cast<int>(Kind::Volume), ui->pageVolume);
        break;
    case Kind::Merge:
        info = QString::fromUtf8("点云合并无参数：把 InputA、InputB 两路点云直接拼接输出（不去重、不配准）。两路都带颜色时才保留颜色。");
        break;
    case Kind::PlaneFit:
        page = m_dynPages.value(static_cast<int>(Kind::PlaneFit), ui->pageMerge);
        if (page == ui->pageMerge)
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
    case Kind::RangeConvert:
        page = m_dynPages.value(static_cast<int>(Kind::RangeConvert), ui->pageMerge);
        break;
    case Kind::DepthSource:
        page = m_dynPages.value(static_cast<int>(Kind::DepthSource), ui->pageMerge);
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
    else if (m_kind == Kind::Section && page == ui->pageSection)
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
            dynSetC("profileRegionShape", t->profileRegionShape());
            dynSetD("profileCenterX", t->profileCenterX());
            dynSetD("profileCenterY", t->profileCenterY());
            dynSetD("profileSideXLength", t->profileSideX());
            dynSetD("profileSideYLength", t->profileSideY());
            dynSetD("profileRotationDeg", t->profileRotationDeg());
            dynSetS("profileDefaultSpaceName", QString::fromStdString(t->profileDefaultSpaceName()));
            dynSetB("useInputProfile", t->useInputProfile());
            dynSetC("profileSpaceSelection", t->profileSpaceSelection());
            dynSetS("profileExistingSpaceName", QString::fromStdString(t->profileExistingSpaceName()));
            dynSetS("profileNewSpaceName", QString::fromStdString(t->profileNewSpaceName()));
            dynSetB("pinRegions", t->pinRegions());
            dynSetD("profileSpaceOffsetX", t->profileSpaceOffsetX());
            dynSetD("profileSpaceOffsetY", t->profileSpaceOffsetY());
            dynSetD("profileSpaceRotationDeg", t->profileSpaceRotationDeg());
            refreshOperatorTable();
            const int row = t->operatorCount() > 0 ? (selectedOperatorRow() >= 0 && selectedOperatorRow() < t->operatorCount() ? selectedOperatorRow() : 0) : -1;
            if (row >= 0 && m_opTable)
                m_opTable->selectRow(row);
            reloadOperatorFields(row);
            break;
        }
        case Kind::PlaneFit:
        {
            auto* t = static_cast<PointCloudPlaneFitTool*>(m_tool);
            dynSetC("fitMethod", t->fitMethod());
            dynSetC("regionShape", t->regionShape());
            dynSetC("regionMode", t->regionMode());
            dynSetD("regionCenterX", t->regionCenterX());
            dynSetD("regionCenterY", t->regionCenterY());
            dynSetD("regionSideXLength", t->regionSideX());
            dynSetD("regionSideYLength", t->regionSideY());
            dynSetD("regionRotationDeg", t->regionRotationDeg());
            dynSetC("zLookupMethod", t->zLookupMethod());
            dynSetI("neighborhoodSizeXInPixels", t->neighborhoodSizeX());
            dynSetI("neighborhoodSizeYInPixels", t->neighborhoodSizeY());
            dynSetC("planeDirection", t->planeDirection());
            dynSetC("robustFitTechnique", t->robustFitTechnique());
            dynSetD("distanceThreshold", t->distanceThreshold());
            dynSetD("assurance", t->assurance());
            dynSetD("worstCaseProportionOutliers", t->worstCaseProportionOutliers());
            dynSetC("worstCaseProportionOutliersMode", t->worstCaseProportionOutliersMode());
            dynSetB("timeoutEnabled", t->timeoutEnabled());
            dynSetD("timeout", t->timeout());
            dynSetD("residualsRMSThreshold", std::min(t->residualsRMSThreshold(), 1e9));
            refreshSampleTable();
            break;
        }
        case Kind::Registration:
        {
            auto* t = static_cast<PointCloudRegistrationTool*>(m_tool);
            if (m_dynPathEdit)
                m_dynPathEdit->setText(vfpath::toRelative(QString::fromStdString(t->trainVisionDataPath())));
            dynSetB("trainFromInput", t->trainFromInput());
            dynSetB("granularityAutoSelect", t->granularityAutoSelect());
            dynSetD("granularity", t->granularity());
            dynSetD("granularityFineFraction", t->granularityFineFraction());
            dynSetD("trainTimeoutMs", t->trainTimeoutMs());
            dynSetB("trainTimeoutEnabled", t->trainTimeoutEnabled());
            dynSetC("trainRegionShape", t->trainRegionShape());
            dynSetD("originX", t->originX());
            dynSetD("originY", t->originY());
            dynSetD("originZ", t->originZ());
            dynSetD("originRx", t->originRx());
            dynSetD("originRy", t->originRy());
            dynSetD("originRz", t->originRz());
            dynSetI("numberToFind", t->numberToFind());
            dynSetD("acceptThreshold", t->acceptThreshold());
            dynSetD("clutterMultiplier", t->clutterMultiplier());
            dynSetD("timeoutMs", t->timeoutMs());
            dynSetB("timeoutEnabled", t->timeoutEnabled());
            dynSetC("locationConstraintMode", t->locationConstraintMode());
            dynSetB("saveTrainedVisionDataInResults", t->saveTrainedVisionDataInResults());
            dynSetC("runMode", t->runMode());
            dynSetC("scoreMode", t->scoreMode());
            dynSetC("zoneAngleDecomposition", t->zoneAngleDecomposition());
            const char* zoneNames[3] = { "zoneAngleFirst", "zoneAngleSecond", "zoneAngleThird" };
            for (int i = 0; i < 3; ++i)
            {
                const QString base = QString::fromLatin1(zoneNames[i]);
                dynSetD(base + "Low", t->zoneLow(i) * 180.0 / kVpPi);
                dynSetD(base + "High", t->zoneHigh(i) * 180.0 / kVpPi);
                dynSetD(base + "Overlap", t->zoneOverlap(i) * 180.0 / kVpPi);
            }
            dynSetD("xyzOverlap", t->xyzOverlap());
            const char* poseNames[6] = { "startPoseX", "startPoseY", "startPoseZ",
                                         "startPoseRx", "startPoseRy", "startPoseRz" };
            for (int i = 0; i < 6; ++i)
                dynSetD(QString::fromLatin1(poseNames[i]), t->startPose(i));
            dynSetC("searchRegionShape", t->searchRegionShape());
            dynSetB("showPose", t->showPose());
            dynSetB("showBoundingBox", t->showBoundingBox());
            dynSetB("showTrainedModel", t->showTrainedModel());
            updateTrainStatus();
            break;
        }
        case Kind::Compare:
            ui->m_compareThreshSpin->setValue(static_cast<PointCloudCompareTool*>(m_tool)->threshold());
            break;
        case Kind::HeightCalc:
        {
            auto* t = static_cast<PointCloudHeightTool*>(m_tool);
            dynSetC("planeSide", t->planeSide());
            dynSetC("regionMode", t->regionMode());
            dynSetC("regionShape", t->regionShape());
            dynSetD("regionCenterX", t->regionCenterX());
            dynSetD("regionCenterY", t->regionCenterY());
            dynSetD("regionSideXLength", t->regionSideX());
            dynSetD("regionSideYLength", t->regionSideY());
            dynSetD("regionRotationDeg", t->regionRotationDeg());
            dynSetB("heightRangeFilterEnabled", t->heightRangeFilterEnabled());
            dynSetD("heightRangeFilterLow", t->heightRangeFilterLow());
            dynSetD("heightRangeFilterHigh", t->heightRangeFilterHigh());
            dynSetC("heightRangeFilterMode", t->heightRangeFilterMode());
            dynSetD("lowTailFrac", t->lowTailFrac());
            dynSetD("highTailFrac", t->highTailFrac());
            dynSetD("stdDevMult", t->stdDevMult());
            dynSetB("includeHistogramInResult", t->includeHistogramInResult());
            dynSetB("computePixelCountsDiagImage", t->computePixelCountsDiagImage());
            break;
        }
        case Kind::Volume:
        {
            auto* t = static_cast<PointCloudVolumeTool*>(m_tool);
            dynSetC("planeSide", t->planeSide());
            dynSetC("regionMode", t->regionMode());
            dynSetC("regionShape", t->regionShape());
            dynSetD("regionCenterX", t->regionCenterX());
            dynSetD("regionCenterY", t->regionCenterY());
            dynSetD("regionSideXLength", t->regionSideX());
            dynSetD("regionSideYLength", t->regionSideY());
            dynSetD("regionRotationDeg", t->regionRotationDeg());
            dynSetD("minimumHeightThreshold", t->minimumHeightThreshold());
            dynSetB("computePixelCountsDiagImage", t->computePixelCountsDiagImage());
            break;
        }
        case Kind::RangeConvert:
        {
            auto* t = static_cast<PointCloudToRangeTool*>(m_tool);
            dynSetD("xScale", t->xScale());
            dynSetD("yScale", t->yScale());
            dynSetD("xOffset", t->xOffset());
            dynSetD("yOffset", t->yOffset());
            dynSetD("zScale", t->zScale());
            dynSetD("zOffset", t->zOffset());
            dynSetD("invalidRaw", t->invalidRaw());
            dynSetS("coordinateSpace", QString::fromStdString(t->coordinateSpace()));
            dynSetI("width", t->width());
            dynSetI("height", t->height());
            break;
        }
        case Kind::DepthSource:
        {
            auto* t = static_cast<DepthImageSourceTool*>(m_tool);
            dynSetS("depthPath", vfpath::toRelative(QString::fromStdString(t->depthPath())));
            dynSetS("colorPath", vfpath::toRelative(QString::fromStdString(t->colorPath())));
            dynSetC("model", t->model());
            dynSetD("xScale", t->xScale());
            dynSetD("yScale", t->yScale());
            dynSetD("xOffset", t->xOffset());
            dynSetD("yOffset", t->yOffset());
            dynSetD("fx", t->fx());
            dynSetD("fy", t->fy());
            dynSetD("cx", t->cx());
            dynSetD("cy", t->cy());
            dynSetD("zScale", t->zScale());
            dynSetD("zOffset", t->zOffset());
            dynSetD("invalidRaw", t->invalidRaw());
            dynSetS("coordinateSpace", QString::fromStdString(t->coordinateSpace()));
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
        t->setProfileRegionShape(dynC("profileRegionShape"));
        t->setProfileRect(dynD("profileCenterX"), dynD("profileCenterY"),
                          dynD("profileSideXLength"), dynD("profileSideYLength"), dynD("profileRotationDeg"));
        t->setProfileDefaultSpaceName(dynS("profileDefaultSpaceName").trimmed().toStdString());
        t->setUseInputProfile(dynB("useInputProfile"));
        t->setProfileSpaceSelection(dynC("profileSpaceSelection"));
        t->setProfileExistingSpaceName(dynS("profileExistingSpaceName").trimmed().toStdString());
        t->setProfileNewSpaceName(dynS("profileNewSpaceName").trimmed().toStdString());
        t->setPinRegions(dynB("pinRegions"));
        t->setProfileSpaceOffsetX(dynD("profileSpaceOffsetX"));
        t->setProfileSpaceOffsetY(dynD("profileSpaceOffsetY"));
        t->setProfileSpaceRotationDeg(dynD("profileSpaceRotationDeg"));
        break;
    }
    case Kind::PlaneFit:
    {
        auto* t = static_cast<PointCloudPlaneFitTool*>(m_tool);
        t->setFitMethod(dynC("fitMethod"));
        t->setRegionShape(dynC("regionShape"));
        t->setRegionMode(dynC("regionMode"));
        t->setRegionRect(dynD("regionCenterX"), dynD("regionCenterY"),
                         dynD("regionSideXLength"), dynD("regionSideYLength"), dynD("regionRotationDeg"));
        t->setZLookupMethod(dynC("zLookupMethod"));
        t->setNeighborhoodSizeX(dynI("neighborhoodSizeXInPixels"));
        t->setNeighborhoodSizeY(dynI("neighborhoodSizeYInPixels"));
        t->setPlaneDirection(dynC("planeDirection"));
        t->setRobustFitTechnique(dynC("robustFitTechnique"));
        t->setDistanceThreshold(dynD("distanceThreshold"));
        t->setAssurance(dynD("assurance"));
        t->setWorstCaseProportionOutliers(dynD("worstCaseProportionOutliers"));
        t->setWorstCaseProportionOutliersMode(dynC("worstCaseProportionOutliersMode"));
        t->setTimeoutEnabled(dynB("timeoutEnabled"));
        t->setTimeout(dynD("timeout"));
        const double rmsThresh = dynD("residualsRMSThreshold");
        t->setResidualsRMSThreshold(rmsThresh >= 1e9 - 1e-3 ? 1e300 : rmsThresh);
        break;
    }
    case Kind::Registration:
    {
        auto* t = static_cast<PointCloudRegistrationTool*>(m_tool);
        if (m_dynPathEdit)
        {
            const QString p = m_dynPathEdit->text().trimmed();
            t->setTrainVisionDataPath(p.isEmpty() ? std::string() : vfpath::toAbsolute(p).toStdString());
        }
        t->setTrainFromInput(dynB("trainFromInput"));
        t->setGranularityAutoSelect(dynB("granularityAutoSelect"));
        t->setGranularity(dynD("granularity"));
        t->setGranularityFineFraction(dynD("granularityFineFraction"));
        t->setTrainTimeoutMs(dynD("trainTimeoutMs"));
        t->setTrainTimeoutEnabled(dynB("trainTimeoutEnabled"));
        t->setTrainRegionShape(dynC("trainRegionShape"));
        t->setOrigin(dynD("originX"), dynD("originY"), dynD("originZ"),
                     dynD("originRx"), dynD("originRy"), dynD("originRz"));
        // numberToFind 变了 → 终端集合会变（Count + Result{i}.* 只在 >1 时声明），
        // 通知宿主刷新节点引脚与终端页（终端可见性由 PortConfig 的 shownIds/hiddenIds 规则兜底）。
        const bool numberToFindChanged = (t->numberToFind() != dynI("numberToFind"));
        t->setNumberToFind(dynI("numberToFind"));
        if (numberToFindChanged)
            notifyPortsChanged();
        t->setAcceptThreshold(dynD("acceptThreshold"));
        t->setClutterMultiplier(dynD("clutterMultiplier"));
        t->setTimeoutMs(dynD("timeoutMs"));
        t->setTimeoutEnabled(dynB("timeoutEnabled"));
        t->setLocationConstraintMode(dynC("locationConstraintMode"));
        t->setSaveTrainedVisionDataInResults(dynB("saveTrainedVisionDataInResults"));
        t->setRunMode(dynC("runMode"));
        t->setScoreMode(dynC("scoreMode"));
        t->setZoneAngleDecomposition(dynC("zoneAngleDecomposition"));
        const char* zoneNames[3] = { "zoneAngleFirst", "zoneAngleSecond", "zoneAngleThird" };
        for (int i = 0; i < 3; ++i)
        {
            const QString base = QString::fromLatin1(zoneNames[i]);
            t->setZoneLow(i, dynD(base + "Low") * kVpPi / 180.0);
            t->setZoneHigh(i, dynD(base + "High") * kVpPi / 180.0);
            t->setZoneOverlap(i, dynD(base + "Overlap") * kVpPi / 180.0);
        }
        t->setXyzOverlap(dynD("xyzOverlap"));
        const char* poseNames[6] = { "startPoseX", "startPoseY", "startPoseZ",
                                     "startPoseRx", "startPoseRy", "startPoseRz" };
        for (int i = 0; i < 6; ++i)
            t->setStartPose(i, dynD(QString::fromLatin1(poseNames[i])));
        t->setSearchRegionShape(dynC("searchRegionShape"));
        t->setShowPose(dynB("showPose"));
        t->setShowBoundingBox(dynB("showBoundingBox"));
        t->setShowTrainedModel(dynB("showTrainedModel"));
        // 结果图形显示开关（VP 结果页）：立即生效于已生成的结果图形
        for (int i = 0; i < 3; ++i)
            if (Frame3DGraphicBase* g = t->get3DResultGraphicBase(i))
                g->visible = t->showPose();
        if (Frame3DGraphicBase* g = t->get3DResultGraphicBase(3))
            g->visible = t->showPose();
        if (Frame3DGraphicBase* g = t->get3DResultGraphicBase(4))
            g->visible = t->showBoundingBox();
        break;
    }
    case Kind::Compare:
        static_cast<PointCloudCompareTool*>(m_tool)->setThreshold(ui->m_compareThreshSpin->value());
        break;
    case Kind::HeightCalc:
    {
        auto* t = static_cast<PointCloudHeightTool*>(m_tool);
        t->setPlaneSide(dynC("planeSide"));
        t->setRegionMode(dynC("regionMode"));
        t->setRegionShape(dynC("regionShape"));
        t->setRegionRect(dynD("regionCenterX"), dynD("regionCenterY"),
                         dynD("regionSideXLength"), dynD("regionSideYLength"), dynD("regionRotationDeg"));
        t->setHeightRangeFilterEnabled(dynB("heightRangeFilterEnabled"));
        t->setHeightRangeFilterLow(dynD("heightRangeFilterLow"));
        t->setHeightRangeFilterHigh(dynD("heightRangeFilterHigh"));
        t->setHeightRangeFilterMode(dynC("heightRangeFilterMode"));
        t->setLowTailFrac(dynD("lowTailFrac"));
        t->setHighTailFrac(dynD("highTailFrac"));
        t->setStdDevMult(dynD("stdDevMult"));
        t->setIncludeHistogramInResult(dynB("includeHistogramInResult"));
        t->setComputePixelCountsDiagImage(dynB("computePixelCountsDiagImage"));
        break;
    }
    case Kind::Volume:
    {
        auto* t = static_cast<PointCloudVolumeTool*>(m_tool);
        t->setPlaneSide(dynC("planeSide"));
        t->setRegionMode(dynC("regionMode"));
        t->setRegionShape(dynC("regionShape"));
        t->setRegionRect(dynD("regionCenterX"), dynD("regionCenterY"),
                         dynD("regionSideXLength"), dynD("regionSideYLength"), dynD("regionRotationDeg"));
        t->setMinimumHeightThreshold(dynD("minimumHeightThreshold"));
        t->setComputePixelCountsDiagImage(dynB("computePixelCountsDiagImage"));
        break;
    }
    case Kind::RangeConvert:
    {
        auto* t = static_cast<PointCloudToRangeTool*>(m_tool);
        t->setXScale(dynD("xScale"));
        t->setYScale(dynD("yScale"));
        t->setXOffset(dynD("xOffset"));
        t->setYOffset(dynD("yOffset"));
        t->setZScale(dynD("zScale"));
        t->setZOffset(dynD("zOffset"));
        t->setInvalidRaw(dynD("invalidRaw"));
        t->setCoordinateSpace(dynS("coordinateSpace").trimmed().toStdString());
        t->setWidth(dynI("width"));
        t->setHeight(dynI("height"));
        break;
    }
    case Kind::DepthSource:
    {
        auto* t = static_cast<DepthImageSourceTool*>(m_tool);
        // 路径按软件目录解析后再交给工具（.vfproj 里保存的是相对写法）
        t->setDepthPath(vfpath::toAbsolute(dynS("depthPath").trimmed()).toStdString());
        const std::string prevColor = t->colorPath();
        t->setColorPath(vfpath::toAbsolute(dynS("colorPath").trimmed()).toStdString());
        // GetTerminals 随 colorPath 变（配了彩色图才声明 ColorImage 输出）→ 通知宿主重建节点终端
        if (t->colorPath() != prevColor)
            notifyPortsChanged();
        t->setModel(dynC("model"));
        t->setXScale(dynD("xScale"));
        t->setYScale(dynD("yScale"));
        t->setXOffset(dynD("xOffset"));
        t->setYOffset(dynD("yOffset"));
        t->setFx(dynD("fx"));
        t->setFy(dynD("fy"));
        t->setCx(dynD("cx"));
        t->setCy(dynD("cy"));
        t->setZScale(dynD("zScale"));
        t->setZOffset(dynD("zOffset"));
        t->setInvalidRaw(dynD("invalidRaw"));
        t->setCoordinateSpace(dynS("coordinateSpace").trimmed().toStdString());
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
    // 对齐 VP 9.5 后参数改用动态表单页（buildDynamicPages 构建，控件在 m_dyn）
    if (m_kind == Kind::PlaneFit || m_kind == Kind::Section || m_kind == Kind::Registration ||
        m_kind == Kind::HeightCalc || m_kind == Kind::Volume ||
        m_kind == Kind::RangeConvert || m_kind == Kind::DepthSource)
    {
        const auto onChange = [this]() {
            if (m_updating)
                return;
            applyFromWidgets();
            updateDynEnable();
            sync3DGraphics();
            autoRunIfReady();
        };
        for (QWidget* w : m_dyn)
        {
            if (auto* s = qobject_cast<QDoubleSpinBox*>(w))
                connect(s, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                        [onChange](double) { onChange(); });
            else if (auto* s = qobject_cast<QSpinBox*>(w))
                connect(s, QOverload<int>::of(&QSpinBox::valueChanged), this,
                        [onChange](int) { onChange(); });
            else if (auto* c = qobject_cast<QCheckBox*>(w))
                connect(c, &QCheckBox::toggled, this, [onChange](bool) { onChange(); });
            else if (auto* c = qobject_cast<QComboBox*>(w))
                connect(c, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                        [onChange](int) { onChange(); });
            else if (auto* e = qobject_cast<QLineEdit*>(w))
                connect(e, &QLineEdit::editingFinished, this, [onChange]() { onChange(); });
        }
        return;
    }
    if (m_kind == Kind::Merge || m_kind == Kind::LineFit ||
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
    case Kind::Registration:
    case Kind::HeightCalc:
    case Kind::Volume:
    case Kind::RangeConvert:
    case Kind::DepthSource:
        break; // 见上方动态表单页信号绑定
    case Kind::Compare:
        connect(ui->m_compareThreshSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onDouble);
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
    QLineEdit* edit = ui->m_pathEdit;
    if (m_kind == Kind::Registration)
    {
        edit = m_dynPathEdit;
        if (!edit)
            return;
    }
    // 对话框起始位置按「软件目录 + 相对路径」展开后的实际路径给
    const QString initial = vfpath::toAbsolute(edit->text());
    QString path;
    if (m_kind == Kind::Save)
        path = QFileDialog::getSaveFileName(this, QString::fromUtf8("保存点云"), initial, filter);
    else if (m_kind == Kind::Registration)
        path = QFileDialog::getOpenFileName(this, QString::fromUtf8("选择训练视觉数据"), initial, filter);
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
    if (m_kind == Kind::Registration)
    {
        if (!m_dynPathEdit)
            return;
        auto* t = static_cast<PointCloudRegistrationTool*>(m_tool);
        const QString p = m_dynPathEdit->text().trimmed();
        t->setTrainVisionDataPath(p.isEmpty() ? std::string() : vfpath::toAbsolute(p).toStdString());
        if (autoRun)
            autoRunIfReady();
        return;
    }
    const std::string path = vfpath::toAbsolute(ui->m_pathEdit->text()).toStdString();
    if (m_kind == Kind::Source)
        static_cast<PointCloudSourceTool*>(m_tool)->setPath(path);
    else if (m_kind == Kind::Save)
        static_cast<PointCloudSaveTool*>(m_tool)->setPath(path);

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
        else if (const auto* r = std::any_cast<FRangeImagePtr>(&data))
        {
            text = rangeImageText(r ? *r : FRangeImagePtr());
        }
        else if (const auto* pl = std::any_cast<FPlane3DPtr>(&data))
        {
            text = (!pl || !*pl)
                       ? QString::fromUtf8("空平面")
                       : QString::fromUtf8("n=(%1, %2, %3) d=%4")
                             .arg((*pl)->nx, 0, 'f', 3).arg((*pl)->ny, 0, 'f', 3)
                             .arg((*pl)->nz, 0, 'f', 3).arg((*pl)->offset, 0, 'f', 4);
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
        PinType type;
        QString path; // 记录路径（块.节点.终端），空 = 宿主未提供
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
            if (p.type != PinType::PointCloud && p.type != PinType::Image
                && p.type != PinType::RangeImage)
                continue;
            const std::string path = m_host ? m_host->recordPath(p.name) : std::string();
            recs.push_back({ QString::fromStdString(p.name), p.isInput, p.type,
                             QString::fromStdString(path) });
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
        ui->m_recordCombo->setItemData(idx, r.path, Qt::UserRole + 2);
    }

    const int n = static_cast<int>(recs.size());
    auto findRec = [&](const QString& pin, bool isInput) -> int {
        for (int i = 0; i < n; ++i)
            if (recs[i].pin == pin && recs[i].isInput == isInput)
                return i;
        return -1;
    };
    auto valueOf = [this](const Rec& r, NodeData& d) -> bool {
        return fetchDisplayValue(m_host, r.path, r.pin, r.isInput, &d);
    };
    auto hasCloud = [&](const Rec& r) -> bool {
        NodeData d;
        if (!valueOf(r, d))
            return false;
        const auto* c = std::any_cast<FPointCloudPtr>(&d);
        return c && *c && !(*c)->empty();
    };
    auto hasImage = [&](const Rec& r) -> bool {
        NodeData d;
        if (!valueOf(r, d))
            return false;
        const auto* m = std::any_cast<cv::Mat>(&d);
        return m && !m->empty();
    };
    auto hasRange = [&](const Rec& r) -> bool {
        NodeData d;
        if (!valueOf(r, d))
            return false;
        const auto* ri = std::any_cast<FRangeImagePtr>(&d);
        return ri && *ri && !(*ri)->empty();
    };
    // 第一条有数据的图像记录（3D 工具已不再输出伪彩图，图像记录只剩高度图等数据输出）
    auto firstImage = [&](bool isInput, bool requireData) -> int {
        for (int i = 0; i < n; ++i)
        {
            if (recs[i].isInput != isInput || recs[i].type != PinType::Image)
                continue;
            if (requireData && !hasImage(recs[i]))
                continue;
            return i;
        }
        return -1;
    };
    auto firstCloud = [&](bool isInput, bool requireData) -> int {
        for (int i = 0; i < n; ++i)
            if (recs[i].isInput == isInput && recs[i].type == PinType::PointCloud &&
                (!requireData || hasCloud(recs[i])))
                return i;
        return -1;
    };
    auto firstRange = [&](bool isInput, bool requireData) -> int {
        for (int i = 0; i < n; ++i)
            if (recs[i].isInput == isInput && recs[i].type == PinType::RangeImage &&
                (!requireData || hasRange(recs[i])))
                return i;
        return -1;
    };

    int pick = -1;
    if (m_recordUserChosen)
        pick = findRec(prevPin, prevInput);
    if (pick < 0)
    {
        // 默认记录优先级：输出点云 → 输入点云 → 输出深度图 → 输入深度图 → 输出图像 → 输入图像
        pick = firstCloud(false, true);
        if (pick < 0) pick = firstCloud(true, true);
        if (pick < 0) pick = firstRange(false, true);
        if (pick < 0) pick = firstRange(true, true);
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
    QString rangeHint; // 深度图记录换算点云失败的原因（未标定/过大），显示在状态条
    const int idx = ui->m_recordCombo->currentIndex();
    if (idx >= 0)
    {
        const QString pin = ui->m_recordCombo->itemData(idx).toString();
        const bool isInput = ui->m_recordCombo->itemData(idx, Qt::UserRole + 1).toBool();
        const QString path = ui->m_recordCombo->itemData(idx, Qt::UserRole + 2).toString();
        NodeData data;
        // 记录优先（与主显示同 path 即同 FRecordPtr），取不到回落宿主 fetch
        const bool ok = fetchDisplayValue(m_host, path, pin, isInput, &data);
        if (ok)
        {
            if (const auto* cp = std::any_cast<FPointCloudPtr>(&data))
            {
                if (cp && *cp && !(*cp)->empty())
                    showCloud = *cp;
            }
            else if (const auto* r = std::any_cast<FRangeImagePtr>(&data))
            {
                // 深度图记录送点云视窗：内联 toPointCloud，未标定不出图但给出原因
                if (r && *r && !(*r)->empty())
                    rangeImageToCloud(*r, &showCloud, &rangeHint);
            }
            else if (const auto* m = std::any_cast<cv::Mat>(&data))
            {
                if (m && !m->empty())
                    showImg = *m;
            }
        }
    }
    if (!rangeHint.isEmpty())
        showStatus(rangeHint, true);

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
            std::vector<std::string> types;
            for (Frame3DGraphicBase* g : edit)
            {
                if (!g)
                    continue;
                const std::string tn = g->typeName();
                if (std::find(types.begin(), types.end(), tn) == types.end())
                    types.push_back(tn);
            }
            m_graphicPage->setSupportedTypes(types);
            const int sel = ui->m_cloudView->canvas() ? ui->m_cloudView->canvas()->selected3DShape() : 0;
            m_graphicPage->setGraphics3D(edit, sel < 0 ? 0 : sel);
        }
        else
        {
            m_graphicPage->setGraphics3D({}, -1);
        }
    }
    refreshResultPreview();
}

// 结果页 3D 预览：优先显示输出点云（Output 优先）与结果图形；无输出点云时退回输入点云
// （平面估计器等结果只有 Plane/标签图形，需要原始点云作上下文）。
void PointCloudToolWidget::refreshResultPreview()
{
    if (!m_resultCloud || !m_tool)
        return;

    FPointCloudPtr cloud;
    if (m_host)
    {
        std::vector<FTerminal> ports;
        m_tool->GetTerminals(ports);
        auto fetchCloud = [this](const std::string& name, bool input, FPointCloudPtr& out) -> bool {
            NodeData d;
            // 记录优先（试运行预览与主显示同源），取不到回落宿主 fetch
            const std::string path = m_host ? m_host->recordPath(name) : std::string();
            const bool ok = fetchDisplayValue(m_host, QString::fromStdString(path),
                                              QString::fromStdString(name), input, &d);
            if (!ok)
                return false;
            FPointCloudPtr c = cloudFromNodeData(d); // 深度图输入内联换算为点云
            if (!c || c->empty())
                return false;
            out = c;
            return true;
        };

        for (int pass = 0; pass < 3 && !cloud; ++pass)
        {
            if (pass == 2)
            {
                // 输入兜底：InputImage（深度图）→ InputCloud（点云）→ 其它点云类输入
                if (!fetchCloud("InputImage", true, cloud) && !fetchCloud("InputCloud", true, cloud))
                {
                    for (const FTerminal& p : ports)
                        if (p.isInput && (p.type == PinType::PointCloud || p.type == PinType::RangeImage)
                            && fetchCloud(p.name, true, cloud))
                            break;
                }
                continue;
            }
            for (const FTerminal& p : ports)
            {
                if (p.isInput || p.type != PinType::PointCloud)
                    continue;
                if (pass == 0 && p.name != "Output")
                    continue;
                if (pass == 1 && p.name == "Output")
                    continue;
                if (fetchCloud(p.name, false, cloud))
                    break;
            }
        }
    }

    std::vector<Frame3DGraphicBase*> edit, res;
    for (int i = 0; i < m_tool->get3DGraphicCount(); ++i)
        if (auto* g = m_tool->get3DGraphicBase(i))
            edit.push_back(g);
    for (int i = 0; i < m_tool->get3DResultGraphicCount(); ++i)
        if (auto* g = m_tool->get3DResultGraphicBase(i))
            res.push_back(g);

    if (cloud.get() != m_resultPreviewCloud.get())
    {
        m_resultPreviewCloud = cloud;
        if (cloud)
            m_resultCloud->setCloud(cloud);
        else
            m_resultCloud->clear();
    }
    m_resultCloud->setShapes3D(edit, res);
    m_resultCloud->setEdit3DEnabled(false);
    if (m_showResultCheck && m_resultCloud->canvas())
        m_resultCloud->canvas()->setShowResult3D(m_showResultCheck->isChecked());
    m_resultCloud->setVisible(cloud || !edit.empty() || !res.empty());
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
    ok &= vfplugin::addToolEditor<PointCloudToRangeTool, PointCloudToolWidget>("PointCloudToRangeTool");
    ok &= vfplugin::addToolEditor<DepthImageSourceTool, PointCloudToolWidget>("DepthImageSourceTool");
    return ok;
}();
} // namespace
