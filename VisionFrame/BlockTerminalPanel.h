#pragma once

#include <QWidget>

class TaskItem;

namespace Ui {
class BlockTerminalPanel;
}

// 顶层块的终端面板：显示这个块对外的输入/输出终端及其实时值。
//
// 与参数对话框里的「终端」页不同：
//   - 那里的终端属于**单个工具**（节点上的引脚）
//   - 这里的是**顶层块**的对外接口（图里没被上游喂的输入 / 没被下游消费的输出）
// 顶层块和嵌套块用同一套推导规则，区别只在顶层块独占线程、可并行。
class BlockTerminalPanel : public QWidget
{
    Q_OBJECT
public:
    explicit BlockTerminalPanel(QWidget* parent = nullptr);
    ~BlockTerminalPanel() override;

    void setBlock(TaskItem* block);
    void refresh();

private:
    Ui::BlockTerminalPanel* ui{ nullptr };
    TaskItem*               m_block{ nullptr };
};
