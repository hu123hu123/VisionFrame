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
    enum DisplayMode
    {
        AutoLOD = 0,    // 远景显示面片，放大到细节后切回点
        FacesOnly = 1,  // 仅面片
        PointsOnly = 2  // 仅点
    };

    explicit PointCloudCanvas(QWidget* parent = nullptr);
    ~PointCloudCanvas() override;

    void setCloud(FPointCloudPtr cloud);
    FPointCloudPtr cloud() const { return m_cloud; }

    void setColorMode(int mode);
    int  colorMode() const { return m_colorMode; }
    // 高度色带映射区间（归一化 0..1，收窄区间 = 提高颜色密集度）
    void setColorRange(double low, double high);
    void resetColorRange() { setColorRange(0.0, 1.0); }
    double colorLow() const { return m_colorLow; }
    double colorHigh() const { return m_colorHigh; }
    // 数据实际 Z 范围（供设置面板显示）
    void zRange(double& zmin, double& zmax) const { zmin = m_zMin; zmax = m_zMax; }

    // ---- 显示偏好（进程级一份）：工程界面设置 ----
    // 颜色模式/色带范围/显示方式/点大小/LOD 阈值/显示结果开关由显示设置弹窗与工具面板写入，
    // 新画布自动沿用；工程保存/加载时整体写入 .vfproj 的 ui.pointCloud 字段。
    struct DisplayPrefs
    {
        int    colorMode{ 2 };      // 0=高度色带 1=单色 2=原始颜色（无原始色时回退高度色带）
        double colorLow{ 0.0 };
        double colorHigh{ 1.0 };
        int    displayMode{ 0 };    // 0=自动 1=仅面片 2=仅点
        float  lodThreshold{ 1.2f };
        int    pointSize{ 2 };
        bool   showResult3D{ true };
    };
    static DisplayPrefs& displayPrefs();
    // 更新全局显示偏好并应用到当前所有已存在画布（加载工程界面设置时调用）
    static void applyDisplayPrefs(const DisplayPrefs& prefs);

    // 点云显示方式：自动面片/点 LOD、仅面片、仅点
    void setDisplayMode(int mode);
    int  displayMode() const { return m_displayMode; }
    // 自动 LOD 切换距离（相对场景半径的倍数，默认 1.2）
    void setLodThreshold(float ratio);
    float lodThreshold() const { return m_lodThreshold; }

    // 3D 图形叠加（拟合中心 / 轴线等），空对象表示不画
    void setGraphics(const CloudGraphics& g);
    const CloudGraphics& graphics() const { return m_graphics; }

    void setPointSize(int px);
    int  pointSize() const { return m_pointSize; }

    void resetView();
    // 垂直于指定坐标轴显示：0=沿 X 轴观察（YZ 平面），1=沿 Y 轴，2=沿 Z 轴俯视
    void setViewAxis(int axis);

    // ---- 3D 图形（v7）：工具图形 + 只读结果图形，屏幕叠加渲染、屏幕空间拾取 ----
    void setShapes3D(const std::vector<Frame3DGraphicBase*>& editable,
                     const std::vector<Frame3DGraphicBase*>& results);
    void setEdit3DEnabled(bool on) { m_edit3D = on; }
    bool edit3DEnabled() const { return m_edit3D; }
    // 是否叠加显示只读结果图形（工具面板「显示结果」开关）
    void setShowResult3D(bool on);
    bool showResult3D() const { return m_showResult3D; }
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
    void displaySettingsRequested(const QPoint& globalPos); // 右键单击（未拖动）请求打开显示设置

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
    void updateVertexColors();
    void buildSurfaceMesh();
    void buildSurfaceMeshPCL();
    void rebuildFaceData();
    void uploadIfNeeded();
    void uploadFaceIfNeeded();
    void fitCameraForBounds();
    void computeCamera(QMatrix4x4& view, QMatrix4x4& proj) const;
    bool projectWith(const QMatrix4x4& mvp, const QVector3D& p, QPointF& screen, float* depth = nullptr) const;
    void paint3DOverlay(QPainter& p, const QMatrix4x4& proj, const QMatrix4x4& view);
    void paintAxisGizmo(QPainter& p, const QMatrix4x4& view);
    void collectSegments(const Frame3DGraphicBase* g, std::vector<std::pair<QVector3D, QVector3D>>& segs) const;
    // 收集由面构成的 3D 图形的三角形面片（每 3 个点一个三角形，世界坐标），用于半透明面渲染
    void collectFaceTris(const Frame3DGraphicBase* g, std::vector<QVector3D>& tris) const;
    int  hitHandle3D(const QPointF& pos, int& shapeIndex) const;
    int  hitBody3D(const QPointF& pos) const;
    // 选中 3D 图形的旋转轴手柄（屏幕坐标：中心 + 三个轴端点，轴方向为世界空间单位向量）
    bool rotationGizmoScreen(const Frame3DGraphicBase* g, QPointF& center,
                             QPointF tips[3], QVector3D axesWorld[3]) const;
    int  hitRotationAxis3D(const QPointF& pos, int& axisIdx) const;

    FPointCloudPtr m_cloud;
    QVector<float> m_vertices; // x y z r g b 每点 6 个 float
    int            m_pointCount{ 0 };
    bool           m_glReady{ false };
    bool           m_uploadPending{ false };

    QOpenGLShaderProgram     m_program;
    QOpenGLShaderProgram     m_surfaceProgram; // 表面网格专用：逐片元 Blinn-Phong 光照
    QOpenGLBuffer            m_vbo{ QOpenGLBuffer::VertexBuffer };
    QOpenGLVertexArrayObject m_vao;
    QOpenGLBuffer            m_overlayVbo{ QOpenGLBuffer::VertexBuffer }; // 线段/标记叠加层
    QOpenGLVertexArrayObject m_overlayVao;
    // 点云面片（表面网格）：三角面片 VBO，远景替代点绘制
    struct SurfaceVert
    {
        QVector3D pos;
        QVector3D normal{ 0.0f, 0.0f, 1.0f };          // 平滑后的表面法向（逐片元光照用）
        float     r{ 0.62f }, g{ 0.86f }, b{ 0.98f }; // 底色（原始色；高度色在重建缓冲时计算）
    };
    std::vector<SurfaceVert>  m_surfaceVerts;
    QVector<float>            m_faceData; // x y z r g b 每顶点 6 个 float
    QOpenGLBuffer             m_faceVbo{ QOpenGLBuffer::VertexBuffer };
    QOpenGLVertexArrayObject  m_faceVao;
    int                       m_faceVertexCount{ 0 };
    bool                      m_faceDirty{ false };
    CloudGraphics            m_graphics;

    int      m_colorMode{ SourceColor };
    int      m_pointSize{ 2 };
    int      m_displayMode{ AutoLOD };
    float    m_lodThreshold{ 1.2f };
    double   m_zMin{ 0.0 }, m_zMax{ 0.0 };
    double   m_colorLow{ 0.0 }, m_colorHigh{ 1.0 };

    // 相机（Z 朝上）
    QVector3D m_target{ 0, 0, 0 };
    float     m_yaw{ 45.0f };
    float     m_pitch{ 30.0f };
    float     m_distance{ 1.0f };
    float     m_radius{ 0.5f };
    bool      m_hasCamera{ false };

    QPoint  m_lastMousePos;
    QPoint  m_rightPressPos;
    bool    m_rightMoved{ false };
    bool    m_orbiting{ false };
    bool    m_panning{ false };

    // 3D 图形与交互状态
    std::vector<Frame3DGraphicBase*> m_shapes3D;   // 可编辑（非拥有）
    std::vector<Frame3DGraphicBase*> m_results3D;  // 只读（非拥有）
    bool m_edit3D{ true };
    bool m_showResult3D{ true };
    int  m_sel3D{ -1 };
    int  m_dragHandle3D{ -1 };
    int  m_dragShape3D{ -1 };
    int  m_dragRotAxis{ -1 };      // 正在拖拽的旋转轴（0/1/2，-1=无）
    double m_lastRotAngle{ 0.0 };  // 上一帧鼠标相对旋转中心的屏幕角度
    QPointF m_rotCenterScreen;     // 旋转中心屏幕坐标
    QVector3D m_dragPlanePoint;
    QVector3D m_dragLastHit;
};
