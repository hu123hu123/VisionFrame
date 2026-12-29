#include "ImageSaveToolWidget.h"
#include "ui_ImageSaveToolWidget.h"
#include "ImageSaveTool.h"
#include "FrameToolPlugin.h"
#include "AppPath.h"

#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

ImageSaveToolWidget::ImageSaveToolWidget(ImageSaveTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::ImageSaveToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    ui->m_formatCombo->addItem(QStringLiteral("PNG"), QStringLiteral(".png"));
    ui->m_formatCombo->addItem(QStringLiteral("BMP"), QStringLiteral(".bmp"));
    ui->m_formatCombo->addItem(QStringLiteral("JPG"), QStringLiteral(".jpg"));
    ui->m_formatCombo->addItem(QStringLiteral("TIFF"), QStringLiteral(".tif"));

    if (m_tool)
    {
        m_updating = true;
        ui->m_pathEdit->setText(vfpath::toRelative(QString::fromStdString(m_tool->savePath())));
        const QString suffix = QFileInfo(ui->m_pathEdit->text()).suffix().toLower();
        for (int i = 0; i < ui->m_formatCombo->count(); ++i)
        {
            if (ui->m_formatCombo->itemData(i).toString().mid(1) == suffix)
            {
                ui->m_formatCombo->setCurrentIndex(i);
                break;
            }
        }
        m_updating = false;

        connect(ui->m_browseBtn, &QPushButton::clicked, this, [this]() { browse(); });
        connect(ui->m_pathEdit, &QLineEdit::editingFinished, this, [this]() { applyToTool(); });
        connect(ui->m_formatCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
                if (m_updating)
                    return;
                applySuffix();
                applyToTool();
            });
    }
}

ImageSaveToolWidget::~ImageSaveToolWidget()
{
    delete ui;
}

void ImageSaveToolWidget::browse()
{
    const QString filter = QString::fromUtf8("图片 (*.png *.bmp *.jpg *.tif)");
    // 对话框起始位置按「软件目录 + 相对路径」展开后的实际路径给
    const QString initial = vfpath::toAbsolute(ui->m_pathEdit->text());
    const QString f = QFileDialog::getSaveFileName(this, QString::fromUtf8("保存图像"),
        initial, filter);
    if (f.isEmpty())
        return;

    ui->m_pathEdit->setText(vfpath::toRelative(f));
    applySuffix();
    applyToTool();
}

void ImageSaveToolWidget::applySuffix()
{
    QString path = ui->m_pathEdit->text().trimmed();
    if (path.isEmpty())
        return;

    const QString suffix = ui->m_formatCombo->currentData().toString();
    const QFileInfo info(path);
    // 用 path()（保留相对目录）而不是 absolutePath()，避免相对路径被扩成绝对路径
    QString dir = info.path();
    if (dir == QStringLiteral("."))
        dir.clear();
    const QString fileName = info.completeBaseName() + suffix;
    if (!info.suffix().isEmpty())
        path = dir.isEmpty() ? fileName : dir + QStringLiteral("/") + fileName;
    else
        path += suffix;

    const bool blocked = ui->m_pathEdit->blockSignals(true);
    ui->m_pathEdit->setText(path);
    ui->m_pathEdit->blockSignals(blocked);
}

void ImageSaveToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    // UI 层拼接：相对路径按软件所在目录拼成绝对路径后交给工具本体写盘
    m_tool->setSavePath(vfpath::toAbsolute(ui->m_pathEdit->text()).toStdString());
    m_lastSaved.clear();
    ui->m_summary->setText(QString::fromUtf8("参数已改：点「执行」写盘"));
}

void ImageSaveToolWidget::refreshResultPage()
{
    const QString path = ui->m_pathEdit->text().trimmed();
    if (path.isEmpty())
    {
        ui->m_summary->setText(QString::fromUtf8("尚未设置保存路径"));
        return;
    }

    const cv::Mat img = currentImage();
    ui->m_summary->setText(QString::fromUtf8("已写入：%1\n输入图像：%2 × %3，%4 通道")
        .arg(path)
        .arg(img.empty() ? 0 : img.cols)
        .arg(img.empty() ? 0 : img.rows)
        .arg(img.empty() ? 0 : img.channels()));
}

// 界面自注册：typeId 与工具程序集中的 VF_REGISTER_TOOL 保持一致。
VF_REGISTER_TOOL_EDITOR("ImageSaveTool", ImageSaveTool, ImageSaveToolWidget);
