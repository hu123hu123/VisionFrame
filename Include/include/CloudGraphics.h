#pragma once

#include "FrameImageViewExport.h"

#include <QVector>
#include <QVector3D>

// =============================================================================
// 3D 图形叠加层（VisionPro「图形」概念的 3D 版本）
//
// 点云画布在点云之上额外绘制这些图元（不受深度测试遮挡，始终可见）：
//   - Marker ：三维点标记（拟合中心 / 特征点），可单独指定颜色与像素大小
//   - Segment：三维线段（轴线 / 法向 / 坐标轴），指定端点颜色
// 用法：面板执行完工具后由输出值构造 CloudGraphics，setGraphics() 交给 PointCloudView。
// =============================================================================
struct FRAMEIMAGEVIEW_API CloudGraphics
{
    struct Marker
    {
        QVector3D pos;
        QVector3D color{ 1.0f, 0.80f, 0.25f }; // 琥珀色（与图标瞳点同系）
        float     size{ 9.0f };                // 像素大小（0 = 用视图点大小）
    };
    struct Segment
    {
        QVector3D a;
        QVector3D b;
        QVector3D color{ 0.35f, 0.88f, 1.0f };
    };

    QVector<Marker>  markers;
    QVector<Segment> segments;

    bool isEmpty() const { return markers.isEmpty() && segments.isEmpty(); }
    void clear()
    {
        markers.clear();
        segments.clear();
    }
};
