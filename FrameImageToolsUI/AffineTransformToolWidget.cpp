#include "AffineTransformToolWidget.h"
#include "ui_AffineTransformToolWidget.h"
#include "AffineTransformTool.h"
#include "FrameToolPlugin.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QVBoxLayout>
#include <opencv2/imgproc.hpp>

AffineTransformToolWidget::AffineTransformToolWidget(AffineTransformTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::AffineTransformToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    ui->m_interpCombo->addItem(QString::fromUtf8("最近邻"), cv::INTER_NEAREST);
    ui->m_interpCombo->addItem(QString::fromUtf8("双线性"), cv::INTER_LINEAR);
    ui->m_interpCombo->addItem(QString::fromUtf8("双三次"), cv::INTER_CUBIC);
    ui->m_interpCombo->addItem(QString::fromUtf8("区域"), cv::INTER_AREA);

    if (m_tool)
    {
        syncFromTool();

        const auto changed = [this]() { applyToTool(); };
        connect(ui->m_transXSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->m_transYSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->m_angleSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->m_scaleSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->m_interpCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [changed](int) { changed(); });
    }
    else
    {
        ui->m_scaleSpin->setValue(1.0);
    }
}

AffineTransformToolWidget::~AffineTransformToolWidget()
{
    delete ui;
}

void AffineTransformToolWidget::syncFromTool()
{
    m_updating = true;
    ui->m_transXSpin->setValue(m_tool->transX());
    ui->m_transYSpin->setValue(m_tool->transY());
    ui->m_angleSpin->setValue(m_tool->angle());
    ui->m_scaleSpin->setValue(m_tool->scale());
    const int idx = ui->m_interpCombo->findData(m_tool->interpolation());
    ui->m_interpCombo->setCurrentIndex(idx < 0 ? 1 : idx);
    m_updating = false;
}

void AffineTransformToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setTransX(ui->m_transXSpin->value());
    m_tool->setTransY(ui->m_transYSpin->value());
    m_tool->setAngle(ui->m_angleSpin->value());
    m_tool->setScale(ui->m_scaleSpin->value());
    m_tool->setInterpolation(ui->m_interpCombo->currentData().toInt());

    requestRefresh();
}

void AffineTransformToolWidget::refreshResultPage()
{
    const cv::Mat img = currentImage();
    if (img.empty())
    {
        ui->m_summary->setText(QString::fromUtf8("尚未执行"));
        return;
    }

    ui->m_summary->setText(QString::fromUtf8("输出图像：%1 × %2，%3 通道\n平移 (%4, %5)，旋转 %6°，缩放 %7")
        .arg(img.cols).arg(img.rows).arg(img.channels())
        .arg(ui->m_transXSpin->value(), 0, 'f', 2)
        .arg(ui->m_transYSpin->value(), 0, 'f', 2)
        .arg(ui->m_angleSpin->value(), 0, 'f', 3)
        .arg(ui->m_scaleSpin->value(), 0, 'f', 4));
}

// 界面自注册：typeId 与工具程序集中的 VF_REGISTER_TOOL 保持一致。
VF_REGISTER_TOOL_EDITOR("AffineTransformTool", AffineTransformTool, AffineTransformToolWidget);
