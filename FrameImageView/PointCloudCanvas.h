#pragma once

#include <QOpenGLBuffer>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QOpenGLWidget>
#include <QPoint>
#include <QVector>
#include <QVector3D>

#include "FrameImageViewExport.h"
#include "CloudGraphics.h"
#include "Frame3DGraphic.h"
#include "PointCloud.h"

#include <vector>

// 点云画布（Z 轴朝上的轨道相机）：左键拖动旋转、右键拖动平移、滚轮缩放、双击复位。
// 纯自绘画布（无 .ui）：显示控制条与说明在容器 PointCloudView 里。
class FRAMEIMAGEVIEW_API PointCloudCanvas : public QOpenGLWidget, protected QOpenGLFunctions
{
    Q_OBJECT
public:
    enum ColorMode
    {
        HeightColor = 0, // 按高度色带着色
        SingleColor = 1, // 单色
        SourceColor = 2  // 原始颜色（点云带 rgb 时有效，否则回退单色）
    };

    explicit PointCloudCanvas(QWidget* parent = nullptr);
    ~PointCloudCanvas() override;

    void setCloud(FPointCloudPtr cloud);
    FPointCloudPtr cloud() const { return m_cloud; }

    void setColorMode(int mode);
    int  colorMode() const { return m_colorMode; }

    // 3D 图形叠加（拟合中心 / 轴线等），空对象表示不画
    void setGraphics(const CloudGraphics& g);
    const CloudGraphics& graphics() const { return m_graphics; }

    void setPointSize(int px);
    int  pointSize() const { return m_pointSize; }

    void resetView();

    // ---- 3D 图形（v7）：工具图形 + 只读结果图形，屏幕叠加渲染、屏幕空间拾取 ----
    void setShapes3D(const std::vector<Frame3DGraphicBase*>& editable,
                     const std::vector<Frame3DGraphicBase*>& results);
    void setEdit3DEnabled(bool on) { m_edit3D = on; }
    bool edit3DEnabled() const { return m_edit3D; }
    int  selected3DShape() const { return m_sel3D; }
    void select3DShape(int index);
    void refreshShapes3D();

    // 相机辅助（供面板做「盒内点」预览等）
    QMatrix4x4 viewProjection() const;
    bool projectPoint(const QVector3D& p, QPointF& screen) const;
    bool unprojectToPlane(const QPointF& screen, const QVector3D& planePoint,
                          const QVector3D& planeNormal, QVector3D& out) const;

    QSize sizeHint() const override { return QSize(320, 240); }

signals:
    void shape3DSelected(int index); // -1 = 无
    void shape3DEdited(int index);   // 可编辑图形被拖动（几何已改写）

protected:
    void initializeGL() override;
    void paintGL() override;
    void resizeGL(int w, int h) override;

    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;

private:
    void rebuildVertices();
    void uploadIfNeeded();
    void fitCameraForBounds();
    void computeCamera(QMatrix4x4& view, QMatrix4x4& proj) const;
    bool projectWith(const QMatrix4x4& mvp, const QVector3D& p, QPointF& screen, float* depth = nullptr) const;
    void paint3DOverlay(QPainter& p, const QMatrix4x4& proj, const QMatrix4x4& view);
    void paintAxisGizmo(QPainter& p, const QMatrix4x4& view);
    void collectSegments(const Frame3DGraphicBase* g, std::vector<std::pair<QVector3D, QVector3D>>& segs) const;
    int  hitHandle3D(const QPointF& pos, int& shapeIndex) const;
    int  hitBody3D(const QPointF& pos) const;

    FPointCloudPtr m_cloud;
    QVector<float> m_vertices; // x y z r g b 每点 6 个 float
    int            m_pointCount{ 0 };
    bool           m_glReady{ false };
    bool           m_uploadPending{ false };

    QOpenGLShaderProgram     m_program;
    QOpenGLBuffer            m_vbo{ QOpenGLBuffer::VertexBuffer };
    QOpenGLVertexArrayObject m_vao;
    QOpenGLBuffer            m_overlayVbo{ QOpenGLBuffer::VertexBuffer }; // 线段/标记叠加层
    QOpenGLVertexArrayObject m_overlayVao;
    CloudGraphics            m_graphics;

    int      m_colorMode{ HeightColor };
    int      m_pointSize{ 2 };

    // 相机（Z 朝上）
    QVector3D m_target{ 0, 0, 0 };
    float     m_yaw{ 45.0f };
    float     m_pitch{ 30.0f };
    float     m_distance{ 1.0f };
    float     m_radius{ 0.5f };
    bool      m_hasCamera{ false };

    QPoint  m_lastMousePos;
    bool    m_orbiting{ false };
    bool    m_panning{ false };

    // 3D 图形与交互状态
    std::vector<Frame3DGraphicBase*> m_shapes3D;   // 可编辑（非拥有）
    std::vector<Frame3DGraphicBase*> m_results3D;  // 只读（非拥有）
    bool m_edit3D{ true };
    int  m_sel3D{ -1 };
    int  m_dragHandle3D{ -1 };
    int  m_dragShape3D{ -1 };
    QVector3D m_dragPlanePoint;
    QVector3D m_dragLastHit;
};
