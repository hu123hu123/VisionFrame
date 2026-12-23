#include "ImageEnhanceToolWidget.h"
#include "ui_ImageEnhanceToolWidget.h"
#include "ImageEnhanceTool.h"
#include "FrameToolPlugin.h"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

ImageEnhanceToolWidget::ImageEnhanceToolWidget(ImageEnhanceTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::ImageEnhanceToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    if (m_tool)
    {
        syncFromTool();
        const auto changed = [this]() { applyToTool(); };
        connect(ui->m_brightnessSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->m_contrastSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->m_gammaSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });

        connect(ui->m_resetBtn, &QPushButton::clicked, this, [this]() {
            m_updating = true;
            ui->m_brightnessSpin->setValue(0);
            ui->m_contrastSpin->setValue(1.0);
            ui->m_gammaSpin->setValue(1.0);
            m_updating = false;
            applyToTool();
        });
    }
    else
    {
        ui->m_contrastSpin->setValue(1.0);
        ui->m_gammaSpin->setValue(1.0);
    }
}

ImageEnhanceToolWidget::~ImageEnhanceToolWidget()
{
    delete ui;
}

void ImageEnhanceToolWidget::syncFromTool()
{
    m_updating = true;
    ui->m_brightnessSpin->setValue(m_tool->brightness());
    ui->m_contrastSpin->setValue(m_tool->contrast());
    ui->m_gammaSpin->setValue(m_tool->gamma());
    m_updating = false;
}

void ImageEnhanceToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setBrightness(ui->m_brightnessSpin->value());
    m_tool->setContrast(ui->m_contrastSpin->value());
    m_tool->setGamma(ui->m_gammaSpin->value());

    requestRefresh();
}

void ImageEnhanceToolWidget::refreshResultPage()
{
    const cv::Mat img = currentImage();
    if (img.empty())
    {
        ui->m_summary->setText(QString::fromUtf8("尚未执行"));
        return;
    }

    ui->m_summary->setText(QString::fromUtf8("输出图像：%1 × %2，%3 通道\n亮度 %4，对比度 %5，Gamma %6")
        .arg(img.cols).arg(img.rows).arg(img.channels())
        .arg(ui->m_brightnessSpin->value(), 0, 'f', 0)
        .arg(ui->m_contrastSpin->value(), 0, 'f', 2)
        .arg(ui->m_gammaSpin->value(), 0, 'f', 2));
}

VF_REGISTER_TOOL_EDITOR("ImageEnhanceTool", ImageEnhanceTool, ImageEnhanceToolWidget);
