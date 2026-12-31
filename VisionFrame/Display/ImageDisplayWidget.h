#pragma once

#include <QWidget>
#include <QVector>
#include <QSize>
#include <QRectF>
#include <QJsonObject>
#include <QMetaObject>
#include "FrameToolBase.h"
#include "RecordStore.h" // IRecordListener（记录更新回调）

class QTimer;
class TaskItem;

namespace Ui { class ImageDisplayWidget; }

// 图像显示面板：一个「块.工具.终端」记录下拉选择并渲染 cv::Mat / 点云。
// 下拉项形如「Block.图像滤波.OutputImage」（记录路径）；选择区可经顶部按钮隐藏，隐藏后图像区占满面板。
//
// 记录（批次 D）：下拉项与取值都以 RecordStore 为准（同 path 即同 FRecordPtr），
// 图上海没跑过的终端仍保留条目（便于先选后跑）；取不到记录时回落旧的节点输出缓存。
class ImageDisplayWidget : public QWidget, public IRecordListener
{
    Q_OBJECT
public:
    explicit ImageDisplayWidget(QWidget* parent = nullptr);
    ~ImageDisplayWidget() override;

    void setTasks(const QVector<TaskItem*>& tasks);
    void refreshTasks(const QVector<TaskItem*>& tasks, TaskItem* current = nullptr);
    void refreshCombos();
    TaskItem* currentTask() const;

    // 按记录路径选中（卡片绑定用）：成功返回 true
    bool setRecordPath(const QString& path);
    // 当前显示的记录路径（下拉项 data；无则空）
    QString recordPath() const;

    // ---- 卡片状态（批次 E：工程级布局）----
    // kind：""=自动按记录类型切 | "image" | "cloud"
    void setKind(const QString& kind);
    QString kind() const { return m_kind; }

    // 相机状态（点云卡）：{"position":[x,y,z],"target":[x,y,z],"up":[x,y,z],"viewAngle":f}
    QJsonObject cameraState() const;
    void restoreCamera(const QJsonObject& cam);

    // 本卡的点云显示偏好（colorMode/colorLow/colorHigh/displayMode/lodThreshold/pointSize/showResult3D）
    QJsonObject cloudState() const;
    void restoreCloudState(const QJsonObject& state);

    // IRecordListener：记录更新/清库时刷新下拉与画面
    void recordUpdated(const std::string& path) override;
    void storeReset() override;
    // 会话级当前记录变化（面板/其它显示改选）→ 高亮同一 path
    void currentPathChanged(const std::string& path) override;

    // ---- ROI 编辑联动（配合 FrameToolBase 的 getRoiRect/setRoiRect 契约）----
    // 把显示选择切到 nodeId 的指定输入终端来源（上游节点输出）。成功返回 true。
    bool showNodeInput(const QString& nodeId, const QString& inPin);
    // 进入 ROI 编辑：视图开启 ROI 拖拽并与工具双向同步 ROI 值。需已有图像。成功返回 true。
    bool enterRoiEdit(FrameToolBase* tool);
    // 退出 ROI 编辑并解除绑定。
    void exitRoiEdit();
    // 当前是否正编辑该工具。
    bool isRoiEditing(const FrameToolBase* tool) const;

private:
    void onRecordChanged();
    // 重建「块.工具.终端」记录下拉。preferTask 非空时选中该任务第一条记录，
    // 否则尽量保留当前选择（任务/节点/终端）。
    void rebuildRecordCombo(TaskItem* preferTask = nullptr);
    QString currentNodeId() const;
    QString currentPin() const;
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
    // 记录刷新去重：同 path + 同 FRecord::version 时不重绘（预览/多条记录场景下也不重复转换）
    QString   m_lastPath;
    uint64_t  m_lastVersion{ 0 };
    uint64_t  m_lastRevision{ 0 }; // RecordStore 结构修订号（变了才重建下拉）

    // 卡片种类（""=自动 | "image" | "cloud"）：工程恢复时先定好，没数据也能停在对应视图
    QString   m_kind;
    // 期望的记录路径：下拉里还没有这条（工程刚开、任务列表未同步）时先记住，重建下拉时补选
    QString   m_wantPath;
};