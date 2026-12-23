#include "ImageThresholdToolWidget.h"
#include "ui_ImageThresholdToolWidget.h"
#include "ImageThresholdTool.h"
#include "FrameToolPlugin.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
#include <QVBoxLayout>
#include <opencv2/imgproc.hpp>

ImageThresholdToolWidget::ImageThresholdToolWidget(ImageThresholdTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::ImageThresholdToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    ui->m_modeCombo->addItem(QString::fromUtf8("固定阈值"), ImageThresholdTool::Fixed);
    ui->m_modeCombo->addItem(QString::fromUtf8("Otsu 自动阈值"), ImageThresholdTool::Otsu);
    ui->m_modeCombo->addItem(QString::fromUtf8("自适应阈值"), ImageThresholdTool::Adaptive);

    ui->m_inverseCombo->addItem(QString::fromUtf8("前景为亮（>阈值取白）"), 0);
    ui->m_inverseCombo->addItem(QString::fromUtf8("前景为暗（<阈值取白）"), 1);

    if (m_tool)
    {
        syncFromTool();
        const auto changed = [this]() {
            if (m_updating)
                return;
            updateEnableState();
            applyToTool();
        };
        connect(ui->m_modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [changed](int) { changed(); });
        connect(ui->m_inverseCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [changed](int) { changed(); });
        connect(ui->m_thresholdSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->m_maxValueSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [changed](int) { changed(); });
        connect(ui->m_blockSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [changed](int) { changed(); });
        connect(ui->m_cSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
    }

    updateEnableState();
}

ImageThresholdToolWidget::~ImageThresholdToolWidget()
{
    delete ui;
}

void ImageThresholdToolWidget::syncFromTool()
{
    m_updating = true;
    const int idx = ui->m_modeCombo->findData(m_tool->mode());
    ui->m_modeCombo->setCurrentIndex(idx < 0 ? 1 : idx);
    ui->m_thresholdSpin->setValue(m_tool->threshold());
    ui->m_maxValueSpin->setValue(m_tool->maxValue());
    ui->m_inverseCombo->setCurrentIndex(m_tool->inverse() ? 1 : 0);
    ui->m_blockSpin->setValue(m_tool->blockSize());
    ui->m_cSpin->setValue(m_tool->c());
    m_updating = false;
}

void ImageThresholdToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setMode(ui->m_modeCombo->currentData().toInt());
    m_tool->setThreshold(ui->m_thresholdSpin->value());
    m_tool->setMaxValue(ui->m_maxValueSpin->value());
    m_tool->setInverse(ui->m_inverseCombo->currentData().toInt() != 0);
    m_tool->setBlockSize(ui->m_blockSpin->value());
    m_tool->setC(ui->m_cSpin->value());

    requestRefresh();
}

void ImageThresholdToolWidget::updateEnableState()
{
    const int mode = ui->m_modeCombo->currentData().toInt();
    ui->m_thresholdSpin->setEnabled(mode == ImageThresholdTool::Fixed);
    ui->m_blockSpin->setEnabled(mode == ImageThresholdTool::Adaptive);
    ui->m_cSpin->setEnabled(mode == ImageThresholdTool::Adaptive);
}

void ImageThresholdToolWidget::refreshResultPage()
{
    const cv::Mat img = currentImage();
    if (img.empty())
    {
        ui->m_summary->setText(QString::fromUtf8("尚未执行"));
        return;
    }

    // 前景占比：调阈值时最直观的反馈
    double ratio = 0.0;
    if (img.channels() == 1)
        ratio = cv::countNonZero(img) * 100.0 / static_cast<double>(img.total());

    ui->m_summary->setText(QString::fromUtf8("输出图像：%1 × %2，单通道\n前景占比：%3 %\n阈值方式：%4")
        .arg(img.cols).arg(img.rows)
        .arg(ratio, 0, 'f', 1)
        .arg(ui->m_modeCombo->currentText()));
}

VF_REGISTER_TOOL_EDITOR("ImageThresholdTool", ImageThresholdTool, ImageThresholdToolWidget);
