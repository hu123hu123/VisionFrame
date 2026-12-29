#pragma once

#include <QWidget>
#include <string>

#include "ToolEditorFactory.h"
#include "ToolEditorHost.h"

class FrameToolBase;
class GraphicPropertyPage;
class QCheckBox;
class QLabel;
class QStackedWidget;
class QTabBar;
class QTableWidget;

namespace Ui {
class PointCloudToolWidget;
}

// 3D 点云工具的统一参数面板。
//
// 界面在 PointCloudToolWidget.ui（Qt Designer）：顶部「执行 + 状态」，下方左右分栏——
// 左参数栏（QStackedWidget 按工具类型切到对应参数页 + 底部输出摘要），右显示窗口
// （点云视图 / 图像视图二选一），最底通栏说明条。同一套面板按 typeId 注册给
// FramePointTools 的全部工具，避免为每个工具各维护一份表单。
class PointCloudToolWidget : public QWidget, public IFrameToolEditor
{
    Q_OBJECT
public:
    explicit PointCloudToolWidget(FrameToolBase* tool = nullptr, QWidget* parent = nullptr);
    ~PointCloudToolWidget() override;

    QWidget* widget() override { return this; }
    void setHost(IToolEditorHost* host) override;
    void setReadOnly(bool readOnly) override;

private:
    enum class Kind
    {
        Unknown,
        Source,
        Save,
        Transform,
        Merge,
        Voxel,
        Pass,
        Outlier,
        Depth,
        Height,
        PlaneSeg,
        PlaneFit,
        Cluster,
        Shape,
        LineFit,
        Section,
        Registration,
        Caliper3D,
        Compare,
        HeightCalc,
        Volume,
        Distance,
        Angle
    };

    static Kind kindOf(const std::string& toolName);

    void setupPages();
    void setupRanges();
    void loadFromTool();
    void applyFromWidgets();
    void bindSignals();
    void updateOutlierEnable();
    void browsePath();
    void applyPath(bool autoRun);
    void run();
    void refreshSummary();
    // 记录下拉 + 显示窗口：列出输入/输出的点云与图像终端（记录），按所选记录显示；
    // 未手动选择时按「输出点云 → 输入点云 → 输出图像 → 输入图像」挑默认记录
    void refreshRecordCombo();
    void updateDisplay();
    void autoRunIfReady();
    void showStatus(const QString& text, bool error = false);
    void sync3DGraphics();       // 把工具的 3D 图形同步到点云画布与参数栏内嵌图形页

    // ---- 统一 VisionPro 风格页签：设置 / 结果 / 终端 ----
    void setupUnifiedLayout();
    void refreshRegistrationResult();
    void refreshResultTable();
    void refreshTerminalPage();

    Ui::PointCloudToolWidget* ui{ nullptr };
    FrameToolBase*            m_tool{ nullptr };
    IToolEditorHost*          m_host{ nullptr };
    Kind                      m_kind{ Kind::Unknown };
    bool                      m_updating{ false };
    bool                      m_recordUserChosen{ false }; // 手动选过记录后，重建时保留其选择
    GraphicPropertyPage*      m_graphicPage{ nullptr };
    QWidget*                  m_graphicBox{ nullptr };

    // VisionPro 风格页签（所有 3D 工具共用）：设置（参数页 + 图形属性）/ 结果 / 终端
    QTabBar*        m_mainTabs{ nullptr };
    QStackedWidget* m_mainPages{ nullptr };
    QWidget*        m_settingsPage{ nullptr };
    QWidget*        m_resultPage{ nullptr };
    QWidget*        m_termPage{ nullptr };
    QTableWidget*   m_resultTable{ nullptr };   // 通用输出结果表（输出 / 类型 / 值）
    QLabel*         m_resultInfo{ nullptr };    // 输出摘要（点云点数、XYZ 范围、颜色）
    QTableWidget*   m_termTable{ nullptr };     // 终端表（终端 / 方向 / 类型 / 值）

    // 3D 模板匹配专用结果表（其它工具隐藏）
    QTableWidget*   m_regResultTable{ nullptr };
    QLabel*         m_regResultStatus{ nullptr };
    QCheckBox*      m_showResultCheck{ nullptr };
};
