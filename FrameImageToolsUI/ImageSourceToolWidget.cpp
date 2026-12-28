#include "ImageSourceToolWidget.h"
#include "ui_ImageSourceToolWidget.h"
#include "ImageSourceTool.h"
#include "FrameToolPlugin.h"

#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

ImageSourceToolWidget::ImageSourceToolWidget(ImageSourceTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::ImageSourceToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    if (m_tool)
    {
        ui->m_pathEdit->setText(QString::fromStdString(m_tool->imagePath()));
        connect(ui->m_browseBtn, &QPushButton::clicked, this, [this]() { browse(); });
        connect(ui->m_pathEdit, &QLineEdit::editingFinished, this, [this]() { applyToTool(); });
    }
}

ImageSourceToolWidget::~ImageSourceToolWidget()
{
    delete ui;
}

void ImageSourceToolWidget::browse()
{
    // 路径可能是相对工程目录的写法，对话框起始位置按解析后的实际路径给
    const QString initial = QString::fromStdString(FrameToolBase::resolvePath(
        m_tool ? m_tool->imagePath() : std::string()));
    const QString f = QFileDialog::getOpenFileName(this, QString::fromUtf8("选择图像"), initial,
        QString::fromUtf8("图片 (*.png *.jpg *.jpeg *.bmp *.tif *.tiff)"));
    if (f.isEmpty())
        return;

    ui->m_pathEdit->setText(f);
    applyToTool();
}

void ImageSourceToolWidget::applyToTool()
{
    if (!m_tool)
        return;

    m_tool->setImagePath(ui->m_pathEdit->text().toStdString());
    run(); // 图像源没有参数联动，改路径就直接重新读一遍
}

void ImageSourceToolWidget::refreshResultPage()
{
    const cv::Mat img = currentImage();
    if (img.empty())
    {
        ui->m_summary->setText(QString::fromUtf8("尚未读到图像"));
        return;
    }

    ui->m_summary->setText(QString::fromUtf8("图像：%1 × %2，%3 通道，8 位\n路径：%4")
        .arg(img.cols).arg(img.rows).arg(img.channels())
        .arg(ui->m_pathEdit->text()));
}

// 界面自注册：typeId 与工具程序集中的 VF_REGISTER_TOOL 保持一致。
VF_REGISTER_TOOL_EDITOR("ImageSourceTool", ImageSourceTool, ImageSourceToolWidget);
