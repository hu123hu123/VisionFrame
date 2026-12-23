#pragma once
#include "ToolPanel.h"

namespace Ui {
class BlobToolWidget;
}

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QSpinBox;
class QTableWidget;
class BlobTool;

// 斑点分析参数面板：二值化方式 + 面积过滤 + 结果明细表。
class BlobToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit BlobToolWidget(BlobTool* tool = nullptr, QWidget* parent = nullptr);
    ~BlobToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void syncFromTool();
    void applyToTool();
    void updateEnableState();

    Ui::BlobToolWidget* ui{ nullptr };
    BlobTool*       m_tool{ nullptr };
    bool            m_updating{ false };
};
