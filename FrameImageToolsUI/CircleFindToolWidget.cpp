#include "CircleFindToolWidget.h"
#include "ui_CircleFindToolWidget.h"
#include "CircleFindTool.h"
#include "FrameToolPlugin.h"
#include "RoiImageViewWidget.h"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
#include <QVBoxLayout>
#include <algorithm>

CircleFindToolWidget::CircleFindToolWidget(CircleFindTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::CircleFindToolWidget)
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
        for (QDoubleSpinBox* s : { ui->mDpSpin, ui->mMinDistSpin, ui->mParam1Spin, ui->mParam2Spin })
            connect(s, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        for (QSpinBox* s : { ui->mMinRadiusSpin, ui->mMaxRadiusSpin, ui->mMaxCountSpin })
            connect(s, QOverload<int>::of(&QSpinBox::valueChanged), this, [changed](int) { changed(); });
    }
}

CircleFindToolWidget::~CircleFindToolWidget()
{
    delete ui;
}

void CircleFindToolWidget::syncFromTool()
{
    m_updating = true;
    ui->mDpSpin->setValue(m_tool->dp());
    ui->mMinDistSpin->setValue(m_tool->minDist());
    ui->mParam1Spin->setValue(m_tool->param1());
    ui->mParam2Spin->setValue(m_tool->param2());
    ui->mMinRadiusSpin->setValue(m_tool->minRadius());
    ui->mMaxRadiusSpin->setValue(m_tool->maxRadius());
    ui->mMaxCountSpin->setValue(m_tool->maxCircles());
    m_updating = false;
}

void CircleFindToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setDp(ui->mDpSpin->value());
    m_tool->setMinDist(ui->mMinDistSpin->value());
    m_tool->setParam1(ui->mParam1Spin->value());
    m_tool->setParam2(ui->mParam2Spin->value());
    m_tool->setMinRadius(ui->mMinRadiusSpin->value());
    m_tool->setMaxRadius(ui->mMaxRadiusSpin->value());
    m_tool->setMaxCircles(ui->mMaxCountSpin->value());

    requestRefresh();
}

void CircleFindToolWidget::applyRoiToTool(const QRectF& r)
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

void CircleFindToolWidget::showRoi()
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

void CircleFindToolWidget::ensureRoi()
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

void CircleFindToolWidget::onImageShown()
{
    ensureRoi();
    showRoi();
}

void CircleFindToolWidget::beforeRun()
{
    ensureRoi();
}

void CircleFindToolWidget::refreshResultPage()
{
    if (!m_tool)
        return;

    if (currentImage().empty())
    {
        ui->mSummary->setText(QString::fromUtf8("尚未执行"));
        return;
    }

    ui->mSummary->setText(QString::fromUtf8("找到圆：%1 个\n最大半径：%2 px")
        .arg(m_tool->lastCount())
        .arg(m_tool->lastRadius(), 0, 'f', 1));
}

VF_REGISTER_TOOL_EDITOR("CircleFindTool", CircleFindTool, CircleFindToolWidget);
