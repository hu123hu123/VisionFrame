#include "ImageArithmeticToolWidget.h"
#include "ui_ImageArithmeticToolWidget.h"
#include "ImageArithmeticTool.h"
#include "FrameToolPlugin.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QVBoxLayout>

ImageArithmeticToolWidget::ImageArithmeticToolWidget(ImageArithmeticTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::ImageArithmeticToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    ui->mOpCombo->addItem(QString::fromUtf8("加"), ImageArithmeticTool::Add);
    ui->mOpCombo->addItem(QString::fromUtf8("减"), ImageArithmeticTool::Subtract);
    ui->mOpCombo->addItem(QString::fromUtf8("绝对差（找差异最常用）"), ImageArithmeticTool::AbsDiff);
    ui->mOpCombo->addItem(QString::fromUtf8("乘"), ImageArithmeticTool::Multiply);
    ui->mOpCombo->addItem(QString::fromUtf8("按位与"), ImageArithmeticTool::BitAnd);
    ui->mOpCombo->addItem(QString::fromUtf8("按位或"), ImageArithmeticTool::BitOr);
    ui->mOpCombo->addItem(QString::fromUtf8("按位异或"), ImageArithmeticTool::BitXor);

    if (m_tool)
    {
        syncFromTool();
        const auto changed = [this]() { applyToTool(); };
        connect(ui->mOpCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [changed](int) { changed(); });
        connect(ui->mConstantSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->mGainSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
    }
}

ImageArithmeticToolWidget::~ImageArithmeticToolWidget()
{
    delete ui;
}

void ImageArithmeticToolWidget::syncFromTool()
{
    m_updating = true;
    const int idx = ui->mOpCombo->findData(m_tool->opType());
    ui->mOpCombo->setCurrentIndex(idx < 0 ? 0 : idx);
    ui->mConstantSpin->setValue(m_tool->constant());
    ui->mGainSpin->setValue(m_tool->gain());
    m_updating = false;
}

void ImageArithmeticToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setOpType(ui->mOpCombo->currentData().toInt());
    m_tool->setConstant(ui->mConstantSpin->value());
    m_tool->setGain(ui->mGainSpin->value());

    requestRefresh();
}

void ImageArithmeticToolWidget::refreshResultPage()
{
    const cv::Mat img = currentImage();
    if (img.empty())
    {
        ui->mSummary->setText(QString::fromUtf8("尚未执行"));
        return;
    }

    ui->mSummary->setText(QString::fromUtf8("输出图像：%1 × %2，%3 通道\n运算：%4（增益 %5）")
        .arg(img.cols).arg(img.rows).arg(img.channels())
        .arg(ui->mOpCombo->currentText())
        .arg(ui->mGainSpin->value(), 0, 'f', 2));
}

VF_REGISTER_TOOL_EDITOR("ImageArithmeticTool", ImageArithmeticTool, ImageArithmeticToolWidget);
