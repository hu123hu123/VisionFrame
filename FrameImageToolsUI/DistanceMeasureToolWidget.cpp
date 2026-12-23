#include "DistanceMeasureToolWidget.h"
#include "ui_DistanceMeasureToolWidget.h"
#include "DistanceMeasureTool.h"
#include "FrameToolPlugin.h"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QVBoxLayout>

DistanceMeasureToolWidget::DistanceMeasureToolWidget(DistanceMeasureTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::DistanceMeasureToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    if (m_tool)
    {
        syncFromTool();
        const auto changed = [this]() { applyToTool(); };
        for (QDoubleSpinBox* spin : { ui->m_p1xSpin, ui->m_p1ySpin, ui->m_p2xSpin, ui->m_p2ySpin })
            connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                [changed](double) { changed(); });
    }
}

DistanceMeasureToolWidget::~DistanceMeasureToolWidget()
{
    delete ui;
}

void DistanceMeasureToolWidget::syncFromTool()
{
    m_updating = true;
    ui->m_p1xSpin->setValue(m_tool->p1x());
    ui->m_p1ySpin->setValue(m_tool->p1y());
    ui->m_p2xSpin->setValue(m_tool->p2x());
    ui->m_p2ySpin->setValue(m_tool->p2y());
    m_updating = false;
}

void DistanceMeasureToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setP1x(ui->m_p1xSpin->value());
    m_tool->setP1y(ui->m_p1ySpin->value());
    m_tool->setP2x(ui->m_p2xSpin->value());
    m_tool->setP2y(ui->m_p2ySpin->value());

    requestRefresh();
}

void DistanceMeasureToolWidget::refreshResultPage()
{
    const double dx = ui->m_p2xSpin->value() - ui->m_p1xSpin->value();
    const double dy = ui->m_p2ySpin->value() - ui->m_p1ySpin->value();
    const double dist = std::sqrt(dx * dx + dy * dy);
    const double angle = std::atan2(dy, dx) * 180.0 / 3.14159265358979323846;

    ui->m_summary->setText(QString::fromUtf8("距离：%1 px\n连线角度：%2°\n点1 (%3, %4) → 点2 (%5, %6)")
        .arg(dist, 0, 'f', 2)
        .arg(angle, 0, 'f', 2)
        .arg(ui->m_p1xSpin->value(), 0, 'f', 1).arg(ui->m_p1ySpin->value(), 0, 'f', 1)
        .arg(ui->m_p2xSpin->value(), 0, 'f', 1).arg(ui->m_p2ySpin->value(), 0, 'f', 1));
}

VF_REGISTER_TOOL_EDITOR("DistanceMeasureTool", DistanceMeasureTool, DistanceMeasureToolWidget);
