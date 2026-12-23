#include "MirrorToolWidget.h"
#include "ui_MirrorToolWidget.h"
#include "MirrorTool.h"
#include "FrameToolPlugin.h"

#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QVBoxLayout>

MirrorToolWidget::MirrorToolWidget(MirrorTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::MirrorToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    ui->mDirCombo->addItem(QString::fromUtf8("水平（左右翻）"), MirrorTool::Horizontal);
    ui->mDirCombo->addItem(QString::fromUtf8("垂直（上下翻）"), MirrorTool::Vertical);
    ui->mDirCombo->addItem(QString::fromUtf8("双向（旋转 180°）"), MirrorTool::Both);

    if (m_tool)
    {
        const int idx = ui->mDirCombo->findData(m_tool->direction());
        ui->mDirCombo->setCurrentIndex(idx < 0 ? 0 : idx);
        connect(ui->mDirCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { applyToTool(); });
    }
}

MirrorToolWidget::~MirrorToolWidget()
{
    delete ui;
}

void MirrorToolWidget::applyToTool()
{
    if (!m_tool)
        return;
    m_tool->setDirection(ui->mDirCombo->currentData().toInt());
    requestRefresh();
}

void MirrorToolWidget::refreshResultPage()
{
    const cv::Mat img = currentImage();
    if (img.empty())
    {
        ui->mSummary->setText(QString::fromUtf8("尚未执行"));
        return;
    }
    ui->mSummary->setText(QString::fromUtf8("输出图像：%1 × %2\n翻转方向：%3")
        .arg(img.cols).arg(img.rows).arg(ui->mDirCombo->currentText()));
}

VF_REGISTER_TOOL_EDITOR("MirrorTool", MirrorTool, MirrorToolWidget);
