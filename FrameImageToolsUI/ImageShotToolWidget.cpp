#include "ImageShotToolWidget.h"
#include "ui_ImageShotToolWidget.h"
#include "ImageShotTool.h"
#include "FrameToolPlugin.h"
#include "RoiImageViewWidget.h"

#include <QLabel>
#include <QVBoxLayout>
#include <algorithm>

ImageShotToolWidget::ImageShotToolWidget(ImageShotTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::ImageShotToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    enableRoiEdit(true); // 在图像区拖拽框选裁剪区域

    connect(view(), &RoiImageViewWidget::roiChanged, this,
        [this](const QRectF& r) {
            if (m_updating)
                return;
            applyRoiToTool(r);
        });

    if (m_tool)
    {
        FRect roi;
        if (m_tool->getRoiRect(&roi) && roi.valid())
        {
            m_updating = true;
            view()->setRoi(QRectF(roi.x, roi.y, roi.w, roi.h));
            m_updating = false;
        }
    }
}

ImageShotToolWidget::~ImageShotToolWidget()
{
    delete ui;
}

void ImageShotToolWidget::onImageShown()
{
    ensureRoi();

    if (!m_tool)
        return;

    FRect roi;
    if (!m_tool->getRoiRect(&roi) || !roi.valid())
        return;

    m_updating = true;
    view()->setRoi(QRectF(roi.x, roi.y, roi.w, roi.h));
    m_updating = false;
}

void ImageShotToolWidget::ensureRoi()
{
    if (!m_tool)
        return;

    FRect roi;
    if (m_tool->getRoiRect(&roi) && roi.valid())
        return;

    NodeData data;
    if (!host() || !host()->fetchInput("InputImage", &data))
        return;
    const cv::Mat* img = std::any_cast<cv::Mat>(&data);
    if (!img || img->empty())
        return;

    FRect def;
    def.w = img->cols / 3.0;
    def.h = img->rows / 3.0;
    def.x = (img->cols - def.w) / 2.0;
    def.y = (img->rows - def.h) / 2.0;
    m_tool->setRoiRect(def);

    m_updating = true;
    view()->setRoi(QRectF(def.x, def.y, def.w, def.h));
    m_updating = false;
}

void ImageShotToolWidget::beforeRun()
{
    ensureRoi();
}

void ImageShotToolWidget::applyRoiToTool(const QRectF& r)
{
    if (!m_tool)
        return;

    FRect roi;
    roi.x = r.x();
    roi.y = r.y();
    roi.w = r.width();
    roi.h = r.height();

    // 约束在图像范围内，避免越界后工具静默返回错误
    const cv::Mat img = currentImage();
    if (!img.empty())
    {
        roi.x = std::max(0.0, roi.x);
        roi.y = std::max(0.0, roi.y);
        roi.w = std::min(roi.w, static_cast<double>(img.cols) - roi.x);
        roi.h = std::min(roi.h, static_cast<double>(img.rows) - roi.y);
    }

    m_tool->setRoiRect(roi);
    requestRefresh();
}

void ImageShotToolWidget::refreshResultPage()
{
    const cv::Mat img = currentImage();
    if (img.empty())
    {
        ui->m_summary->setText(QString::fromUtf8("尚未执行"));
        return;
    }

    FRect roi;
    QString roiText = QString::fromUtf8("未设置");
    if (m_tool && m_tool->getRoiRect(&roi) && roi.valid())
        roiText = QString::fromUtf8("(%1, %2)  %3 × %4")
                      .arg(roi.x, 0, 'f', 0).arg(roi.y, 0, 'f', 0)
                      .arg(roi.w, 0, 'f', 0).arg(roi.h, 0, 'f', 0);

    ui->m_summary->setText(QString::fromUtf8("输入图像：%1 × %2\n裁剪区域：%3")
        .arg(img.cols).arg(img.rows).arg(roiText));
}

// 界面自注册：typeId 与工具程序集中的 VF_REGISTER_TOOL 保持一致。
VF_REGISTER_TOOL_EDITOR("ImageShotTool", ImageShotTool, ImageShotToolWidget);
