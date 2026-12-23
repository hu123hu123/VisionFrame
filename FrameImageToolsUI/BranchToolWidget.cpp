#include "BranchToolWidget.h"
#include "ui_BranchToolWidget.h"
#include "BranchTool.h"
#include "FrameToolPlugin.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QVBoxLayout>

BranchToolWidget::BranchToolWidget(BranchTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::BranchToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    ui->mCompareCombo->addItem(QString::fromUtf8("≥ 大于等于"), BranchTool::GreaterEqual);
    ui->mCompareCombo->addItem(QString::fromUtf8("> 大于"), BranchTool::Greater);
    ui->mCompareCombo->addItem(QString::fromUtf8("≤ 小于等于"), BranchTool::LessEqual);
    ui->mCompareCombo->addItem(QString::fromUtf8("< 小于"), BranchTool::Less);
    ui->mCompareCombo->addItem(QString::fromUtf8("= 等于"), BranchTool::Equal);
    ui->mCompareCombo->addItem(QString::fromUtf8("≠ 不等于"), BranchTool::NotEqual);

    if (m_tool)
    {
        syncFromTool();
        const auto changed = [this]() { applyToTool(); };
        connect(ui->mCompareCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [changed](int) { changed(); });
        connect(ui->mThresholdSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->mFallbackSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
    }
}

BranchToolWidget::~BranchToolWidget()
{
    delete ui;
}

void BranchToolWidget::syncFromTool()
{
    m_updating = true;
    const int idx = ui->mCompareCombo->findData(m_tool->compare());
    ui->mCompareCombo->setCurrentIndex(idx < 0 ? 0 : idx);
    ui->mThresholdSpin->setValue(m_tool->threshold());
    ui->mFallbackSpin->setValue(m_tool->fallbackValue());
    m_updating = false;
}

void BranchToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setCompare(ui->mCompareCombo->currentData().toInt());
    m_tool->setThreshold(ui->mThresholdSpin->value());
    m_tool->setFallbackValue(ui->mFallbackSpin->value());

    requestRefresh();
}

void BranchToolWidget::refreshResultPage()
{
    if (!m_tool || currentImage().empty())
    {
        ui->mVerdict->setText(QString::fromUtf8("尚未执行"));
        return;
    }

    const bool ok = m_tool->lastResult();
    ui->mVerdict->setText(QString::fromUtf8("走 %1 支路\n判定值 = %2")
        .arg(ok ? QStringLiteral("TRUE（真）") : QStringLiteral("FALSE（假）"))
        .arg(m_tool->lastValue(), 0, 'f', 4));
    ui->mVerdict->setStyleSheet(ok
        ? QStringLiteral("font-size:20px; font-weight:bold; color:#2e8b57;")
        : QStringLiteral("font-size:20px; font-weight:bold; color:#c0392b;"));
}

VF_REGISTER_TOOL_EDITOR("BranchTool", BranchTool, BranchToolWidget);
