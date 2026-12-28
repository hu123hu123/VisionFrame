#include "TemplateMatchToolWidget.h"
#include "ui_TemplateMatchToolWidget.h"
#include "TemplateMatchTool.h"
#include "FrameToolPlugin.h"
#include "RoiImageViewWidget.h"
#include "ImageViewWidget.h"
#include "GraphicPropertyPage.h"
#include "Frame2DGraphic.h"

#include <QApplication>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

TemplateMatchToolWidget::TemplateMatchToolWidget(TemplateMatchTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::TemplateMatchToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setParamTabName(QString::fromUtf8("训练参数"));

    // 训练区域与原点页（对齐 VisionPro：区域形状=旋转矩形、选择模式 原点/中心/3 点、
    // 原点/边长/旋转/倾斜、适应图像/中心原点）；图像区始终显示并可直接拖手柄调整
    auto* regionHost = new QWidget(this);
    auto* regionLay = new QVBoxLayout(regionHost);
    regionLay->setContentsMargins(0, 0, 0, 0);
    regionLay->setSpacing(6);
    m_regionPage = new GraphicPropertyPage(regionHost);
    m_regionPage->setCompactMode(true);
    m_regionPage->setTypeEnabled(false);
    m_regionPage->setCreateTypeVisible(false);
    m_regionPage->setPropertyFilter(QStringList{ "originX", "originY", "sizeX", "sizeY", "rotation", "skew" });
    regionLay->addWidget(m_regionPage);
    auto* regionHint = new QLabel(QString::fromUtf8(
        "在图像区拖动手柄调整训练区域（空白处按选择模式拖拽/点 3 点可重建区域）；"
        "「中心原点」把原点置于区域中心。"), regionHost);
    regionHint->setWordWrap(true);
    regionLay->addWidget(regionHint);
    regionLay->addStretch(1);
    addToolPage(QString::fromUtf8("训练区域与原点"), regionHost);
    setResultPage(ui->resultPage);

    connect(ui->m_browseBtn, &QPushButton::clicked, this, [this]() { browseTrainImage(); });
    connect(ui->m_trainBtn, &QPushButton::clicked, this, [this]() { trainTemplate(); });
    connect(ui->m_trainPathEdit, &QLineEdit::editingFinished, this,
        [this]() { loadTrainImage(ui->m_trainPathEdit->text()); });

    if (m_tool && m_regionPage)
    {
        std::vector<Frame2DGraphicBase*> g2 = { m_tool->get2DGraphicBase(0) };
        m_regionPage->setGraphics2D(g2, 0, 0, 0);
        connect(m_regionPage, &GraphicPropertyPage::graphicEdited, this, [this]() {
            refreshGraphicsView();
            invalidateMatcher();
            ui->m_trainStatus->setText(QString::fromUtf8("已调整训练区域，点「训练模板」生成特征"));
        });
        connect(m_regionPage, &GraphicPropertyPage::createModeChanged, this, [this](int mode) {
            setGraphicCreateMode(mode);
        });
        connect(this, &ToolPanel::graphicsEdited, this, [this]() {
            if (m_regionPage)
                m_regionPage->refreshValues();
            invalidateMatcher();
            ui->m_trainStatus->setText(QString::fromUtf8("已调整训练区域，点「训练模板」生成特征"));
        });
    }

    // 训练参数：改了模板就失效
    const auto trainChanged = [this]() {
        if (m_updating)
            return;
        applyTrainParams();
        invalidateMatcher();
        ui->m_trainStatus->setText(QString::fromUtf8("训练参数已改，请重新训练模板"));
    };
    connect(ui->m_numFeaturesSpin, QOverload<int>::of(&QSpinBox::valueChanged), this,
        [trainChanged](int) { trainChanged(); });
    for (QDoubleSpinBox* spin : { ui->m_weakSpin, ui->m_strongSpin, ui->m_angleStartSpin, ui->m_angleEndSpin,
                                  ui->m_angleStepSpin, ui->m_scaleStartSpin, ui->m_scaleEndSpin, ui->m_scaleStepSpin })
    {
        connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            [trainChanged](double) { trainChanged(); });
    }

    // 匹配参数：只影响执行，改完直接重跑
    connect(ui->m_thresholdSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
        [this](double) { applyMatchParams(); requestRefresh(); });
    connect(ui->m_maxMatchesSpin, QOverload<int>::of(&QSpinBox::valueChanged), this,
        [this](int) { applyMatchParams(); requestRefresh(); });

    if (m_tool)
    {
        syncFromTool();
        if (m_tool->hasTemplate())
        {
            m_template = m_tool->templateImage();
            ui->m_trainStatus->setText(QString::fromUtf8("已加载工程中的模板 %1×%2，可直接执行；也可重新训练")
                .arg(m_template.cols).arg(m_template.rows));
        }
    }
    else
    {
        ui->m_scaleStartSpin->setValue(1.0);
        ui->m_scaleEndSpin->setValue(1.0);
        ui->m_thresholdSpin->setValue(0.8);
        ui->m_maxMatchesSpin->setValue(5);
    }
}

