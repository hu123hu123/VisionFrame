#include "EdgeFindToolWidget.h"
#include "ui_EdgeFindToolWidget.h"
#include "EdgeFindTool.h"
#include "FrameToolPlugin.h"
#include "RoiImageViewWidget.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
#include <QVBoxLayout>
#include <algorithm>

EdgeFindToolWidget::EdgeFindToolWidget(EdgeFindTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::EdgeFindToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    enableRoiEdit(true); // 在图像区框选搜索区域

    ui->m_directionCombo->addItem(QString::fromUtf8("水平扫描（找竖直边）"), EdgeFindTool::Horizontal);
    ui->m_directionCombo->addItem(QString::fromUtf8("垂直扫描（找水平边）"), EdgeFindTool::Vertical);

    ui->m_polarityCombo->addItem(QString::fromUtf8("任意"), EdgeFindTool::Any);
    ui->m_polarityCombo->addItem(QString::fromUtf8("由暗到亮"), EdgeFindTool::DarkToBright);
    ui->m_polarityCombo->addItem(QString::fromUtf8("由亮到暗"), EdgeFindTool::BrightToDark);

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
        connect(ui->m_directionCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [changed](int) { changed(); });
        connect(ui->m_polarityCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [changed](int) { changed(); });
        connect(ui->m_thresholdSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->m_blurSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [changed](int) { changed(); });
    }
}

EdgeFindToolWidget::~EdgeFindToolWidget()
{
    delete ui;
}

void EdgeFindToolWidget::syncFromTool()
{
    m_updating = true;
    const int dirIdx = ui->m_directionCombo->findData(m_tool->scanDirection());
    ui->m_directionCombo->setCurrentIndex(dirIdx < 0 ? 0 : dirIdx);
    const int polIdx = ui->m_polarityCombo->findData(m_tool->polarity());
    ui->m_polarityCombo->setCurrentIndex(polIdx < 0 ? 0 : polIdx);
    ui->m_thresholdSpin->setValue(m_tool->threshold());
    ui->m_blurSpin->setValue(m_tool->blurSize());
    m_updating = false;
}

void EdgeFindToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setScanDirection(ui->m_directionCombo->currentData().toInt());
    m_tool->setPolarity(ui->m_polarityCombo->currentData().toInt());
    m_tool->setThreshold(ui->m_thresholdSpin->value());
    m_tool->setBlurSize(ui->m_blurSpin->value());

    requestRefresh();
}

void EdgeFindToolWidget::applyRoiToTool(const QRectF& r)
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

void EdgeFindToolWidget::showRoi()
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

void EdgeFindToolWidget::onImageShown()
{
    ensureRoi();
    showRoi();
}

void EdgeFindToolWidget::ensureRoi()
{
    if (!m_tool)
        return;

    FRect roi;
    if (m_tool->getRoiRect(&roi) && roi.valid())
        return;

    // 没有 ROI 时给一个居中的默认搜索区（画面中央 1/3），否则全图逐行扫出来全是噪声边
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

void EdgeFindToolWidget::beforeRun()
{
    ensureRoi(); // 第一次执行前把默认搜索区补上
}

void EdgeFindToolWidget::refreshResultPage()
{
    const cv::Mat img = currentImage();
    if (img.empty())
    {
        ui->m_summary->setText(QString::fromUtf8("尚未执行"));
        return;
    }

    ui->m_summary->setText(QString::fromUtf8("边点数：%1\n拟合直线角度：%2°\n扫描方向：%3")
        .arg(m_tool ? static_cast<int>(m_tool->lastEdgePoints().size()) : 0)
        .arg(m_tool ? m_tool->lastAngle() : 0.0, 0, 'f', 2)
        .arg(ui->m_directionCombo->currentText()));
}

VF_REGISTER_TOOL_EDITOR("EdgeFindTool", EdgeFindTool, EdgeFindToolWidget);
