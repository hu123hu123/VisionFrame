#include "DelayToolWidget.h"
#include "ui_DelayToolWidget.h"
#include "DelayTool.h"
#include "FrameToolPlugin.h"

#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
#include <QVBoxLayout>

DelayToolWidget::DelayToolWidget(DelayTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::DelayToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    if (m_tool)
    {
        ui->mDelaySpin->setValue(m_tool->delayMs());
        connect(ui->mDelaySpin, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this](int) { applyToTool(); });
    }
}

DelayToolWidget::~DelayToolWidget()
{
    delete ui;
}

void DelayToolWidget::applyToTool()
{
    if (!m_tool)
        return;
    m_tool->setDelayMs(ui->mDelaySpin->value());
}

void DelayToolWidget::refreshResultPage()
{
    ui->mSummary->setText(QString::fromUtf8("已延时 %1 ms（图像原样透传到 OutputImage）")
        .arg(ui->mDelaySpin->value()));
}

VF_REGISTER_TOOL_EDITOR("DelayTool", DelayTool, DelayToolWidget);
