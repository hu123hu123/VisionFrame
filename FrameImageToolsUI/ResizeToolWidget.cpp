#include "ResizeToolWidget.h"
#include "ui_ResizeToolWidget.h"
#include "ResizeTool.h"
#include "FrameToolPlugin.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QSpinBox>
#include <QVBoxLayout>
#include <opencv2/imgproc.hpp>

ResizeToolWidget::ResizeToolWidget(ResizeTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::ResizeToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    ui->mModeCombo->addItem(QString::fromUtf8("按比例"), ResizeTool::ByScale);
    ui->mModeCombo->addItem(QString::fromUtf8("按目标尺寸"), ResizeTool::BySize);

    ui->mInterpCombo->addItem(QString::fromUtf8("最近邻（最快）"), cv::INTER_NEAREST);
    ui->mInterpCombo->addItem(QString::fromUtf8("双线性"), cv::INTER_LINEAR);
    ui->mInterpCombo->addItem(QString::fromUtf8("双三次（放大最清晰）"), cv::INTER_CUBIC);
    ui->mInterpCombo->addItem(QString::fromUtf8("区域（缩小最平滑）"), cv::INTER_AREA);

    if (m_tool)
    {
        syncFromTool();
        const auto changed = [this]() {
            if (m_updating)
                return;
            updateEnableState();
            applyToTool();
        };
        connect(ui->mModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [changed](int) { changed(); });
        connect(ui->mInterpCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [changed](int) { changed(); });
        connect(ui->mScaleSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->mWidthSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [changed](int) { changed(); });
        connect(ui->mHeightSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [changed](int) { changed(); });
    }

    updateEnableState();
}

ResizeToolWidget::~ResizeToolWidget()
{
    delete ui;
}

void ResizeToolWidget::syncFromTool()
{
    m_updating = true;
    const int idx = ui->mModeCombo->findData(m_tool->mode());
    ui->mModeCombo->setCurrentIndex(idx < 0 ? 0 : idx);
    ui->mScaleSpin->setValue(m_tool->scale());
    ui->mWidthSpin->setValue(m_tool->targetWidth());
    ui->mHeightSpin->setValue(m_tool->targetHeight());
    const int i = ui->mInterpCombo->findData(m_tool->interpolation());
    ui->mInterpCombo->setCurrentIndex(i < 0 ? 1 : i);
    m_updating = false;
}

void ResizeToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setMode(ui->mModeCombo->currentData().toInt());
    m_tool->setScale(ui->mScaleSpin->value());
    m_tool->setTargetWidth(ui->mWidthSpin->value());
    m_tool->setTargetHeight(ui->mHeightSpin->value());
    m_tool->setInterpolation(ui->mInterpCombo->currentData().toInt());

    requestRefresh();
}

void ResizeToolWidget::updateEnableState()
{
    const bool byScale = (ui->mModeCombo->currentData().toInt() == ResizeTool::ByScale);
    ui->mScaleSpin->setEnabled(byScale);
    ui->mWidthSpin->setEnabled(!byScale);
    ui->mHeightSpin->setEnabled(!byScale);
}

void ResizeToolWidget::refreshResultPage()
{
    const cv::Mat img = currentImage();
    if (img.empty())
    {
        ui->mSummary->setText(QString::fromUtf8("尚未执行"));
        return;
    }
    ui->mSummary->setText(QString::fromUtf8("输出图像：%1 × %2，%3 通道\n插值：%4")
        .arg(img.cols).arg(img.rows).arg(img.channels())
        .arg(ui->mInterpCombo->currentText()));
}

VF_REGISTER_TOOL_EDITOR("ResizeTool", ResizeTool, ResizeToolWidget);
