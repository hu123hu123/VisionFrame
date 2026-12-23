#include "ConditionToolWidget.h"
#include "ui_ConditionToolWidget.h"
#include "ConditionTool.h"
#include "FrameToolPlugin.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QVBoxLayout>

ConditionToolWidget::ConditionToolWidget(ConditionTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::ConditionToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    ui->mCompareCombo->addItem(QString::fromUtf8("≥ 大于等于"), ConditionTool::GreaterEqual);
    ui->mCompareCombo->addItem(QString::fromUtf8("> 大于"), ConditionTool::Greater);
    ui->mCompareCombo->addItem(QString::fromUtf8("≤ 小于等于"), ConditionTool::LessEqual);
    ui->mCompareCombo->addItem(QString::fromUtf8("< 小于"), ConditionTool::Less);
    ui->mCompareCombo->addItem(QString::fromUtf8("= 等于"), ConditionTool::Equal);
    ui->mCompareCombo->addItem(QString::fromUtf8("≠ 不等于"), ConditionTool::NotEqual);
    ui->mCompareCombo->addItem(QString::fromUtf8("∈ 落在区间内"), ConditionTool::InRange);

    if (m_tool)
    {
        syncFromTool();
        const auto changed = [this]() {
            if (m_updating)
                return;
            updateEnableState();
            applyToTool();
        };
        connect(ui->mCompareCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [changed](int) { changed(); });
        for (QDoubleSpinBox* s : { ui->mThresholdSpin, ui->mLowerSpin, ui->mUpperSpin, ui->mFallbackSpin })
            connect(s, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
    }

    updateEnableState();
}

ConditionToolWidget::~ConditionToolWidget()
{
    delete ui;
}

void ConditionToolWidget::syncFromTool()
{
    m_updating = true;
    const int idx = ui->mCompareCombo->findData(m_tool->compare());
    ui->mCompareCombo->setCurrentIndex(idx < 0 ? 0 : idx);
    ui->mThresholdSpin->setValue(m_tool->threshold());
    ui->mLowerSpin->setValue(m_tool->lower());
    ui->mUpperSpin->setValue(m_tool->upper());
    ui->mFallbackSpin->setValue(m_tool->fallbackValue());
    m_updating = false;
}

void ConditionToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setCompare(ui->mCompareCombo->currentData().toInt());
    m_tool->setThreshold(ui->mThresholdSpin->value());
    m_tool->setLower(ui->mLowerSpin->value());
    m_tool->setUpper(ui->mUpperSpin->value());
    m_tool->setFallbackValue(ui->mFallbackSpin->value());

    requestRefresh();
}

void ConditionToolWidget::updateEnableState()
{
    const bool inRange = (ui->mCompareCombo->currentData().toInt() == ConditionTool::InRange);
    ui->mThresholdSpin->setEnabled(!inRange);
    ui->mLowerSpin->setEnabled(inRange);
    ui->mUpperSpin->setEnabled(inRange);
}

void ConditionToolWidget::refreshResultPage()
{
    if (!m_tool)
        return;

    if (currentImage().empty())
    {
        ui->mVerdict->setText(QString::fromUtf8("尚未执行"));
        ui->mVerdict->setStyleSheet(QStringLiteral("font-size:22px; font-weight:bold;"));
        return;
    }

    const bool ok = m_tool->lastResult();
    ui->mVerdict->setText(QString::fromUtf8("%1\n判定值 = %2")
        .arg(ok ? QStringLiteral("OK") : QStringLiteral("NG"))
        .arg(m_tool->lastValue(), 0, 'f', 4));
    ui->mVerdict->setStyleSheet(ok
        ? QStringLiteral("font-size:22px; font-weight:bold; color:#2e8b57;")
        : QStringLiteral("font-size:22px; font-weight:bold; color:#c0392b;"));
}

VF_REGISTER_TOOL_EDITOR("ConditionTool", ConditionTool, ConditionToolWidget);