TemplateMatchToolWidget::~TemplateMatchToolWidget()
{
    delete ui;
}

void TemplateMatchToolWidget::syncFromTool()
{
    m_updating = true;

    ui->m_thresholdSpin->setValue(m_tool->threshold());
    ui->m_maxMatchesSpin->setValue(m_tool->maxMatches());

    const vfsm::TrainParams& p = m_tool->trainParams();
    ui->m_numFeaturesSpin->setValue(p.numFeatures);
    ui->m_weakSpin->setValue(p.weakThreshold);
    ui->m_strongSpin->setValue(p.strongThreshold);
    ui->m_angleStartSpin->setValue(p.angleStart);
    ui->m_angleEndSpin->setValue(p.angleEnd);
    ui->m_angleStepSpin->setValue(p.angleStep);
    ui->m_scaleStartSpin->setValue(p.scaleStart);
    ui->m_scaleEndSpin->setValue(p.scaleEnd);
    ui->m_scaleStepSpin->setValue(p.scaleStep);

    m_updating = false;
}

vfsm::TrainParams TemplateMatchToolWidget::trainParams() const
{
    vfsm::TrainParams p;
    p.numFeatures = ui->m_numFeaturesSpin->value();
    p.weakThreshold = static_cast<float>(ui->m_weakSpin->value());
    p.strongThreshold = static_cast<float>(ui->m_strongSpin->value());
    p.angleStart = static_cast<float>(ui->m_angleStartSpin->value());
    p.angleEnd = static_cast<float>(ui->m_angleEndSpin->value());
    p.angleStep = static_cast<float>(ui->m_angleStepSpin->value());
    p.scaleStart = static_cast<float>(ui->m_scaleStartSpin->value());
    p.scaleEnd = static_cast<float>(ui->m_scaleEndSpin->value());
    p.scaleStep = static_cast<float>(ui->m_scaleStepSpin->value());
    return p;
}

void TemplateMatchToolWidget::applyTrainParams()
{
    if (!m_tool || m_updating)
        return;
    m_tool->setTrainParams(trainParams());
}

void TemplateMatchToolWidget::applyMatchParams()
{
    if (!m_tool || m_updating)
        return;
    m_tool->setThreshold(ui->m_thresholdSpin->value());
    m_tool->setMaxMatches(ui->m_maxMatchesSpin->value());
}

void TemplateMatchToolWidget::invalidateMatcher()
{
    m_matcher.reset();
    m_dets.clear();
    ui->m_table->setRowCount(0);
}

void TemplateMatchToolWidget::browseTrainImage()
{
    const QString f = QFileDialog::getOpenFileName(this, QString::fromUtf8("选择训练图像"), QString(),
        QString::fromUtf8("图片 (*.png *.jpg *.jpeg *.bmp *.tif *.tiff)"));
    if (f.isEmpty())
        return;
    ui->m_trainPathEdit->setText(f);
    loadTrainImage(f);
}

