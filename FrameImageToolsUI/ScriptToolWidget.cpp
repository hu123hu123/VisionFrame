#include "ScriptToolWidget.h"
#include "ui_ScriptToolWidget.h"
#include "ScriptEditorDialog.h"
#include "ScriptTool.h"
#include "FrameToolPlugin.h"
#include "AppPath.h"

#include <QDesktopServices>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QUrl>
#include <QVBoxLayout>

ScriptToolWidget::ScriptToolWidget(ScriptTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , ui(new Ui::ScriptToolWidget)
    , m_tool(tool)
{
    ui->setupUi(this);
    setParamPage(ui->paramPage);
    setResultPage(ui->resultPage);

    if (m_tool)
    {
        syncFromTool();

        connect(ui->m_openBtn, &QPushButton::clicked, this, [this]() {
            ScriptEditorDialog dlg(QString::fromStdString(m_tool->scriptCode()),
                                   QString::fromStdString(m_tool->sourcePath()), this);
            dlg.exec();

            // 内容直接写回工具，随工程保存
            m_tool->setScriptCode(dlg.code().toStdString());
            m_tool->setSourcePath(dlg.importedPath().toStdString());
            syncFromTool();
            reloadScriptPreview();
            requestRefresh();
        });

        connect(ui->mPathEdit, &QLineEdit::editingFinished, this, [this]() {
            applyToTool();
            reloadScriptPreview();
        });
        connect(ui->mInputsEdit, &QLineEdit::editingFinished, this, [this]() { applyToTool(); });
        connect(ui->mOutputsEdit, &QLineEdit::editingFinished, this, [this]() { applyToTool(); });
        connect(ui->mTimeoutSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) { applyToTool(); });

        reloadScriptPreview();
    }
}

ScriptToolWidget::~ScriptToolWidget()
{
    delete ui;
}

void ScriptToolWidget::syncFromTool()
{
    m_updating = true;
    const QString src = vfpath::toRelative(QString::fromStdString(m_tool->sourcePath()));
    ui->mPathEdit->setText(src.isEmpty() ? QString::fromUtf8("（未关联文件，随工具保存）") : src);
    ui->mInputsEdit->setText(QString::fromStdString(m_tool->inputsSpec()));
    ui->mOutputsEdit->setText(QString::fromStdString(m_tool->outputsSpec()));
    ui->mTimeoutSpin->setValue(m_tool->timeoutMs());
    m_updating = false;
}

void ScriptToolWidget::applyToTool()
{
    if (m_updating || !m_tool)
        return;

    // 终端名单变了 → 需要宿主重建节点终端
    const bool portsChanged = (ui->mInputsEdit->text().toStdString() != m_tool->inputsSpec())
                              || (ui->mOutputsEdit->text().toStdString() != m_tool->outputsSpec());

    // 脚本内容由编辑器回写，这里不动它；来源路径只读显示
    m_tool->setInputsSpec(ui->mInputsEdit->text().trimmed().toStdString());
    m_tool->setOutputsSpec(ui->mOutputsEdit->text().trimmed().toStdString());
    m_tool->setTimeoutMs(ui->mTimeoutSpin->value());

    if (portsChanged)
        notifyPortsChanged();

    requestRefresh();
}

void ScriptToolWidget::reloadScriptPreview()
{
    if (!m_tool)
        return;
    ui->mPreview->setPlainText(QString::fromStdString(m_tool->scriptCode()));
}

void ScriptToolWidget::refreshResultPage()
{
    if (!m_tool || currentImage().empty() == false)
    {
        // 脚本工具不产出图像，这里只看执行状态
    }

    const QString err = QString::fromStdString(m_tool ? m_tool->lastError() : std::string());
    if (!err.isEmpty())
    {
        ui->mStatus->setText(QString::fromUtf8("上次执行失败：%1").arg(err));
        ui->mStatus->setStyleSheet(QStringLiteral("color:#c0392b;"));
    }
    else
    {
        ui->mStatus->setText(QString::fromUtf8("就绪（脚本在独立进程中执行）"));
        ui->mStatus->setStyleSheet(QStringLiteral("color:#2e8b57;"));
    }
}

VF_REGISTER_TOOL_EDITOR("ScriptTool", ScriptTool, ScriptToolWidget);
