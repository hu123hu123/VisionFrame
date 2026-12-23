#include "ColorConvertToolWidget.h"
#include "ui_ColorConvertToolWidget.h"
#include "ColorConvertTool.h"
#include "FrameToolPlugin.h"

#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QVBoxLayout>

ColorConvertToolWidget::ColorConvertToolWidget(ColorConvertTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::ColorConvertToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    ui->mTargetCombo->addItem(QString::fromUtf8("灰度"), ColorConvertTool::ToGray);
    ui->mTargetCombo->addItem(QString::fromUtf8("HSV"), ColorConvertTool::ToHSV);
    ui->mTargetCombo->addItem(QString::fromUtf8("Lab"), ColorConvertTool::ToLab);
    ui->mTargetCombo->addItem(QString::fromUtf8("RGB"), ColorConvertTool::ToRGB);

    if (m_tool)
    {
        updateChannelItems();
        syncFromTool();
        connect(ui->mTargetCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
                if (m_updating)
                    return;
                updateChannelItems();
                applyToTool();
            });
        connect(ui->mChannelCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
                if (m_updating)
                    return;
                applyToTool();
            });
    }
}

ColorConvertToolWidget::~ColorConvertToolWidget()
{
    delete ui;
}

void ColorConvertToolWidget::updateChannelItems()
{
    const int target = ui->mTargetCombo->currentData().toInt();
    const bool updating = m_updating;
    m_updating = true;

    ui->mChannelCombo->clear();
    ui->mChannelCombo->addItem(QString::fromUtf8("全部通道"), -1);
    if (target == ColorConvertTool::ToHSV)
    {
        ui->mChannelCombo->addItem(QString::fromUtf8("H 色调"), 0);
        ui->mChannelCombo->addItem(QString::fromUtf8("S 饱和度"), 1);
        ui->mChannelCombo->addItem(QString::fromUtf8("V 明度"), 2);
    }
    else if (target == ColorConvertTool::ToLab)
    {
        ui->mChannelCombo->addItem(QString::fromUtf8("L 亮度"), 0);
        ui->mChannelCombo->addItem(QString::fromUtf8("a 绿-红"), 1);
        ui->mChannelCombo->addItem(QString::fromUtf8("b 蓝-黄"), 2);
    }
    else if (target == ColorConvertTool::ToRGB)
    {
        ui->mChannelCombo->addItem(QString::fromUtf8("R"), 0);
        ui->mChannelCombo->addItem(QString::fromUtf8("G"), 1);
        ui->mChannelCombo->addItem(QString::fromUtf8("B"), 2);
    }
    ui->mChannelCombo->setEnabled(target != ColorConvertTool::ToGray);

    m_updating = updating;
}

void ColorConvertToolWidget::syncFromTool()
{
    m_updating = true;
    const int idx = ui->mTargetCombo->findData(m_tool->target());
    ui->mTargetCombo->setCurrentIndex(idx < 0 ? 0 : idx);
    updateChannelItems();
    const int chIdx = ui->mChannelCombo->findData(m_tool->channel());
    ui->mChannelCombo->setCurrentIndex(chIdx < 0 ? 0 : chIdx);
    m_updating = false;
}

void ColorConvertToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setTarget(ui->mTargetCombo->currentData().toInt());
    m_tool->setChannel(ui->mChannelCombo->currentData().toInt());

    requestRefresh();
}

void ColorConvertToolWidget::refreshResultPage()
{
    const cv::Mat img = currentImage();
    if (img.empty())
    {
        ui->mSummary->setText(QString::fromUtf8("尚未执行"));
        return;
    }

    ui->mSummary->setText(QString::fromUtf8("输出图像：%1 × %2，%3 通道\n目标空间：%4 / %5")
        .arg(img.cols).arg(img.rows).arg(img.channels())
        .arg(ui->mTargetCombo->currentText())
        .arg(ui->mChannelCombo->currentText()));
}

VF_REGISTER_TOOL_EDITOR("ColorConvertTool", ColorConvertTool, ColorConvertToolWidget);
