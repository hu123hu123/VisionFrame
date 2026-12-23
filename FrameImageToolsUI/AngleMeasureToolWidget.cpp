#include "AngleMeasureToolWidget.h"
#include "ui_AngleMeasureToolWidget.h"
#include "AngleMeasureTool.h"
#include "FrameToolPlugin.h"

#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QLabel>
#include <QVBoxLayout>
#include <cmath>

AngleMeasureToolWidget::AngleMeasureToolWidget(AngleMeasureTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::AngleMeasureToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    if (m_tool)
    {
        syncFromTool();
        const auto changed = [this]() { applyToTool(); };
        for (QDoubleSpinBox* s : { ui->mP1x, ui->mP1y, ui->mP2x, ui->mP2y, ui->mP3x, ui->mP3y })
            connect(s, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
    }
}

AngleMeasureToolWidget::~AngleMeasureToolWidget()
{
    delete ui;
}

void AngleMeasureToolWidget::syncFromTool()
{
    m_updating = true;
    ui->mP1x->setValue(m_tool->p1x());
    ui->mP1y->setValue(m_tool->p1y());
    ui->mP2x->setValue(m_tool->p2x());
    ui->mP2y->setValue(m_tool->p2y());
    ui->mP3x->setValue(m_tool->p3x());
    ui->mP3y->setValue(m_tool->p3y());
    m_updating = false;
}

void AngleMeasureToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setP1x(ui->mP1x->value());
    m_tool->setP1y(ui->mP1y->value());
    m_tool->setP2x(ui->mP2x->value());
    m_tool->setP2y(ui->mP2y->value());
    m_tool->setP3x(ui->mP3x->value());
    m_tool->setP3y(ui->mP3y->value());

    requestRefresh();
}

void AngleMeasureToolWidget::refreshResultPage()
{
    if (!m_tool || currentImage().empty())
    {
        ui->mSummary->setText(QString::fromUtf8("尚未执行"));
        return;
    }

    ui->mSummary->setText(QString::fromUtf8("夹角：%1°\n    （%2 rad）")
        .arg(m_tool->lastAngle(), 0, 'f', 3)
        .arg(m_tool->lastAngle() * 3.14159265358979323846 / 180.0, 0, 'f', 4));
}

VF_REGISTER_TOOL_EDITOR("AngleMeasureTool", AngleMeasureTool, AngleMeasureToolWidget);
