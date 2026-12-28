#pragma once

#include <QWidget>

#include "FrameImageViewExport.h"
#include "CloudGraphics.h"
#include "Frame3DGraphic.h"
#include "PointCloud.h"

#include <vector>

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

    // 3D 图形（v7）：可编辑图形 + 只读结果图形；左下角坐标轴由画布固定绘制
    void setShapes3D(const std::vector<Frame3DGraphicBase*>& editable,
                     const std::vector<Frame3DGraphicBase*>& results);
    void setEdit3DEnabled(bool on);
    PointCloudCanvas* canvas() const;

private:
    void updateStats();

    Ui::PointCloudView* ui{ nullptr };
};
