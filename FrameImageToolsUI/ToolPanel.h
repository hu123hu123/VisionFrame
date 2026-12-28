#pragma once

#include <QWidget>
#include <opencv2/core.hpp>

#include <map>
#include <string>

#include "ToolEditorFactory.h" // IFrameToolEditor
#include "ToolEditorHost.h"    // IToolEditorHost（v4）
#include "FrameToolBase.h"

class RoiImageViewWidget;
class ShapeViewWidget;

namespace Ui {
class ToolPanel;
}

// VisionMaster 风格的模块参数面板骨架。
//
// 统一版式（所有工具一致，左右分栏，显示窗口在右）：
//   ┌─────────────────────────────────────────┐
//   │ [▶ 执行] [显示结果]            状态文本  │  工具栏（通栏）
//   ├──────────────┬──────────────────────────┤
//   │ 参数 / 结果 / │ [记录 ▼ InputImage ...]  │  右侧顶部记录下拉：列出
//   │ 终端页签     │                          │  输入/输出各图像终端，
//   │ （窄栏）     │    图像区（结果叠加）      │  切换即可回看对应记录
//   └──────────────┴──────────────────────────┘
//
// 子类只需：构造参数页 -> setParamPage()；按需实现 drawOverlay() 与 refreshResultPage()。
// 「执行」走宿主注入的 IToolEditorHost：取上游节点的实时输入、用当前参数跑一次、回显结果。
class ToolPanel : public QWidget, public IFrameToolEditor
{
    Q_OBJECT
public:
    explicit ToolPanel(FrameToolBase* tool, QWidget* parent = nullptr);
    ~ToolPanel() override;

    QWidget* widget() override { return this; }
    void setHost(IToolEditorHost* host) override;

    // 终端集合变了（终端数量增减），宿主据此重建节点终端
    void setReadOnly(bool readOnly) override;

    bool takePortsChanged() override
    {
        const bool v = m_portsChanged;
        m_portsChanged = false;
        return v;
    }

protected:
    FrameToolBase*      tool() const { return m_tool; }
    IToolEditorHost*    host() const { return m_host; }
    RoiImageViewWidget* view() const;
    ShapeViewWidget*    shapeView() const;
    // 把工具的图形（可编辑 + 只读结果）同步到图形视图（区域/卡尺/标签始终显示并可拖动）
    void syncGraphics();
    void refreshGraphicsView();             // 图形数据变化后重绘（属性页编辑后调用）
    void setGraphicCreateMode(int mode);    // 视图新建方式：0=原点 1=中心 2=3 点

    // 装配参数/结果页（基类负责加 Tab；重复调用会替换）
    void setParamPage(QWidget* page);
    void setResultPage(QWidget* page);
    // VisionPro 式页签：重命名「参数」页（如 设置 / 训练参数），在「结果」之前追加工具自定义页（如 卡尺设置 / 训练区域与原点）
    void setParamTabName(const QString& title);
    void addToolPage(const QString& title, QWidget* page);

    void setRunEnabled(bool on);
    void setRunText(const QString& text);
    void enableRoiEdit(bool on);           // 图像区允许拖拽 ROI
    void setShowResultChecked(bool on);

    // 执行一次并回显。子类参数控件变化时可调用 requestRefresh()（有上游数据就自动重跑）。
    void run();
    void requestRefresh();

    // 子类钩子
    virtual void drawOverlay(cv::Mat& canvas) { (void)canvas; }  // 在显示副本上画结果
    virtual void onRunSucceeded() {}
    virtual void onRunFailed(const QString& why) { (void)why; }
    virtual void refreshResultPage() {}

    // 打开面板时是否自动执行一次（只有无副作用、且用户预期看到画面的工具才返回 true，
    // 例如图像源；保存类工具绝不能自动跑）。
    virtual bool autoRunOnAttach() const { return false; }

    // 显示优先用输入图而不是输出图（裁剪类工具：输出是裁后小图，看输入图+ROI 才有意义）。
    virtual bool preferInputImage() const { return false; }

    // 每次刷新图像区之后调用（子类可在此恢复 ROI 等图元）。
    virtual void onImageShown() {}

    // 点「执行」之前调用：子类可在此退出「训练预览」等临时显示状态。
    virtual void beforeRun() {}

    void    showStatus(const QString& text, bool error = false);
    cv::Mat currentImage() const { return m_baseImage; } // 最近一次显示的原图（未叠加）

    // 「终端」页：列出本工具全部输入/输出终端（就是节点上的终端）及其实时值。
    // 对应 VisionPro 双击工具后属性面板里的 Terminal 列表；输出终端可「钉住」到结果面板。
    void refreshTerminalPage();

    // 子类在改变终端数量后调用：告诉宿主「终端变了」
    void notifyPortsChanged() { m_portsChanged = true; refreshTerminalPage(); }

signals:
    // 视图里拖动/新建图形导致工具图形变化（子类可刷新自己的控件）
    void graphicsEdited();

private:
    // 重建「记录」下拉（输入/输出图像终端；保留/挑选默认记录）
    void refreshRecordCombo();
    void refreshDisplay();

    Ui::ToolPanel*      ui{ nullptr };
    FrameToolBase*      m_tool{ nullptr };
    IToolEditorHost*    m_host{ nullptr };
    QWidget*            m_paramPage{ nullptr };
    bool                m_portsChanged{ false }; // 终端数量变过，宿主需要重建终端
    bool                m_recordUserChosen{ false }; // 用户手动选过记录后，重建时保留其选择
    cv::Mat             m_baseImage;
};
