#include "ImageGrayscaleToolWidget.h"
#include "ui_ImageGrayscaleToolWidget.h"
#include "ImageGrayscaleTool.h"
#include "FrameToolPlugin.h"

#include <QLabel>
#include <QVBoxLayout>

ImageGrayscaleToolWidget::ImageGrayscaleToolWidget(ImageGrayscaleTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::ImageGrayscaleToolWidget)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);
}

ImageGrayscaleToolWidget::~ImageGrayscaleToolWidget()
{
    delete ui;
}

void ImageGrayscaleToolWidget::refreshResultPage()
{
    const cv::Mat img = currentImage();
    if (img.empty())
    {
        ui->m_summary->setText(QString::fromUtf8("尚未执行"));
        return;
    }

    ui->m_summary->setText(QString::fromUtf8("输出图像：%1 × %2，%3 通道")
        .arg(img.cols).arg(img.rows).arg(img.channels()));
}

// 界面自注册：typeId 与工具程序集中的 VF_REGISTER_TOOL 保持一致。
VF_REGISTER_TOOL_EDITOR("ImageGrayscaleTool", ImageGrayscaleTool, ImageGrayscaleToolWidget);