void TemplateMatchToolWidget::loadTrainImage(const QString& path)
{
    if (path.trimmed().isEmpty())
        return;

    cv::Mat img = cv::imread(path.toStdString(), cv::IMREAD_COLOR);
    if (img.empty())
    {
        ui->m_trainStatus->setText(QString::fromUtf8("无法加载图像：%1").arg(path));
        return;
    }

    m_trainImage = img;
    m_trainPreview = cv::Mat();
    m_inTrainMode = true;
    invalidateMatcher();

    if (m_regionPage)
        m_regionPage->setImageSize(img.cols, img.rows);
    view()->setImage(matToQImage(img));
    view()->fitToWindow();
    syncGraphics();
    refreshGraphicsView();

    ui->m_trainStatus->setText(QString::fromUtf8("已加载训练图像 %1×%2，请调整训练区域后点「训练模板」")
        .arg(img.cols).arg(img.rows));
}

void TemplateMatchToolWidget::trainTemplate()
{
    if (m_trainImage.empty())
    {
        ui->m_trainStatus->setText(QString::fromUtf8("请先加载训练图像"));
        return;
    }

    Frame2DGraphicBase* region = m_tool ? m_tool->get2DGraphicBase(0) : nullptr;
    if (!region)
    {
        ui->m_trainStatus->setText(QString::fromUtf8("训练区域缺失"));
        return;
    }
    // 训练区域（旋转/倾斜矩形，4 角点：0=TL 1=TR 2=BR 3=BL）
    const std::vector<double> ol = region->outline();
    if (ol.size() < 8)
    {
        ui->m_trainStatus->setText(QString::fromUtf8("训练区域无效"));
        return;
    }
    const cv::Point2f p0(static_cast<float>(ol[0]), static_cast<float>(ol[1]));
    const cv::Point2f p1(static_cast<float>(ol[2]), static_cast<float>(ol[3]));
    const cv::Point2f p3(static_cast<float>(ol[6]), static_cast<float>(ol[7]));
    const double pw = std::hypot(p1.x - p0.x, p1.y - p0.y);
    const double ph = std::hypot(p3.x - p0.x, p3.y - p0.y);
    if (pw < 8.0 || ph < 8.0)
    {
        ui->m_trainStatus->setText(QString::fromUtf8("训练区域太小（至少 8×8 像素）"));
        return;
    }
    const int tw = std::max(1, static_cast<int>(std::lround(pw)));
    const int th = std::max(1, static_cast<int>(std::lround(ph)));
    // 训练图 → 模板（拉正 patch）：3 点仿射，支持旋转与倾斜
    const cv::Point2f srcTri[3] = { p0, p1, p3 };
    const cv::Point2f dstTri[3] = { cv::Point2f(0.0f, 0.0f), cv::Point2f(tw - 1.0f, 0.0f), cv::Point2f(0.0f, th - 1.0f) };
    const cv::Mat M = cv::getAffineTransform(srcTri, dstTri);
    cv::Mat patch;
    cv::warpAffine(m_trainImage, patch, M, cv::Size(tw, th), cv::INTER_LINEAR, cv::BORDER_REPLICATE);
    if (patch.empty())
    {
        ui->m_trainStatus->setText(QString::fromUtf8("训练区域裁剪失败"));
        return;
    }
    m_template = patch;
    const vfsm::TrainParams params = trainParams();

    QApplication::setOverrideCursor(Qt::WaitCursor);
    auto matcher = std::make_unique<vfsm::ShapeMatcher>();
    const int64 t0 = cv::getTickCount();
    const bool ok = matcher->train(m_template, params);
    const double elapsedMs = (cv::getTickCount() - t0) * 1000.0 / cv::getTickFrequency();
    QApplication::restoreOverrideCursor();

    if (!ok)
    {
        m_matcher.reset();
        ui->m_trainStatus->setText(QString::fromUtf8("训练失败：%1")
            .arg(QString::fromStdString(matcher->error())));
        return;
    }

    m_matcher = std::move(matcher);

    // 训练图 + 特征点预览：让用户直接看到「模板里到底抓了什么」
    cv::Mat preview = m_trainImage.clone();
    if (preview.channels() == 1)
        cv::cvtColor(preview, preview, cv::COLOR_GRAY2BGR);
    // 特征点从模板坐标映射回训练图（旋转/倾斜区域按 3 点基向量变换）
    const cv::Point2f eu(static_cast<float>((p1.x - p0.x) / pw), static_cast<float>((p1.y - p0.y) / pw));
    const cv::Point2f ev(static_cast<float>((p3.x - p0.x) / ph), static_cast<float>((p3.y - p0.y) / ph));
    for (const cv::Point2f& p : m_matcher->previewFeatures())
    {
        const cv::Point2f tp = p0 + eu * p.x + ev * p.y;
        cv::circle(preview, cv::Point(cvRound(tp.x), cvRound(tp.y)), 1, cv::Scalar(0, 0, 255), -1, cv::LINE_AA);
    }
    m_trainPreview = preview;
    showTrainPreview();

    // 回写工具：模板 + 训练参数
    if (m_tool)
    {
        m_tool->setTemplate(m_template);
        m_tool->setTrainParams(params);
    }

    ui->m_trainStatus->setText(QString::fromUtf8("训练完成：%1×%2，%3 个模板 / %4 个特征点，%5 ms")
        .arg(m_template.cols).arg(m_template.rows)
        .arg(m_matcher->templateCount()).arg(m_matcher->featureCount())
        .arg(elapsedMs, 0, 'f', 1));
}

