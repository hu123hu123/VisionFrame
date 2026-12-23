#include "FormatToolWidget.h"
#include "ui_FormatToolWidget.h"
#include "FormatTool.h"
#include "FrameToolPlugin.h"

#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QVBoxLayout>

FormatToolWidget::FormatToolWidget(FormatTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::FormatToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    if (m_tool)
    {
        m_updating = true;
        ui->mFormatEdit->setText(QString::fromStdString(m_tool->formatText()));
        ui->mDecimalsSpin->setValue(m_tool->decimals());
        m_updating = false;

        connect(ui->mFormatEdit, &QLineEdit::editingFinished, this, [this]() { applyToTool(); });
        connect(ui->mDecimalsSpin, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this](int) { applyToTool(); });
    }
}

FormatToolWidget::~FormatToolWidget()
{
    delete ui;
}

void FormatToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    // 格式模板决定输入终端数量：模板里出现 {5} 就该有 6 个输入终端。
    // 改模板后若所需终端数变了，要通知宿主重建节点终端。
    const int before = m_tool->requiredInputCount();

    m_tool->setFormatText(ui->mFormatEdit->text().toStdString());
    m_tool->setDecimals(ui->mDecimalsSpin->value());

    if (m_tool->requiredInputCount() != before)
        notifyPortsChanged();

    requestRefresh();
}

void FormatToolWidget::refreshResultPage()
{
    if (!m_tool || currentImage().empty())
    {
        ui->mPreview->setText(QString::fromUtf8("尚未执行"));
        return;
    }

    ui->mPreview->setText(QString::fromUtf8("输出文本：\n%1")
        .arg(QString::fromStdString(m_tool->lastText())));
}

VF_REGISTER_TOOL_EDITOR("FormatTool", FormatTool, FormatToolWidget);
