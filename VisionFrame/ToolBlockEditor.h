#pragma once

#include <QDialog>

class NodeEditorScene;
class TaskGraph;

namespace Ui {
class ToolBlockEditorDialog;
}

// ToolBlock 容器编辑器：在一个独立窗口里编辑子图。
// 关闭时把改动写回 GraphNodeData::subGraph，由调用方刷新外层节点。
class ToolBlockEditorDialog : public QDialog
{
    Q_OBJECT
public:
    ToolBlockEditorDialog(TaskGraph* subGraph, const QString& blockTitle, QWidget* parent = nullptr);
    ~ToolBlockEditorDialog() override;

    bool changed() const { return m_changed; }

protected:
    void showEvent(QShowEvent* e) override;

private:
    void fitToContent(); // 居中并缩放到合适比例

private:
    void showAddMenu(const QPoint& globalPos);
    void addNode(const QString& typeId);

    Ui::ToolBlockEditorDialog* ui{ nullptr };
    NodeEditorScene* m_scene{ nullptr };
    TaskGraph*       m_graph{ nullptr };
    bool             m_changed{ false };
    bool             m_fitted{ false };
};