void TemplateMatchToolWidget::showTrainPreview()
{
    if (m_trainPreview.empty())
        return;

    m_inTrainMode = true;
    view()->setImage(matToQImage(m_trainPreview));
    syncGraphics();
    refreshGraphicsView();
}

void TemplateMatchToolWidget::beforeRun()
{
    // 执行时看的是上游实时图，训练预览要让位
    if (m_inTrainMode)
    {
        m_inTrainMode = false;
    }
}

void TemplateMatchToolWidget::onImageShown()
{
    if (!m_regionPage)
        return;
    const cv::Mat img = !m_trainImage.empty() ? m_trainImage : currentImage();
    if (!img.empty())
        m_regionPage->setImageSize(img.cols, img.rows);
}

void TemplateMatchToolWidget::drawOverlay(cv::Mat& canvas)
{
    // 工具输出的 OutputImage 已经画好旋转框，这里不再重复绘制
    (void)canvas;
}

void TemplateMatchToolWidget::refreshResultPage()
{
    m_dets.clear();
    ui->m_table->setRowCount(0);

    if (!m_tool)
        return;

    const std::vector<vfsm::Detection>& dets = m_tool->lastDetections();
    m_dets = dets;
    ui->m_table->setRowCount(static_cast<int>(dets.size()));

    const auto put = [this](int row, int col, const QString& text) {
        auto* item = new QTableWidgetItem(text);
        ui->m_table->setItem(row, col, item);
    };

    for (int i = 0; i < static_cast<int>(dets.size()); ++i)
    {
        const vfsm::Detection& d = dets[i];
        put(i, 0, QString::number(i + 1));
        put(i, 1, QString::number(d.similarity, 'f', 2));
        put(i, 2, QString::number(d.center.x, 'f', 1));
        put(i, 3, QString::number(d.center.y, 'f', 1));
        put(i, 4, QString::number(d.angle, 'f', 1));
        put(i, 5, QString::number(d.scale, 'f', 2));
    }

    if (dets.empty())
        ui->m_matchStatus->setText(QString::fromUtf8("未找到目标：可降低相似度阈值，或扩大角度/尺度范围后重新训练"));
    else
        ui->m_matchStatus->setText(QString::fromUtf8("匹配到 %1 个目标，最高分 %2")
            .arg(dets.size())
            .arg(dets.front().similarity, 0, 'f', 2));
}

// 界面自注册：typeId 与工具程序集中的 VF_REGISTER_TOOL 保持一致。
VF_REGISTER_TOOL_EDITOR("TemplateMatchTool", TemplateMatchTool, TemplateMatchToolWidget);
