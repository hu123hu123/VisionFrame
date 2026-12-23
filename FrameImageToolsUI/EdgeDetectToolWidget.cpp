#include "EdgeDetectToolWidget.h"
#include "ui_EdgeDetectToolWidget.h"
#include "EdgeDetectTool.h"
#include "FrameToolPlugin.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
#include <QVBoxLayout>

EdgeDetectToolWidget::EdgeDetectToolWidget(EdgeDetectTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::EdgeDetectToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    ui->m_methodCombo->addItem(QString::fromUtf8("Canny"), EdgeDetectTool::Canny);
    ui->m_methodCombo->addItem(QString::fromUtf8("Sobel（梯度幅值）"), EdgeDetectTool::Sobel);
    ui->m_methodCombo->addItem(QString::fromUtf8("Laplacian"), EdgeDetectTool::Laplacian);

    if (m_tool)
    {
        syncFromTool();
        const auto changed = [this]() {
            if (m_updating)
                return;
            updateEnableState();
            applyToTool();
        };
        connect(ui->m_methodCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [changed](int) { changed(); });
        connect(ui->mLowSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->mHighSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->mApertureSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [changed](int) { changed(); });
    }

    updateEnableState();
}

EdgeDetectToolWidget::~EdgeDetectToolWidget()
{
    delete ui;
}

void EdgeDetectToolWidget::syncFromTool()
{
    m_updating = true;
    const int idx = ui->m_methodCombo->findData(m_tool->method());
    ui->m_methodCombo->setCurrentIndex(idx < 0 ? 0 : idx);
    ui->mLowSpin->setValue(m_tool->lowThreshold());
    ui->mHighSpin->setValue(m_tool->highThreshold());
    ui->mApertureSpin->setValue(m_tool->aperture());
    m_updating = false;
}

void EdgeDetectToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setMethod(ui->m_methodCombo->currentData().toInt());
    m_tool->setLowThreshold(ui->mLowSpin->value());
    m_tool->setHighThreshold(ui->mHighSpin->value());
    m_tool->setAperture(ui->mApertureSpin->value());

    requestRefresh();
}

void EdgeDetectToolWidget::updateEnableState()
{
    const bool canny = (ui->m_methodCombo->currentData().toInt() == EdgeDetectTool::Canny);
    ui->mLowSpin->setEnabled(canny);
    ui->mHighSpin->setEnabled(canny);
}

void EdgeDetectToolWidget::refreshResultPage()
{
    const cv::Mat img = currentImage();
    if (img.empty())
    {
        ui->mSummary->setText(QString::fromUtf8("尚未执行"));
        return;
    }

    ui->mSummary->setText(QString::fromUtf8("输出图像：%1 × %2\n检测方法：%3")
        .arg(img.cols).arg(img.rows)
        .arg(ui->m_methodCombo->currentText()));
}

VF_REGISTER_TOOL_EDITOR("EdgeDetectTool", EdgeDetectTool, EdgeDetectToolWidget);
