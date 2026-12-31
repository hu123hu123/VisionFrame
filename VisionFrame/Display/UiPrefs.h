#pragma once

#include <QHash>
#include <QJsonObject>
#include <QRect>
#include <QString>

#include "VtkCloudView.h"

// =============================================================================
// 会话级界面偏好（批次 E，架构 §3.2）。
//
// 取代原来挂在 VtkCloudView 里的**进程级静态**显示偏好：现在偏好属于「当前工程会话」，
// 打开/新建工程时整体替换，所以工程 A 的偏好不会污染工程 B。
//
//   - cloudDefaults()：新画布/显示设置弹窗读写（VtkCloudView::displayPrefs() 经
//     宿主注入的 provider 转发到这里，见 VtkCloudView::setDisplayPrefsProvider）
//   - toolDialog()/setToolDialog()：工具参数对话框的尺寸/位置记忆（写进工程 ui.toolDialogs）
//   - toJson()/fromJson()：与工程 ui 字段的 pointCloudDefaults / toolDialogs 互转
//
// 生命周期：进程内单例，只由 VisionFrame（GUI 线程）读写；--headless 模式下没人读。
// =============================================================================
class UiPrefs
{
public:
    static UiPrefs& current();

    // 3D 显示默认偏好（VtkCloudView::displayPrefs() 的会话实例）
    VtkCloudView::DisplayPrefs& cloudDefaults() { return m_cloud; }
    const VtkCloudView::DisplayPrefs& cloudDefaults() const { return m_cloud; }

    // 工具对话框尺寸/位置记忆（key = 工具 typeId）
    QJsonObject toolDialog(const QString& typeId) const;
    void setToolDialog(const QString& typeId, const QRect& rect);
    void setToolDialogJson(const QString& typeId, const QJsonObject& obj);

    // 与工程 ui 字段互转：
    //   toJson()  → {"pointCloudDefaults":{...}, "toolDialogs":{...}}
    //   fromJson(ui) 读 ui.pointCloudDefaults（老工程回落 ui.pointCloud）+ ui.toolDialogs
    QJsonObject toJson() const;
    void fromJson(const QJsonObject& ui);

    // 恢复默认（新建工程）
    void reset();

private:
    UiPrefs();

    VtkCloudView::DisplayPrefs      m_cloud;
    QHash<QString, QJsonObject>     m_toolDialogs;
};
