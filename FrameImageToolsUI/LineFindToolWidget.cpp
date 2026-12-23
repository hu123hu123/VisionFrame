#include "LineFindToolWidget.h"
#include "ui_LineFindToolWidget.h"
#include "LineFindTool.h"
#include "FrameToolPlugin.h"
#include "RoiImageViewWidget.h"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
#include <QVBoxLayout>
#include <algorithm>

LineFindToolWidget::LineFindToolWidget(LineFindTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::LineFindToolWidget)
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

    if (m_tool)
    {
        syncFromTool();
        const auto changed = [this]() { applyToTool(); };
        connect(ui->mCannyLowSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->mCannyHighSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->mHoughSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [changed](int) { changed(); });
        connect(ui->mMinLenSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->mMaxGapSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->mMaxLinesSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [changed](int) { changed(); });
    }
}

LineFindToolWidget::~LineFindToolWidget()
{
    delete ui;
}

void LineFindToolWidget::syncFromTool()
{
    m_updating = true;
    ui->mCannyLowSpin->setValue(m_tool->cannyLow());
    ui->mCannyHighSpin->setValue(m_tool->cannyHigh());
    ui->mHoughSpin->setValue(m_tool->houghThreshold());
    ui->mMinLenSpin->setValue(m_tool->minLineLength());
    ui->mMaxGapSpin->setValue(m_tool->maxLineGap());
    ui->mMaxLinesSpin->setValue(m_tool->maxLines());
    m_updating = false;
}

void LineFindToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setCannyLow(ui->mCannyLowSpin->value());
    m_tool->setCannyHigh(ui->mCannyHighSpin->value());
    m_tool->setHoughThreshold(ui->mHoughSpin->value());
    m_tool->setMinLineLength(ui->mMinLenSpin->value());
    m_tool->setMaxLineGap(ui->mMaxGapSpin->value());
    m_tool->setMaxLines(ui->mMaxLinesSpin->value());

    requestRefresh();
}

void LineFindToolWidget::applyRoiToTool(const QRectF& r)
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

void LineFindToolWidget::showRoi()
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

void LineFindToolWidget::ensureRoi()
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

void LineFindToolWidget::onImageShown()
{
    ensureRoi();
    showRoi();
}

void LineFindToolWidget::beforeRun()
{
    ensureRoi();
}

void LineFindToolWidget::refreshResultPage()
{
    if (!m_tool)
        return;

    if (currentImage().empty())
    {
        ui->mSummary->setText(QString::fromUtf8("尚未执行"));
        return;
    }

    ui->mSummary->setText(QString::fromUtf8("找到直线：%1 条\n最长线角度：%2°")
        .arg(m_tool->lastLineCount())
        .arg(m_tool->lastAngle(), 0, 'f', 2));
}

VF_REGISTER_TOOL_EDITOR("LineFindTool", LineFindTool, LineFindToolWidget);
