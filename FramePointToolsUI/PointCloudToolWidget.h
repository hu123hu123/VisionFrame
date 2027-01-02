#pragma once

#include <QHash>
#include <QList>
#include <QPair>
#include <QWidget>
#include <string>

#include "ToolEditorFactory.h"
#include "ToolEditorHost.h"
#include "PointCloud.h"
#include "RecordStore.h" // IRecordListener（记录刷新/会话级当前记录同步）

class FrameToolBase;
class GraphicPropertyPage;
class PointCloudView;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTabBar;
class QTabWidget;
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
class PointCloudToolWidget : public QWidget, public IFrameToolEditor, public IRecordListener
{
    Q_OBJECT
public:
    explicit PointCloudToolWidget(FrameToolBase* tool = nullptr, QWidget* parent = nullptr);
    ~PointCloudToolWidget() override;

    QWidget* widget() override { return this; }
    void setHost(IToolEditorHost* host) override;
    void setReadOnly(bool readOnly) override;

    // IRecordListener（批次 D）：记录刷新 / 清库 / 会话级当前记录变化
    void recordUpdated(const std::string& path) override;
    void storeReset() override;
    void currentPathChanged(const std::string& path) override;
    // 终端集合被面板改过（增/删/显示隐藏/重命名），宿主关闭对话框后据此重建节点终端
    bool takePortsChanged() override
    {
        const bool v = m_portsChanged;
        m_portsChanged = false;
        return v;
    }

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
        Angle,
        RangeConvert, // PointCloudToRangeTool：点云转深度图
        DepthSource   // DepthImageSourceTool：深度图读取
    };

    static Kind kindOf(const std::string& toolName);

    void setupPages();
    void setupRanges();
    void loadFromTool();
    void applyFromWidgets();
    void bindSignals();
    void updateOutlierEnable();

    // ---- 动态参数页（按 VP 9.5 对齐后的 3D 工具参数在代码里构建表单）----
    // type：0=Double 1=Int 2=Bool 3=Combo 4=String
    struct FieldSpec
    {
        QString                 key;
        QString                 label;
        int                     type{ 0 };
        double                  lo{ 0.0 };
        double                  hi{ 1.0 };
        double                  def{ 0.0 };
        int                     decimals{ 4 };
        double                  step{ 0.001 };
        QString                 suffix;
        QList<QPair<QString, int>> items;
        QString                 tip;
        QString                 value; // type=4 的默认文本
    };
    static FieldSpec fsD(const char* key, const QString& label, double lo, double hi, double def,
                         int dec = 4, double step = 0.001, const QString& suffix = QString(),
                         const QString& tip = QString());
    static FieldSpec fsI(const char* key, const QString& label, int lo, int hi, int def, int step,
                         const QString& tip = QString());
    static FieldSpec fsB(const char* key, const QString& label, bool def, const QString& tip = QString());
    static FieldSpec fsC(const char* key, const QString& label, const QList<QPair<QString, int>>& items,
                         int def, const QString& tip = QString());
    static FieldSpec fsS(const char* key, const QString& label, const QString& def = QString(),
                         const QString& tip = QString());
    static QFormLayout* newForm();
    static QWidget* createFieldWidget(const FieldSpec& f, QWidget* parent);
    void    appendSpecs(QFormLayout* form, QWidget* parent, const QList<FieldSpec>& specs);
    QWidget* makeScrollPage(QWidget* inner);
    QWidget* makeFormPage(const QList<FieldSpec>& specs, const QString& hint);
    QWidget* makeGraphicTab(const QString& hint);
    QWidget* makeVpResultTab(bool withPoseOptions);

    void    buildDynamicPages();
    QWidget* buildPlaneFitPage();
    QWidget* buildHeightCalcPage();
    QWidget* buildVolumePage();
    QWidget* buildSectionPage();
    QWidget* buildRegistrationPage();
    QWidget* buildDepthSourcePage();
    double  dynD(const QString& key) const;
    int     dynI(const QString& key) const;
    bool    dynB(const QString& key) const;
    int     dynC(const QString& key) const;
    QString dynS(const QString& key) const;
    void    dynSetD(const QString& key, double v);
    void    dynSetI(const QString& key, int v);
    void    dynSetB(const QString& key, bool v);
    void    dynSetC(const QString& key, int v);
    void    dynSetS(const QString& key, const QString& v);
    void    updateDynEnable();
    QHash<QString, QWidget*> m_dyn;      // 字段 key -> 控件
    QHash<int, QWidget*>     m_dynPages; // Kind -> 参数页
    QLineEdit*               m_dynPathEdit{ nullptr }; // 3D PatMax：训练视觉数据路径输入
    QPushButton*             m_dynPathBrowse{ nullptr };

    // ---- VP 9.5 页签（平面估计 / 高度 / 体积 / 截面 / 3D PatMax）----
    QTabWidget*   m_vpTabs{ nullptr };
    QWidget*      m_vpGraphicTab{ nullptr };
    QTableWidget* m_vpResultTable{ nullptr };
    void          refreshVpResultTable();

    // 平面估计：采样点表
    QTableWidget* m_sampleTable{ nullptr };
    void          refreshSampleTable();
    void          addSamplePoint();
    void          deleteSamplePoint();

    // 截面：运算符表 + 算子参数
    QTableWidget* m_opTable{ nullptr };
    QComboBox*    m_opTypeCombo{ nullptr };
    QWidget*      m_opParamBox{ nullptr };
    QHash<QString, QWidget*>                 m_opDyn; // 算子字段 key -> 控件（key 以 op. 开头）
    QHash<QString, QPair<QWidget*, QWidget*>> m_opRows; // key -> (label, widget)
    int   selectedOperatorRow() const;
    void  refreshOperatorTable();
    void  reloadOperatorFields(int row);
    void  applyOperatorFields();
    void  onOperatorFieldChanged();
    void  updateOperatorRows();
    void  setOpRowVisible(const QString& key, bool on);
    void  addOperatorFromUi();
    void  removeOperatorFromUi();
    void  moveOperatorFromUi(int delta);

    // 3D PatMax：训练 / 原点
    QLabel* m_trainStatusLabel{ nullptr };
    void    trainFromUi();
    void    untrainFromUi();
    void    updateTrainStatus();
    void    resetOriginFromUi(bool alignToCloud);

    // 画布拖动 3D 图形后把几何参数回写到参数控件
    void    syncGeometryFieldsFromTool();

    // 结果页的 3D 预览（输出点云 + 结果图形）
    void    refreshResultPreview();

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
    void notifyPortsChanged();
    // 记录下拉当前项的记录路径（块.节点.终端）；无则空
    QString currentRecordPath() const;

    Ui::PointCloudToolWidget* ui{ nullptr };
    FrameToolBase*            m_tool{ nullptr };
    IToolEditorHost*          m_host{ nullptr };
    Kind                      m_kind{ Kind::Unknown };
    bool                      m_updating{ false };
    bool                      m_portsChanged{ false };      // 终端集合变过，宿主需要重建终端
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
    PointCloudView* m_resultCloud{ nullptr };   // 结果页 3D 预览（输出点云 / 结果图形）
    FPointCloudPtr  m_resultPreviewCloud;       // 预览当前已上传的点云（避免重复 setCloud）

    // 3D 模板匹配专用结果表（其它工具隐藏）
    QTableWidget*   m_regResultTable{ nullptr };
    QLabel*         m_regResultStatus{ nullptr };
    QCheckBox*      m_showResultCheck{ nullptr };
};
