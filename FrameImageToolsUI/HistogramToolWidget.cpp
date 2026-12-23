#include "HistogramToolWidget.h"
#include "ui_HistogramToolWidget.h"
#include "HistogramTool.h"
#include "FrameToolPlugin.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
#include <QVBoxLayout>

HistogramToolWidget::HistogramToolWidget(HistogramTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::HistogramToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    ui->mModeCombo->addItem(QString::fromUtf8("CLAHE（推荐，局部自适应）"), HistogramTool::Clahi);
    ui->mModeCombo->addItem(QString::fromUtf8("全局直方图均衡"), HistogramTool::Equalize);

    if (m_tool)
    {
        syncFromTool();
        const auto changed = [this]() {
            if (m_updating)
                return;
            updateEnableState();
            applyToTool();
        };
        connect(ui->mModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [changed](int) { changed(); });
        connect(ui->mClipSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->mTileSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [changed](int) { changed(); });
    }

    updateEnableState();
}

HistogramToolWidget::~HistogramToolWidget()
{
    delete ui;
}

void HistogramToolWidget::syncFromTool()
{
    m_updating = true;
    const int idx = ui->mModeCombo->findData(m_tool->mode());
    ui->mModeCombo->setCurrentIndex(idx < 0 ? 0 : idx);
    ui->mClipSpin->setValue(m_tool->clipLimit());
    ui->mTileSpin->setValue(m_tool->tileSize());
    m_updating = false;
}

void HistogramToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setMode(ui->mModeCombo->currentData().toInt());
    m_tool->setClipLimit(ui->mClipSpin->value());
    m_tool->setTileSize(ui->mTileSpin->value());

    requestRefresh();
}

void HistogramToolWidget::updateEnableState()
{
    const bool clahe = (ui->mModeCombo->currentData().toInt() == HistogramTool::Clahi);
    ui->mClipSpin->setEnabled(clahe);
    ui->mTileSpin->setEnabled(clahe);
}

void HistogramToolWidget::refreshResultPage()
{
    const cv::Mat img = currentImage();
    if (img.empty())
    {
        ui->mSummary->setText(QString::fromUtf8("尚未执行"));
        return;
    }

    ui->mSummary->setText(QString::fromUtf8("输出图像：%1 × %2，%3 通道\n均衡方式：%4")
        .arg(img.cols).arg(img.rows).arg(img.channels())
        .arg(ui->mModeCombo->currentText()));
}

VF_REGISTER_TOOL_EDITOR("HistogramTool", HistogramTool, HistogramToolWidget);
