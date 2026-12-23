#include "BlobToolWidget.h"
#include "ui_BlobToolWidget.h"
#include "BlobTool.h"
#include "FrameToolPlugin.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QSpinBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

BlobToolWidget::BlobToolWidget(BlobTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::BlobToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    ui->m_modeCombo->addItem(QString::fromUtf8("Otsu 自动阈值"), 1);
    ui->m_modeCombo->addItem(QString::fromUtf8("固定阈值"), 0);
    ui->m_inverseCombo->addItem(QString::fromUtf8("亮目标"), 0);
    ui->m_inverseCombo->addItem(QString::fromUtf8("暗目标"), 1);

    ui->m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    ui->m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);

    if (m_tool)
    {
        syncFromTool();
        const auto changed = [this]() {
            if (m_updating)
                return;
            updateEnableState();
            applyToTool();
        };
        connect(ui->m_modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [changed](int) { changed(); });
        connect(ui->m_inverseCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [changed](int) { changed(); });
        connect(ui->m_thresholdSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->m_minAreaSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->m_maxAreaSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [changed](double) { changed(); });
        connect(ui->m_maxCountSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [changed](int) { changed(); });
    }

    updateEnableState();
}

BlobToolWidget::~BlobToolWidget()
{
    delete ui;
}

void BlobToolWidget::syncFromTool()
{
    m_updating = true;
    ui->m_modeCombo->setCurrentIndex(m_tool->otsu() ? 0 : 1);
    ui->m_thresholdSpin->setValue(m_tool->threshold());
    ui->m_inverseCombo->setCurrentIndex(m_tool->inverse() ? 1 : 0);
    ui->m_minAreaSpin->setValue(m_tool->minArea());
    ui->m_maxAreaSpin->setValue(m_tool->maxArea() > 1e7 ? 1e8 : m_tool->maxArea());
    ui->m_maxCountSpin->setValue(m_tool->maxCount());
    m_updating = false;
}

void BlobToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    m_tool->setOtsu(ui->m_modeCombo->currentData().toInt() != 0);
    m_tool->setThreshold(ui->m_thresholdSpin->value());
    m_tool->setInverse(ui->m_inverseCombo->currentData().toInt() != 0);
    m_tool->setMinArea(ui->m_minAreaSpin->value());
    m_tool->setMaxArea(ui->m_maxAreaSpin->value());
    m_tool->setMaxCount(ui->m_maxCountSpin->value());

    requestRefresh();
}

void BlobToolWidget::updateEnableState()
{
    ui->m_thresholdSpin->setEnabled(ui->m_modeCombo->currentData().toInt() == 0);
}

void BlobToolWidget::refreshResultPage()
{
    ui->m_table->setRowCount(0);
    if (!m_tool)
        return;

    const std::vector<BlobItem>& blobs = m_tool->lastBlobs();
    ui->m_table->setRowCount(static_cast<int>(blobs.size()));

    const auto put = [this](int row, int col, const QString& text) {
        ui->m_table->setItem(row, col, new QTableWidgetItem(text));
    };

    for (int i = 0; i < static_cast<int>(blobs.size()); ++i)
    {
        const BlobItem& b = blobs[i];
        put(i, 0, QString::number(i + 1));
        put(i, 1, QString::number(b.center.x, 'f', 1));
        put(i, 2, QString::number(b.center.y, 'f', 1));
        put(i, 3, QString::number(b.area, 'f', 0));
        put(i, 4, QString::number(b.box.width));
        put(i, 5, QString::number(b.box.height));
    }

    ui->m_status->setText(blobs.empty()
        ? QString::fromUtf8("未找到斑点：放宽面积范围或调整阈值")
        : QString::fromUtf8("共 %1 个斑点，最大面积 %2").arg(blobs.size()).arg(blobs.front().area, 0, 'f', 0));
}

VF_REGISTER_TOOL_EDITOR("BlobTool", BlobTool, BlobToolWidget);
