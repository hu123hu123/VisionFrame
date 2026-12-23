#include "ImageBlurToolWidget.h"
#include "ui_ImageBlurToolWidget.h"
#include "ImageBlurTool.h"
#include "FrameToolPlugin.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
#include <QVBoxLayout>

ImageBlurToolWidget::ImageBlurToolWidget(ImageBlurTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::ImageBlurToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    ui->m_typeCombo->addItem(QString::fromUtf8("均值滤波"), ImageBlurTool::Mean);
    ui->m_typeCombo->addItem(QString::fromUtf8("高斯滤波"), ImageBlurTool::Gaussian);
    ui->m_typeCombo->addItem(QString::fromUtf8("中值滤波"), ImageBlurTool::Median);
    ui->m_typeCombo->addItem(QString::fromUtf8("双边滤波（保边）"), ImageBlurTool::Bilateral);

    if (m_tool)
    {
        syncFromTool();

        const auto changed = [this]() { applyToTool(); };
        connect(ui->m_typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this, changed](int) { updateEnableState(); changed(); });
        connect(ui->m_kernelSpin, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [changed](int) { changed(); });
        connect(ui->m_sigmaSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            [changed](double) { changed(); });
        connect(ui->m_diameterSpin, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [changed](int) { changed(); });
    }
    else
    {
        ui->m_typeCombo->setCurrentIndex(1);
        ui->m_kernelSpin->setValue(5);
    }

    updateEnableState();
}

ImageBlurToolWidget::~ImageBlurToolWidget()
{
    delete ui;
}

void ImageBlurToolWidget::syncFromTool()
{
    m_updating = true;
    const int idx = ui->m_typeCombo->findData(m_tool->filterType());
    ui->m_typeCombo->setCurrentIndex(idx < 0 ? 1 : idx);
    ui->m_kernelSpin->setValue(m_tool->kernelSize());
    ui->m_sigmaSpin->setValue(m_tool->sigma());
    ui->m_diameterSpin->setValue(m_tool->diameter());
    m_updating = false;
}

void ImageBlurToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setFilterType(ui->m_typeCombo->currentData().toInt());
    m_tool->setKernelSize(ui->m_kernelSpin->value());
    m_tool->setSigma(ui->m_sigmaSpin->value());
    m_tool->setDiameter(ui->m_diameterSpin->value());

    requestRefresh(); // 只用阈值类参数，不需要重新训练，直接重跑
}

void ImageBlurToolWidget::updateEnableState()
{
    const int type = ui->m_typeCombo->currentData().toInt();
    const bool isGaussian = (type == ImageBlurTool::Gaussian);
    const bool isBilateral = (type == ImageBlurTool::Bilateral);

    ui->m_kernelSpin->setEnabled(type != ImageBlurTool::Bilateral);
    ui->m_sigmaSpin->setEnabled(isGaussian || isBilateral);
    ui->m_diameterSpin->setEnabled(isBilateral);
}

void ImageBlurToolWidget::refreshResultPage()
{
    const cv::Mat img = currentImage();
    if (img.empty())
    {
        ui->m_summary->setText(QString::fromUtf8("尚未执行"));
        return;
    }

    static const char* kTypeNames[] = { "均值滤波", "高斯滤波", "中值滤波", "双边滤波" };
    const int type = ui->m_typeCombo->currentData().toInt();
    const char* name = (type >= 0 && type <= 3) ? kTypeNames[type] : "未知";

    ui->m_summary->setText(QString::fromUtf8("输出图像：%1 × %2，%3 通道\n滤波类型：%4，核大小：%5")
        .arg(img.cols).arg(img.rows).arg(img.channels())
        .arg(QString::fromUtf8(name))
        .arg(ui->m_kernelSpin->value()));
}

// 界面自注册：typeId 与工具程序集中的 VF_REGISTER_TOOL 保持一致。
VF_REGISTER_TOOL_EDITOR("ImageBlurTool", ImageBlurTool, ImageBlurToolWidget);
