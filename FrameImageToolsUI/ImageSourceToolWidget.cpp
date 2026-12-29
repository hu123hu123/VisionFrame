#include "ImageSourceToolWidget.h"
#include "ui_ImageSourceToolWidget.h"
#include "ImageSourceTool.h"
#include "FrameToolPlugin.h"
#include "AppPath.h"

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
        // 界面显示相对软件目录的写法；工具本体里始终是拼接好的绝对路径
        ui->m_pathEdit->setText(vfpath::toRelative(QString::fromStdString(m_tool->imagePath())));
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
    // 对话框起始位置按「软件目录 + 相对路径」展开后的实际路径给
    const QString initial = vfpath::toAbsolute(ui->m_pathEdit->text());
    const QString f = QFileDialog::getOpenFileName(this, QString::fromUtf8("选择图像"), initial,
        QString::fromUtf8("图片 (*.png *.jpg *.jpeg *.bmp *.tif *.tiff)"));
    if (f.isEmpty())
        return;

    ui->m_pathEdit->setText(vfpath::toRelative(f));
    applyToTool();
}

void ImageSourceToolWidget::applyToTool()
{
    if (!m_tool)
        return;

    // UI 层拼接：相对路径按软件所在目录拼成绝对路径后交给工具本体读取
    m_tool->setImagePath(vfpath::toAbsolute(ui->m_pathEdit->text()).toStdString());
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
