#include "FeatureMatchToolWidget.h"
#include "ui_FeatureMatchToolWidget.h"
#include "FeatureMatchTool.h"
#include "FrameToolPlugin.h"
#include "RoiImageViewWidget.h"
#include "ImageViewWidget.h"

#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <opencv2/imgcodecs.hpp>

FeatureMatchToolWidget::FeatureMatchToolWidget(FeatureMatchTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::FeatureMatchToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    if (m_tool)
    {
        m_updating = true;
        ui->mFeaturesSpin->setValue(m_tool->numFeatures());
        ui->mRatioSpin->setValue(m_tool->ratio());
        ui->mInliersSpin->setValue(m_tool->minInliers());
        m_updating = false;

        if (m_tool->hasTemplate())
        {
            view()->setImage(matToQImage(m_tool->templateImage()));
            view()->fitToWindow();
            ui->mSummary->setText(QString::fromUtf8("已加载工程中的模板 %1×%2，可直接执行")
                .arg(m_tool->templateImage().cols).arg(m_tool->templateImage().rows));
        }

        const auto changed = [this]() { applyToTool(); };
        connect(ui->mFeaturesSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [changed](int) { changed(); });
        connect(ui->mRatioSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->mInliersSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [changed](int) { changed(); });
        connect(ui->m_browseBtn, &QPushButton::clicked, this, [this]() { browseTemplate(); });
        connect(ui->mPathEdit, &QLineEdit::editingFinished, this, [this]() { loadTemplate(ui->mPathEdit->text()); });
    }
}

FeatureMatchToolWidget::~FeatureMatchToolWidget()
{
    delete ui;
}

void FeatureMatchToolWidget::browseTemplate()
{
    const QString f = QFileDialog::getOpenFileName(this, QString::fromUtf8("选择模板图"), QString(),
        QString::fromUtf8("图片 (*.png *.jpg *.jpeg *.bmp *.tif *.tiff)"));
    if (f.isEmpty())
        return;
    ui->mPathEdit->setText(f);
    loadTemplate(f);
}

void FeatureMatchToolWidget::loadTemplate(const QString& path)
{
    if (!m_tool || path.trimmed().isEmpty())
        return;

    cv::Mat img = cv::imread(path.toStdString(), cv::IMREAD_COLOR);
    if (img.empty())
    {
        ui->mSummary->setText(QString::fromUtf8("无法加载图像：%1").arg(path));
        return;
    }

    m_tool->setTemplate(img);
    view()->setImage(matToQImage(img));
    view()->fitToWindow();
    ui->mSummary->setText(QString::fromUtf8("模板已加载 %1×%2，点「执行」在上游图上匹配")
        .arg(img.cols).arg(img.rows));

    applyToTool();
}

void FeatureMatchToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;
    m_tool->setNumFeatures(ui->mFeaturesSpin->value());
    m_tool->setRatio(ui->mRatioSpin->value());
    m_tool->setMinInliers(ui->mInliersSpin->value());
    requestRefresh();
}

void FeatureMatchToolWidget::refreshResultPage()
{
    if (!m_tool || currentImage().empty())
    {
        ui->mSummary->setText(QString::fromUtf8("尚未执行"));
        return;
    }

    ui->mSummary->setText(QString::fromUtf8("模板关键点：%1\n匹配内点：%2\n置信度：%3")
        .arg(m_tool->templateKeypointCount())
        .arg(m_tool->lastMatchCount())
        .arg(m_tool->lastScore(), 0, 'f', 3));
}

VF_REGISTER_TOOL_EDITOR("FeatureMatchTool", FeatureMatchTool, FeatureMatchToolWidget);
