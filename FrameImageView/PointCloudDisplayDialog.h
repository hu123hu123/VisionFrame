#pragma once

#include <QDialog>
#include <QWidget>

#include "FrameImageViewExport.h"

class PointCloudCanvas;

namespace Ui {
class PointCloudDisplayDialog;
}

// 热力条：显示 Jet 色带，两端手柄可拖动，用来收窄/移动高度色带映射范围（提升颜色密集度）。
class FRAMEIMAGEVIEW_API ColorRampBar : public QWidget
{
    Q_OBJECT
public:
    explicit ColorRampBar(QWidget* parent = nullptr);

    void setRange(double low, double high);
    double low() const { return m_low; }
    double high() const { return m_high; }

    QSize sizeHint() const override { return QSize(260, 38); }
    QSize minimumSizeHint() const override { return QSize(140, 34); }

signals:
    void rangeChanged(double low, double high);

protected:
    void paintEvent(QPaintEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;

private:
    QRectF barRect() const;
    double xToValue(double x) const;
    double valueToX(double v) const;
    int    hitHandle(const QPoint& pos) const;

    double m_low{ 0.0 };
    double m_high{ 1.0 };
    int    m_drag{ -1 }; // 0=低端手柄，1=高端手柄
};

// 点云显示设置弹窗：显示（点大小 / 显示方式 / 面片-点切换）与颜色渲染（着色模式 + 热力条）。
class FRAMEIMAGEVIEW_API PointCloudDisplayDialog : public QDialog
{
    Q_OBJECT
public:
    explicit PointCloudDisplayDialog(QWidget* parent = nullptr);
    ~PointCloudDisplayDialog() override;

    void attach(PointCloudCanvas* canvas);
    void refreshFromCanvas();

private:
    void applyColorMode(int mode);
    void applyPointSize(int v);
    void applyDisplayMode(int mode);
    void applyLod(double v);
    void applyRange(double low, double high);
    void updateRangeLabels();

    Ui::PointCloudDisplayDialog* ui{ nullptr };
    PointCloudCanvas*            m_canvas{ nullptr };
    bool                         m_syncing{ false };
};
