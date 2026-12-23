#include "MorphologyToolWidget.h"
#include "ui_MorphologyToolWidget.h"
#include "MorphologyTool.h"
#include "FrameToolPlugin.h"

#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
#include <QVBoxLayout>

MorphologyToolWidget::MorphologyToolWidget(MorphologyTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::MorphologyToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    ui->m_opCombo->addItem(QString::fromUtf8("腐蚀"), MorphologyTool::Erode);
    ui->m_opCombo->addItem(QString::fromUtf8("膨胀"), MorphologyTool::Dilate);
    ui->m_opCombo->addItem(QString::fromUtf8("开运算（先腐蚀后膨胀）"), MorphologyTool::Open);
    ui->m_opCombo->addItem(QString::fromUtf8("闭运算（先膨胀后腐蚀）"), MorphologyTool::Close);
    ui->m_opCombo->addItem(QString::fromUtf8("形态学梯度"), MorphologyTool::Gradient);

    ui->m_shapeCombo->addItem(QString::fromUtf8("矩形"), MorphologyTool::Rect);
    ui->m_shapeCombo->addItem(QString::fromUtf8("椭圆"), MorphologyTool::Ellipse);
    ui->m_shapeCombo->addItem(QString::fromUtf8("十字"), MorphologyTool::Cross);

    if (m_tool)
    {
        syncFromTool();
        const auto changed = [this]() { applyToTool(); };
        connect(ui->m_opCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [changed](int) { changed(); });
        connect(ui->m_shapeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [changed](int) { changed(); });
        connect(ui->m_kernelSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [changed](int) { changed(); });
        connect(ui->m_iterSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [changed](int) { changed(); });
    }
}

MorphologyToolWidget::~MorphologyToolWidget()
{
    delete ui;
}

void MorphologyToolWidget::syncFromTool()
{
    m_updating = true;
    const int opIdx = ui->m_opCombo->findData(m_tool->opType());
    ui->m_opCombo->setCurrentIndex(opIdx < 0 ? 0 : opIdx);
    const int shapeIdx = ui->m_shapeCombo->findData(m_tool->kernelShape());
    ui->m_shapeCombo->setCurrentIndex(shapeIdx < 0 ? 0 : shapeIdx);
    ui->m_kernelSpin->setValue(m_tool->kernelSize());
    ui->m_iterSpin->setValue(m_tool->iterations());
    m_updating = false;
}

void MorphologyToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setOpType(ui->m_opCombo->currentData().toInt());
    m_tool->setKernelShape(ui->m_shapeCombo->currentData().toInt());
    m_tool->setKernelSize(ui->m_kernelSpin->value());
    m_tool->setIterations(ui->m_iterSpin->value());

    requestRefresh();
}

void MorphologyToolWidget::refreshResultPage()
{
    const cv::Mat img = currentImage();
    if (img.empty())
    {
        ui->m_summary->setText(QString::fromUtf8("尚未执行"));
        return;
    }

    ui->m_summary->setText(QString::fromUtf8("输出图像：%1 × %2，%3 通道\n%4，核 %5×%5，迭代 %6 次")
        .arg(img.cols).arg(img.rows).arg(img.channels())
        .arg(ui->m_opCombo->currentText())
        .arg(ui->m_kernelSpin->value())
        .arg(ui->m_iterSpin->value()));
}

VF_REGISTER_TOOL_EDITOR("MorphologyTool", MorphologyTool, MorphologyToolWidget);
