#pragma once
#include "ToolPanel.h"

namespace Ui {
class FeatureMatchToolWidget;
}

class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class FeatureMatchTool;

// 特征匹配参数面板：加载模板图 + ORB 参数，执行后显示透视框与内点数。
class FeatureMatchToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit FeatureMatchToolWidget(FeatureMatchTool* tool = nullptr, QWidget* parent = nullptr);
    ~FeatureMatchToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void browseTemplate();
    void loadTemplate(const QString& path);
    void applyToTool();

    Ui::FeatureMatchToolWidget* ui{ nullptr };
    FeatureMatchTool* m_tool{ nullptr };
    bool            m_updating{ false };
};
