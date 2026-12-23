#pragma once

#include <QWidget>
#include <QVector>
#include <QSize>
#include <QRectF>
#include <QMetaObject>
#include "FrameToolBase.h"

class QTimer;
class TaskItem;

namespace Ui { class ImageDisplayWidget; }

// 图像显示面板：任务 -> 工具 -> 图片输出 三级下拉选择并渲染 cv::Mat。
// 选择区（三下拉）可经顶部按钮隐藏，隐藏后图像区占满面板。
class ImageDisplayWidget : public QWidget
{
    Q_OBJECT
public:
    explicit ImageDisplayWidget(QWidget* parent = nullptr);
    ~ImageDisplayWidget() override;

    void setTasks(const QVector<TaskItem*>& tasks);
    void refreshTasks(const QVector<TaskItem*>& tasks, TaskItem* current = nullptr);
    void refreshCombos();
    TaskItem* currentTask() const;

    // ---- ROI 编辑联动（配合 FrameToolBase 的 getRoiRect/setRoiRect 契约）----
    // 把显示选择切到 nodeId 的指定输入终端来源（上游节点输出）。成功返回 true。
    bool showNodeInput(const QString& nodeId, const QString& inPin);
    // 进入 ROI 编辑：视图开启 ROI 拖拽并与工具双向同步 ROI 值。需已有图像。成功返回 true。
    bool enterRoiEdit(FrameToolBase* tool);
    // 退出 ROI 编辑并解除绑定。
    void exitRoiEdit();
    // 当前是否正编辑该工具。
    bool isRoiEditing(const FrameToolBase* tool) const;

private slots:
    void onTaskChanged(int idx);
    void onToolChanged(int idx);

private:
    void rebuildToolCombo();
    // 重建输出终端下拉；preferPin 非空时优先选中该终端，否则沿用当前选择。
    void rebuildOutputCombo(const QString& preferPin = QString());
    void reloadPixmap();
    void syncRoiToTool();
    // 把 ROI 拉回图像范围内（越界时整体平移/收缩，保证返回值为图内合法矩形）；
    // 图像矩形无效或入参无效时返回空矩形。
    QRectF clampRoiToImage(const QRectF& roi) const;
    // 刷新顶部 ROI 编辑提示（含实时像素坐标），未编辑时隐藏。
    void updateRoiHint();

    Ui::ImageDisplayWidget* ui{ nullptr };
    QTimer* m_timer{ nullptr };
    QVector<TaskItem*> m_tasks;
    FrameToolBase* m_roiTool{ nullptr };            // ROI 编辑绑定的工具（非拥有）
    QMetaObject::Connection m_roiChangedConn;        // roiChanged -> 工具 的连接
    QSize     m_lastImageSize;                       // 上一帧图像尺寸（用于尺寸变化时重裁 ROI）
    // 刷新去重：仅当任务/节点/输出终端变化或帧计数推进时才做图像转换与重绘
    // （否则 33ms 定时器每 tick 深拷贝整图，任务跑过一次后 UI 即持续卡顿）
    TaskItem* m_lastTask{ nullptr };
    QString   m_lastNodeId;
    QString   m_lastOutName;
    int       m_lastFrame{ -1 };
};