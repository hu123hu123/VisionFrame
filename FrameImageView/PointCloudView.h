#pragma once

#include <QWidget>

#include "FrameImageViewExport.h"
#include "CloudGraphics.h"
#include "PointCloud.h"

class PointCloudCanvas;

namespace Ui {
class PointCloudView;
}

// 3D 点云显示面板：顶部工具条（着色模式 / 点大小 / 重置视角 / 点数摘要）+ 点云画布。
// 布局在 PointCloudView.ui（Qt Designer），画布 PointCloudCanvas 自绘 OpenGL。
class FRAMEIMAGEVIEW_API PointCloudView : public QWidget
{
    Q_OBJECT
public:
    explicit PointCloudView(QWidget* parent = nullptr);
    ~PointCloudView() override;

    void setCloud(FPointCloudPtr cloud);
    void clear();
    FPointCloudPtr cloud() const;

    // 3D 图形叠加层转发
    void setGraphics(const CloudGraphics& g);
    // 着色模式：0=高度色带 1=单色 2=原始颜色
    void setColorMode(int mode);
    int  colorMode() const;

private:
    void updateStats();

    Ui::PointCloudView* ui{ nullptr };
};
