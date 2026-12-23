#pragma once

#include <QVector>
#include <QWidget>

class FrameToolBase;
class ImageDisplayWidget;
class TaskItem;

namespace Ui {
class MultiDisplayWidget;
}

// 多显示窗口容器：右侧「图像显示」dock 里垂直堆叠 N 个独立的显示窗口。
//
// 每个窗口保留原来那套「块 → 节点 → 输出终端」三级选择，互不影响；
// 窗口可以增删（至少保留一个）。ROI 编辑等整体操作统一交给第一个窗口。
class MultiDisplayWidget : public QWidget
{
    Q_OBJECT
public:
    explicit MultiDisplayWidget(QWidget* parent = nullptr);
    ~MultiDisplayWidget() override;

    void refreshTasks(const QVector<TaskItem*>& tasks, TaskItem* current = nullptr);
    void refreshCombos();

    // ---- 以下转发给主显示窗口（第一个），保持原调用方的语义不变 ----
    bool showNodeInput(const QString& nodeId, const QString& inPin);
    bool enterRoiEdit(FrameToolBase* tool);
    void exitRoiEdit();
    bool isRoiEditing(const FrameToolBase* tool) const;

    int displayCount() const { return m_displays.size(); }
    ImageDisplayWidget* primaryDisplay() const;

    // 排列与增删都由宿主菜单驱动（显示区里不再放工具条）
    void setColumns(int cols);
    int  columns() const { return m_cols; }
    void addDisplay();
    void removeAllBut(int keepCount); // 保留前 N 个，多余删除

private:
    void removeDisplay(QWidget* card);
    void updateTitles();

    void relayout(); // 按当前列数重排到网格

    Ui::MultiDisplayWidget*      ui{ nullptr };
    int                          m_cols{ 1 };
    QVector<ImageDisplayWidget*> m_displays;
    QVector<QWidget*>            m_cards;
    // 最近一次同步过来的块列表：新加的显示窗口要靠它把「块」下拉框填上，
    // 否则只能等下一次切换块才有人调 refreshTasks。
    QVector<TaskItem*>           m_tasks;
    TaskItem*                    m_current{ nullptr };
};
