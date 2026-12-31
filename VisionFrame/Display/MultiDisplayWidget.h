#pragma once

#include <QJsonObject>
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
    // 任务被销毁前先清掉缓存的 TaskItem*（新建/打开工程会 delete 旧任务，
    // 否则新加的显示卡会拿悬空指针去建下拉，直接崩）
    void clearTaskCache();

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
    // 新建一个显示卡（recordPath/kind 可空 = 默认不绑定、自动按记录类型切视图）
    void addDisplay(const QString& recordPath = QString(), const QString& kind = QString());
    // 删除第 idx 个显示卡（至少保留一个）
    void removeDisplayAt(int index);
    // 清空全部显示卡（restore() 内部用；清空后不自动补默认卡）
    void clearDisplays();
    void removeAllBut(int keepCount); // 保留前 N 个，多余删除

    // 当前活动卡（最近点击的那张；工程保存/恢复用）
    int  activeIndex() const { return m_active; }
    void setActiveIndex(int index);

    // ---- 工程级布局序列化（批次 E）----
    // {"columns":n,"active":i,"cards":[{"recordPath","kind","camera":{...},"cloud":{...}}]}
    QJsonObject serialize() const;
    // 清空后按 JSON 逐卡重建；空对象 = 1 窗 1 列（老工程回落）
    void restore(const QJsonObject& displays);

protected:
    // 点击某张卡片 → 记为当前活动卡
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void removeDisplay(QWidget* card);
    void updateTitles();

    void relayout(); // 按当前列数重排到网格

    Ui::MultiDisplayWidget*      ui{ nullptr };
    int                          m_cols{ 1 };
    int                          m_active{ 0 };
    QVector<ImageDisplayWidget*> m_displays;
    QVector<QWidget*>            m_cards;
    // 最近一次同步过来的块列表：新加的显示窗口要靠它把「块」下拉框填上，
    // 否则只能等下一次切换块才有人调 refreshTasks。
    QVector<TaskItem*>           m_tasks;
    TaskItem*                    m_current{ nullptr };
};
