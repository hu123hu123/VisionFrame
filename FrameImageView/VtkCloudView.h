#pragma once

#include <memory>

#include <QColor>
#include <QMatrix4x4>
#include <QPoint>
#include <QSize>
#include <QString>
#include <QVector3D>
#include <QWidget>

#include "CloudGraphics.h"
#include "Frame3DGraphic.h"
#include "FrameImageViewExport.h"
#include "PointCloud.h"

#include <vector>

// =============================================================================
// VtkCloudView —— 基于 VTK 的 3D 点云画布（阶段 3/4 新后端）
//
// 点云点/面片渲染（自动 LOD 按相机距离在面片与点间切换）、高度/单色/原始色着色、
// 点大小、轨迹球旋转/平移/缩放、复位视图/轴向视图、左下角 XYZ 坐标轴指示、
// CloudGraphics 与 3D 图形（线框/手柄/Marker）渲染、左键拾取与拖拽（手柄/图形体/旋转轴）、
// 相机状态读写、截图；VTK 头文件全部藏在 .cpp（PIMPL）。
// =============================================================================
class FRAMEIMAGEVIEW_API VtkCloudView : public QWidget
{
    Q_OBJECT
public:
    enum ColorMode
    {
        HeightColor = 0,
        SingleColor = 1,
        SourceColor = 2
    };
    enum DisplayMode
    {
        AutoLOD = 0,
        FacesOnly = 1,
        PointsOnly = 2
    };

    struct DisplayPrefs
    {
        int    colorMode{ 2 };
        double colorLow{ 0.0 };
        double colorHigh{ 1.0 };
        int    displayMode{ 0 };
        float  lodThreshold{ 1.2f };
        int    pointSize{ 2 };
        bool   showResult3D{ true };
    };
    static DisplayPrefs& displayPrefs();
    static void applyDisplayPrefs(const DisplayPrefs& prefs);

    // 会话级偏好提供者（架构 D5）：宿主（VisionFrame）在启动时注入「当前工程会话」的偏好对象，
    // displayPrefs() 就转发给它；未注入（如 --headless、单测、插件独立运行）时回落到
    // 本 DLL 内的进程级默认值。FrameImageView 因此不需要知道 VisionFrame 的存在。
    using DisplayPrefsProvider = DisplayPrefs* (*)();
    static void setDisplayPrefsProvider(DisplayPrefsProvider provider);

    explicit VtkCloudView(QWidget* parent = nullptr);
    ~VtkCloudView() override;

    void setCloud(FPointCloudPtr cloud);
    FPointCloudPtr cloud() const { return m_cloud; }

    void setColorMode(int mode);
    int  colorMode() const { return m_colorMode; }
    void setColorRange(double low, double high);
    void resetColorRange() { setColorRange(0.0, 1.0); }
    double colorLow() const { return m_colorLow; }
    double colorHigh() const { return m_colorHigh; }
    void zRange(double& zmin, double& zmax) const { zmin = m_zMin; zmax = m_zMax; }

    void setDisplayMode(int mode);
    int  displayMode() const { return m_displayMode; }
    void setLodThreshold(float ratio);
    float lodThreshold() const { return m_lodThreshold; }

    void setGraphics(const CloudGraphics& g);
    const CloudGraphics& graphics() const { return m_graphics; }

    void setPointSize(int px);
    int  pointSize() const { return m_pointSize; }

    void resetView();
    void setViewAxis(int axis);

    void setShapes3D(const std::vector<Frame3DGraphicBase*>& editable,
                     const std::vector<Frame3DGraphicBase*>& results);
    void setEdit3DEnabled(bool on);
    bool edit3DEnabled() const { return m_edit3D; }
    void setShowResult3D(bool on);
    bool showResult3D() const { return m_showResult3D; }
    int  selected3DShape() const { return m_sel3D; }
    void select3DShape(int index);
    void refreshShapes3D();

    // 截图（PNG 等由 Qt 决定）；返回是否成功
    bool saveImage(const QString& path);

    // 相机状态（工程保存/恢复用，后续阶段 4 接入）
    struct CameraState
    {
        double pos[3]{ 0, 0, 0 };
        double focal[3]{ 0, 0, 0 };
        double up[3]{ 0, 0, 1 };
        double viewAngle{ 30.0 };
    };
    CameraState cameraState() const;
    void setCameraState(const CameraState& s);

    QSize sizeHint() const override { return QSize(320, 240); }

signals:
    void shape3DSelected(int index);
    void shape3DEdited(int index);
    // 右键单击（未拖动）在 globalPos 处请求上下文菜单，菜单内容由宿主装配
    void contextMenuRequested(const QPoint& globalPos);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resizeEvent(QResizeEvent* e) override;

private:
    void rebuildCloud(FPointCloudPtr cloud, bool resetCamera);
    void updatePresentation();
    void rebuildShapes3D();

    struct Impl;
    std::unique_ptr<Impl> m_impl;

    FPointCloudPtr m_cloud;
    CloudGraphics  m_graphics;
    std::vector<Frame3DGraphicBase*> m_shapes3D;  // 可编辑（非拥有）
    std::vector<Frame3DGraphicBase*> m_results3D; // 只读（非拥有）
    int      m_colorMode{ SourceColor };
    int      m_pointSize{ 2 };
    int      m_displayMode{ AutoLOD };
    float    m_lodThreshold{ 1.2f };
    double   m_zMin{ 0.0 }, m_zMax{ 0.0 };
    double   m_colorLow{ 0.0 }, m_colorHigh{ 1.0 };
    bool     m_edit3D{ true };
    bool     m_showResult3D{ true };
    int      m_sel3D{ -1 };
    QPoint   m_rightPressPos;
    bool     m_rightMoved{ false };
};
