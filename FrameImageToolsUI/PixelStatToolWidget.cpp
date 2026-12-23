#include "PixelStatToolWidget.h"
#include "ui_PixelStatToolWidget.h"
#include "PixelStatTool.h"
#include "FrameToolPlugin.h"
#include "RoiImageViewWidget.h"

#include <QFormLayout>
#include <QLabel>
#include <QVBoxLayout>
#include <algorithm>

PixelStatToolWidget::PixelStatToolWidget(PixelStatTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::PixelStatToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    enableRoiEdit(true);

    connect(view(), &RoiImageViewWidget::roiChanged, this,
        [this](const QRectF& r) {
            if (m_updating)
                return;
            applyRoiToTool(r);
        });
}

PixelStatToolWidget::~PixelStatToolWidget()
{
    delete ui;
}

void PixelStatToolWidget::applyRoiToTool(const QRectF& r)
{
    if (!m_tool)
        return;

    FRect roi;
    roi.x = r.x();
    roi.y = r.y();
    roi.w = r.width();
    roi.h = r.height();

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

void PixelStatToolWidget::showRoi()
{
    if (!m_tool)
        return;

    FRect roi;
    if (!m_tool->getRoiRect(&roi) || !roi.valid())
        return;

    m_updating = true;
    view()->setRoi(QRectF(roi.x, roi.y, roi.w, roi.h));
    m_updating = false;
}

void PixelStatToolWidget::ensureRoi()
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
    def.w = img->cols / 2.0;
    def.h = img->rows / 2.0;
    def.x = (img->cols - def.w) / 2.0;
    def.y = (img->rows - def.h) / 2.0;
    m_tool->setRoiRect(def);

    m_updating = true;
    view()->setRoi(QRectF(def.x, def.y, def.w, def.h));
    m_updating = false;
}

void PixelStatToolWidget::onImageShown()
{
    ensureRoi();
    showRoi();
}

void PixelStatToolWidget::beforeRun()
{
    ensureRoi();
}

void PixelStatToolWidget::refreshResultPage()
{
    if (!m_tool)
        return;

    const cv::Mat img = currentImage();
    if (img.empty())
    {
        ui->mStats->setText(QString::fromUtf8("尚未执行"));
        return;
    }

    FRect roi;
    const QString area = (m_tool->getRoiRect(&roi) && roi.valid())
                             ? QString::fromUtf8("%1 × %2 px").arg(roi.w, 0, 'f', 0).arg(roi.h, 0, 'f', 0)
                             : QString::fromUtf8("整幅图");

    ui->mStats->setText(QString::fromUtf8(
        "统计区域：%1\n\n"
        "均值：%2\n"
        "标准差：%3\n"
        "最小值：%4\n"
        "最大值：%5")
        .arg(area)
        .arg(m_tool->lastMean(), 0, 'f', 2)
        .arg(m_tool->lastStdDev(), 0, 'f', 2)
        .arg(m_tool->lastMin(), 0, 'f', 0)
        .arg(m_tool->lastMax(), 0, 'f', 0));
}

VF_REGISTER_TOOL_EDITOR("PixelStatTool", PixelStatTool, PixelStatToolWidget);
