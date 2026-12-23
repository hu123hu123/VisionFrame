#include "TemplateMatchToolWidget.h"
#include "ui_TemplateMatchToolWidget.h"
#include "TemplateMatchTool.h"
#include "FrameToolPlugin.h"
#include "RoiImageViewWidget.h"
#include "ImageViewWidget.h"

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
    setResultPage(ui->resultPage);

    enableRoiEdit(true); // 训练时在图像区框选模板

    connect(ui->m_browseBtn, &QPushButton::clicked, this, [this]() { browseTrainImage(); });
    connect(ui->m_trainBtn, &QPushButton::clicked, this, [this]() { trainTemplate(); });
    connect(ui->m_trainPathEdit, &QLineEdit::editingFinished, this,
        [this]() { loadTrainImage(ui->m_trainPathEdit->text()); });

    connect(view(), &RoiImageViewWidget::roiChanged, this,
        [this](const QRectF& r) {
            if (m_updating || r.isEmpty() || !m_inTrainMode)
                return;
            invalidateMatcher();
            ui->m_trainStatus->setText(QString::fromUtf8("已框选模板区域，点「训练模板」生成特征"));
        });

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

    enableRoiEdit(true);
    view()->setImage(matToQImage(img));
    m_updating = true;
    view()->setRoi(QRectF());
    m_updating = false;
    view()->fitToWindow();

    ui->m_trainStatus->setText(QString::fromUtf8("已加载训练图像 %1×%2，请在图像区框选目标")
        .arg(img.cols).arg(img.rows));
}

void TemplateMatchToolWidget::trainTemplate()
{
    if (m_trainImage.empty())
    {
        ui->m_trainStatus->setText(QString::fromUtf8("请先加载训练图像"));
        return;
    }

    const QRectF roiF = view()->roiRect();
    if (roiF.isEmpty() || roiF.width() < 8.0 || roiF.height() < 8.0)
    {
        ui->m_trainStatus->setText(QString::fromUtf8("请先在图像区框选目标作为模板（至少 8×8）"));
        return;
    }

    const QRect r = roiF.toRect().intersected(QRect(0, 0, m_trainImage.cols, m_trainImage.rows));
    if (r.isEmpty())
    {
        ui->m_trainStatus->setText(QString::fromUtf8("模板区域越界"));
        return;
    }

    m_template = m_trainImage(cv::Rect(r.x(), r.y(), r.width(), r.height())).clone();
    m_templateRoi = cv::Rect(r.x(), r.y(), r.width(), r.height());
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
    for (const cv::Point2f& p : m_matcher->previewFeatures())
    {
        const cv::Point pt(cvRound(p.x) + m_templateRoi.x, cvRound(p.y) + m_templateRoi.y);
        cv::circle(preview, pt, 1, cv::Scalar(0, 0, 255), -1, cv::LINE_AA);
    }
    cv::rectangle(preview, m_templateRoi, cv::Scalar(0, 255, 0), 1, cv::LINE_AA);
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
    enableRoiEdit(true);
    view()->setImage(matToQImage(m_trainPreview));

    m_updating = true;
    view()->setRoi(QRectF(m_templateRoi.x, m_templateRoi.y,
                          m_templateRoi.width, m_templateRoi.height));
    m_updating = false;
}

void TemplateMatchToolWidget::beforeRun()
{
    // 执行时看的是上游实时图，训练预览要让位
    if (m_inTrainMode)
    {
        m_inTrainMode = false;
        enableRoiEdit(false);
        m_updating = true;
        view()->setRoi(QRectF());
        m_updating = false;
    }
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
