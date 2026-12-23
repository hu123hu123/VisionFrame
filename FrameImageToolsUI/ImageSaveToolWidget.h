#pragma once
#include "ToolPanel.h"

namespace Ui {
class ImageSaveToolWidget;
}

#include <QString>

class QComboBox;
class QLabel;
class QLineEdit;
class ImageSaveTool;

// 图像保存参数面板：保存路径 + 文件格式；点「执行」才真正写盘（不做自动执行）。
class ImageSaveToolWidget : public ToolPanel
{
    Q_OBJECT
public:
    explicit ImageSaveToolWidget(ImageSaveTool* tool = nullptr, QWidget* parent = nullptr);
    ~ImageSaveToolWidget() override;

protected:
    void refreshResultPage() override;

private:
    void browse();
    void applyToTool();
    void applySuffix();

    Ui::ImageSaveToolWidget* ui{ nullptr };
    ImageSaveTool* m_tool{ nullptr };
    QString        m_lastSaved;
    bool           m_updating{ false };
};
