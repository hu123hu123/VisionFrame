#pragma once

#include <QDialog>
#include <QString>

#include <vector>

#include "ToolEditorHost.h" // PortInfo

namespace Ui {
class TerminalPicker;
}

// 终端树：列出工具**注册的全部终端**，已经在节点上显示的置灰不可选。
//
// 层级：
//   FormatTool                     ← 根节点 = 工具类名
//       V0        Double  输入     ← 已显示（灰）
//       V2        Double  输入     ← 未显示，可选中添加
//       Text      String  输出     ← 已显示（灰）
//
// 只负责「从工具注册的终端里挑显示哪些」，不支持凭空追加数据终端——
// 终端是工具的对外契约，数量由工具自己的 GetTerminals() 决定。
class TerminalPicker : public QDialog
{
    Q_OBJECT
public:
    // toolClassName：工具类名，作为根节点显示
    // all：工具注册的全部终端，removed==true 表示当前没显示、可添加
    explicit TerminalPicker(QWidget* parent, const QString& toolClassName,
                            const std::vector<PortInfo>& all);
    ~TerminalPicker() override;

    // 选中的终端名；取消或没选中返回空
    QString pickedName() const { return m_picked; }

    static QString pick(QWidget* parent, const QString& toolClassName,
                        const std::vector<PortInfo>& all);

private:
    void acceptCurrent();

    Ui::TerminalPicker* ui{ nullptr };
    QString             m_toolClassName;
    QString      m_picked;
};
