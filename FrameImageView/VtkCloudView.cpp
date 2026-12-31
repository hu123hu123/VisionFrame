#include "VtkCloudView.h"

#include "PointCloudMesher.h"

#include <QApplication>
#include <QMouseEvent>
#include <QVBoxLayout>

#include <array>
#include <utility>

#include <QVTKOpenGLNativeWidget.h>

#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkCellArray.h>
#include <vtkFloatArray.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkGlyph3D.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkLookupTable.h>
#include <vtkNew.h>
#include <vtkPoints.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkRenderer.h>
#include <vtkSmartPointer.h>
#include <vtkSphereSource.h>
#include <vtkUnsignedCharArray.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace {

// 与旧 PointCloudCanvas / 显示设置弹窗一致的 Jet 高度色带
void jetColor(double t, double& r, double& g, double& b)
{
    t = std::clamp(t, 0.0, 1.0);
    r = g = b = 0.0;
    if (t < 0.25) { b = 1.0; g = t / 0.25; }
    else if (t < 0.5) { b = 1.0 - (t - 0.25) / 0.25; g = 1.0; }
    else if (t < 0.75) { g = 1.0; r = (t - 0.5) / 0.25; }
    else { g = 1.0 - (t - 0.75) / 0.25; r = 1.0; }
}

} // namespace

// =============================================================================
// PIMPL：VTK 对象与渲染状态
// =============================================================================
struct VtkCloudView::Impl
{
    QVTKOpenGLNativeWidget* widget{ nullptr };
    vtkSmartPointer<vtkGenericOpenGLRenderWindow> renderWindow;
    vtkSmartPointer<vtkRenderer> renderer;

    vtkSmartPointer<vtkActor> cloudActor;
    vtkSmartPointer<vtkActor> surfaceActor;
    vtkSmartPointer<vtkActor> graphicsActor;
    vtkSmartPointer<vtkActor> shapesActor;
    vtkSmartPointer<vtkLookupTable> lut;

    bool surfaceValid{ false };
    float surfaceRadius{ 1.0f };
    bool cameraInitialized{ false };
    float lastRadius{ 1.0f };
    QVector3D lastCenter{ 0, 0, 0 };
    bool hasBound{ false };
};

VtkCloudView::DisplayPrefs& VtkCloudView::displayPrefs()
{
    static DisplayPrefs prefs;
    return prefs;
}

void VtkCloudView::applyDisplayPrefs(const DisplayPrefs& prefs)
{
    displayPrefs() = prefs;
    for (QWidget* w : QApplication::allWidgets())
    {
        if (auto* v = qobject_cast<VtkCloudView*>(w))
        {
            if (!v->m_cloud)
            {
                v->m_colorMode = prefs.colorMode;
                v->m_pointSize = prefs.pointSize;
                v->m_displayMode = prefs.displayMode;
                v->m_lodThreshold = prefs.lodThreshold;
                v->m_colorLow = prefs.colorLow;
                v->m_colorHigh = prefs.colorHigh;
                v->m_showResult3D = prefs.showResult3D;
            }
        }
    }
}

VtkCloudView::VtkCloudView(QWidget* parent)
    : QWidget(parent)
    , m_impl(new Impl)
{
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    m_impl->widget = new QVTKOpenGLNativeWidget(this);
    lay->addWidget(m_impl->widget);

    const DisplayPrefs& p = displayPrefs();
    m_colorMode = p.colorMode;
    m_pointSize = p.pointSize;
    m_displayMode = p.displayMode;
    m_lodThreshold = p.lodThreshold;
    m_colorLow = p.colorLow;
    m_colorHigh = p.colorHigh;
    m_showResult3D = p.showResult3D;

    m_impl->renderWindow = vtkSmartPointer<vtkGenericOpenGLRenderWindow>::New();
    m_impl->widget->setRenderWindow(m_impl->renderWindow);
    m_impl->renderer = vtkSmartPointer<vtkRenderer>::New();
    m_impl->renderer->SetBackground(0.10, 0.11, 0.13);
    m_impl->renderer->GradientBackgroundOn();
    m_impl->renderer->SetBackground2(0.18, 0.20, 0.24);
    m_impl->renderWindow->AddRenderer(m_impl->renderer);

    vtkSmartPointer<vtkInteractorStyleTrackballCamera> style =
        vtkSmartPointer<vtkInteractorStyleTrackballCamera>::New();
    style->SetDefaultRenderer(m_impl->renderer);
    m_impl->renderWindow->GetInteractor()->SetInteractorStyle(style);

    m_impl->cloudActor = vtkSmartPointer<vtkActor>::New();
    m_impl->surfaceActor = vtkSmartPointer<vtkActor>::New();
    m_impl->graphicsActor = vtkSmartPointer<vtkActor>::New();
    m_impl->shapesActor = vtkSmartPointer<vtkActor>::New();
    m_impl->renderer->AddActor(m_impl->cloudActor);
    m_impl->renderer->AddActor(m_impl->surfaceActor);
    m_impl->renderer->AddActor(m_impl->graphicsActor);
    m_impl->renderer->AddActor(m_impl->shapesActor);
    m_impl->cloudActor->VisibilityOff();
    m_impl->surfaceActor->VisibilityOff();
    m_impl->graphicsActor->VisibilityOff();
    m_impl->shapesActor->VisibilityOff();

    m_impl->lut = vtkSmartPointer<vtkLookupTable>::New();
    m_impl->lut->SetNumberOfTableValues(256);
    m_impl->lut->Build();
    for (int i = 0; i < 256; ++i)
    {
        double r, g, b;
        jetColor(i / 255.0, r, g, b);
        m_impl->lut->SetTableValue(i, r, g, b, 1.0);
    }
}

VtkCloudView::~VtkCloudView() = default;

void VtkCloudView::setCloud(FPointCloudPtr cloud)
{
    m_cloud = std::move(cloud);
    m_impl->surfaceValid = false;
    m_impl->surfaceRadius = 1.0f;

    if (!m_cloud || m_cloud->empty())
    {
        m_impl->cloudActor->VisibilityOff();
        m_impl->surfaceActor->VisibilityOff();
        m_impl->hasBound = false;
        m_impl->renderWindow->Render();
        return;
    }

    const size_t n = m_cloud->size();
    m_zMin = std::numeric_limits<double>::max();
    m_zMax = -std::numeric_limits<double>::max();
    double xmin = m_zMin, xmax = m_zMax, ymin = m_zMin, ymax = m_zMax;

    vtkNew<vtkPoints> pts;
    pts->SetDataTypeToFloat();
    pts->SetNumberOfPoints(static_cast<vtkIdType>(n));
    vtkNew<vtkFloatArray> height;
    height->SetName("Height");
    height->SetNumberOfTuples(static_cast<vtkIdType>(n));
    for (size_t i = 0; i < n; ++i)
    {
        const float x = m_cloud->x(i), y = m_cloud->y(i), z = m_cloud->z(i);
        pts->SetPoint(static_cast<vtkIdType>(i), x, y, z);
        height->SetValue(static_cast<vtkIdType>(i), z);
        xmin = std::min<double>(xmin, x); xmax = std::max<double>(xmax, x);
        ymin = std::min<double>(ymin, y); ymax = std::max<double>(ymax, y);
        m_zMin = std::min<double>(m_zMin, z); m_zMax = std::max<double>(m_zMax, z);
    }

    vtkNew<vtkCellArray> verts;
    verts->AllocateExact(static_cast<vtkIdType>(n), static_cast<vtkIdType>(n));
    for (size_t i = 0; i < n; ++i)
    {
        const vtkIdType id = static_cast<vtkIdType>(i);
        verts->InsertNextCell(1, &id);
    }

    vtkNew<vtkPolyData> poly;
    poly->SetPoints(pts);
    poly->SetVerts(verts);

    const bool useSource = (m_colorMode == SourceColor && m_cloud->hasRgb());
    if (useSource)
    {
        vtkNew<vtkUnsignedCharArray> colors;
        colors->SetName("Colors");
        colors->SetNumberOfComponents(3);
        colors->SetNumberOfTuples(static_cast<vtkIdType>(n));
        for (size_t i = 0; i < n; ++i)
            colors->SetTypedTuple(static_cast<vtkIdType>(i), &m_cloud->rgb[i * 3]);
        poly->GetPointData()->SetScalars(colors);
    }
    else
    {
        poly->GetPointData()->SetScalars(height);
    }

    vtkNew<vtkPolyDataMapper> mapper;
    mapper->SetInputData(poly);
    mapper->SetScalarModeToUsePointData();
    if (useSource)
    {
        mapper->ScalarVisibilityOn();
        mapper->SetColorModeToDirectScalars();
    }
    else if (m_colorMode == HeightColor)
    {
        mapper->ScalarVisibilityOn();
        mapper->SetColorModeToMapScalars();
        mapper->SetLookupTable(m_impl->lut);
        const double zr = std::max(1e-9, m_zMax - m_zMin);
        mapper->SetScalarRange(m_zMin + zr * m_colorLow, m_zMin + zr * m_colorHigh);
        mapper->SetUseLookupTableScalarRange(true);
    }
    else
    {
        mapper->ScalarVisibilityOff();
    }
    m_impl->cloudActor->SetMapper(mapper);
    m_impl->cloudActor->GetProperty()->SetPointSize(static_cast<float>(std::max(1, m_pointSize)));
    m_impl->cloudActor->GetProperty()->SetColor(0.62, 0.86, 0.98);
    m_impl->cloudActor->GetProperty()->RenderPointsAsSpheresOff();

    // 包围范围/相机
    const float cx = static_cast<float>(0.5 * (xmin + xmax));
    const float cy = static_cast<float>(0.5 * (ymin + ymax));
    const float cz = static_cast<float>(0.5 * (m_zMin + m_zMax));
    const float dx = static_cast<float>(xmax - xmin);
    const float dy = static_cast<float>(ymax - ymin);
    const float dz = static_cast<float>(m_zMax - m_zMin);
    const float radius = std::max({ std::sqrt(dx * dx + dy * dy + dz * dz) * 0.5f, 1e-4f });
    m_impl->lastCenter = QVector3D(cx, cy, cz);
    m_impl->lastRadius = radius;
    m_impl->hasBound = true;
    m_impl->cameraInitialized = false;

    // 表面网格（按聚类分尺度 PCL 三角化；失败则回退点显示）
    bool wantSurface = (m_displayMode != PointsOnly);
    if (wantSurface)
    {
        vf::TriMeshData mesh;
        std::vector<unsigned char> rgb;
        const std::vector<unsigned char>* rgbPtr = nullptr;
        if (m_cloud->hasRgb())
        {
            rgb = m_cloud->rgb;
            rgbPtr = &rgb;
        }
        if (vf::triangulatePointCloud(m_cloud->xyz, mesh, rgbPtr) &&
            !mesh.vertices.empty() && !mesh.indices.empty())
        {
            vtkNew<vtkPoints> mpts;
            mpts->SetDataTypeToFloat();
            const size_t vn = mesh.vertices.size() / 3;
            mpts->SetNumberOfPoints(static_cast<vtkIdType>(vn));
            vtkNew<vtkFloatArray> mz;
            mz->SetName("Height");
            mz->SetNumberOfTuples(static_cast<vtkIdType>(vn));
            for (size_t i = 0; i < vn; ++i)
            {
                const float x = mesh.vertices[i * 3 + 0];
                const float y = mesh.vertices[i * 3 + 1];
                const float z = mesh.vertices[i * 3 + 2];
                mpts->SetPoint(static_cast<vtkIdType>(i), x, y, z);
                mz->SetValue(static_cast<vtkIdType>(i), z);
            }
            vtkNew<vtkCellArray> tris;
            const size_t tn = mesh.indices.size() / 3;
            tris->AllocateExact(static_cast<vtkIdType>(tn), static_cast<vtkIdType>(tn * 3));
            for (size_t i = 0; i < tn; ++i)
            {
                const vtkIdType ids[3] = {
                    static_cast<vtkIdType>(mesh.indices[i * 3 + 0]),
                    static_cast<vtkIdType>(mesh.indices[i * 3 + 1]),
                    static_cast<vtkIdType>(mesh.indices[i * 3 + 2]) };
                tris->InsertNextCell(3, ids);
            }
            vtkNew<vtkPolyData> mpoly;
            mpoly->SetPoints(mpts);
            mpoly->SetPolys(tris);

            vtkNew<vtkPolyDataMapper> mmapper;
            mmapper->SetInputData(mpoly);
            if (m_colorMode == HeightColor)
            {
                mpoly->GetPointData()->SetScalars(mz);
                mmapper->SetScalarModeToUsePointData();
                mmapper->SetLookupTable(m_impl->lut);
                const double zr = std::max(1e-9, m_zMax - m_zMin);
                mmapper->SetScalarRange(m_zMin + zr * m_colorLow, m_zMin + zr * m_colorHigh);
                mmapper->SetUseLookupTableScalarRange(true);
            }
            else if (m_colorMode == SourceColor && !mesh.colors.empty() && mesh.colors.size() == vn * 3)
            {
                vtkNew<vtkUnsignedCharArray> mcols;
                mcols->SetNumberOfComponents(3);
                mcols->SetNumberOfTuples(static_cast<vtkIdType>(vn));
                for (size_t i = 0; i < vn; ++i)
                    mcols->SetTypedTuple(static_cast<vtkIdType>(i), &mesh.colors[i * 3]);
                mpoly->GetPointData()->SetScalars(mcols);
                mmapper->SetScalarModeToUsePointData();
                mmapper->SetColorModeToDirectScalars();
                mmapper->ScalarVisibilityOn();
            }
            else
            {
                mmapper->ScalarVisibilityOff();
            }
            m_impl->surfaceActor->SetMapper(mmapper);
            m_impl->surfaceActor->GetProperty()->SetLighting(m_colorMode != SourceColor || mesh.colors.empty());
            m_impl->surfaceActor->GetProperty()->SetColor(0.62, 0.86, 0.98);
            m_impl->surfaceActor->GetProperty()->SetSpecular(0.15);
            m_impl->surfaceActor->GetProperty()->SetSpecularPower(20.0);
            m_impl->surfaceValid = true;
        }
    }

    // 显示方式：目前仅点 / 仅面片 / 自动（有网格即显示面片，LOD 细化后续）
    // 先定可见性再 ResetCamera：否则不可见 actor 不参与 bounds，相机对不准点云。
    const bool showSurface = m_impl->surfaceValid && m_displayMode != PointsOnly;
    m_impl->cloudActor->SetVisibility(m_displayMode == PointsOnly || !m_impl->surfaceValid ? 1 : 0);
    m_impl->surfaceActor->SetVisibility(showSurface ? 1 : 0);

    m_impl->renderer->GetActiveCamera()->SetViewUp(0, 0, 1);
    m_impl->renderer->ResetCamera();
    m_impl->renderer->ResetCameraClippingRange();
    m_impl->renderWindow->Render();
}

void VtkCloudView::setColorMode(int mode)
{
    m_colorMode = mode;
    if (m_cloud)
        setCloud(m_cloud);
}

void VtkCloudView::setColorRange(double low, double high)
{
    m_colorLow = std::clamp(low, 0.0, 1.0);
    m_colorHigh = std::clamp(high, 0.0, 1.0);
    if (m_colorLow > m_colorHigh)
        std::swap(m_colorLow, m_colorHigh);
    if (m_cloud && m_colorMode == HeightColor)
        setCloud(m_cloud);
}

void VtkCloudView::setDisplayMode(int mode)
{
    m_displayMode = mode;
    if (!m_cloud)
        return;
    const bool showSurface = m_impl->surfaceValid && m_displayMode != PointsOnly;
    m_impl->cloudActor->SetVisibility(m_displayMode == PointsOnly || !m_impl->surfaceValid ? 1 : 0);
    m_impl->surfaceActor->SetVisibility(showSurface ? 1 : 0);
    m_impl->renderWindow->Render();
}

void VtkCloudView::setLodThreshold(float ratio)
{
    m_lodThreshold = ratio;
}

void VtkCloudView::setPointSize(int px)
{
    m_pointSize = std::max(1, px);
    m_impl->cloudActor->GetProperty()->SetPointSize(static_cast<float>(m_pointSize));
    m_impl->renderWindow->Render();
}

void VtkCloudView::setGraphics(const CloudGraphics& g)
{
    m_graphics = g;
    std::vector<float> xyz;
    std::vector<unsigned char> rgb;
    vtkNew<vtkCellArray> lines;
    vtkNew<vtkCellArray> verts;
    for (const auto& s : m_graphics.segments)
    {
        const vtkIdType a = static_cast<vtkIdType>(xyz.size() / 3);
        xyz.push_back(s.a.x()); xyz.push_back(s.a.y()); xyz.push_back(s.a.z());
        xyz.push_back(s.b.x()); xyz.push_back(s.b.y()); xyz.push_back(s.b.z());
        const vtkIdType b = a + 1;
        lines->InsertNextCell(2, std::array<vtkIdType, 2>{ a, b }.data());
        auto toC = [](float v) { return static_cast<unsigned char>(std::clamp(v, 0.0f, 1.0f) * 255.0f); };
        rgb.push_back(toC(s.color.x())); rgb.push_back(toC(s.color.y())); rgb.push_back(toC(s.color.z()));
        rgb.push_back(toC(s.color.x())); rgb.push_back(toC(s.color.y())); rgb.push_back(toC(s.color.z()));
    }
    for (const auto& m : m_graphics.markers)
    {
        const vtkIdType id = static_cast<vtkIdType>(xyz.size() / 3);
        xyz.push_back(m.pos.x()); xyz.push_back(m.pos.y()); xyz.push_back(m.pos.z());
        verts->InsertNextCell(1, &id);
        auto toC = [](float v) { return static_cast<unsigned char>(std::clamp(v, 0.0f, 1.0f) * 255.0f); };
        rgb.push_back(toC(m.color.x())); rgb.push_back(toC(m.color.y())); rgb.push_back(toC(m.color.z()));
    }
    if (xyz.empty())
    {
        m_impl->graphicsActor->VisibilityOff();
        m_impl->renderWindow->Render();
        return;
    }
    vtkNew<vtkPoints> pts;
    pts->SetDataTypeToFloat();
    for (size_t i = 0; i < xyz.size() / 3; ++i)
        pts->InsertNextPoint(xyz[i * 3], xyz[i * 3 + 1], xyz[i * 3 + 2]);
    vtkNew<vtkUnsignedCharArray> colors;
    colors->SetNumberOfComponents(3);
    colors->SetNumberOfTuples(static_cast<vtkIdType>(xyz.size() / 3));
    for (size_t i = 0; i < xyz.size() / 3; ++i)
        colors->SetTypedTuple(static_cast<vtkIdType>(i), &rgb[i * 3]);
    vtkNew<vtkPolyData> poly;
    poly->SetPoints(pts);
    if (lines->GetNumberOfCells() > 0)
        poly->SetLines(lines);
    if (verts->GetNumberOfCells() > 0)
        poly->SetVerts(verts);
    poly->GetPointData()->SetScalars(colors);
    vtkNew<vtkPolyDataMapper> mapper;
    mapper->SetInputData(poly);
    mapper->SetColorModeToDirectScalars();
    mapper->ScalarVisibilityOn();
    m_impl->graphicsActor->SetMapper(mapper);
    m_impl->graphicsActor->GetProperty()->SetPointSize(6.0f);
    m_impl->graphicsActor->GetProperty()->SetLineWidth(2.0f);
    m_impl->graphicsActor->VisibilityOn();
    m_impl->renderWindow->Render();
}

void VtkCloudView::resetView()
{
    if (!m_impl->renderer)
        return;
    m_impl->renderer->GetActiveCamera()->SetPosition(1, -1, 1);
    m_impl->renderer->GetActiveCamera()->SetFocalPoint(0, 0, 0);
    m_impl->renderer->GetActiveCamera()->SetViewUp(0, 0, 1);
    m_impl->renderer->ResetCamera();
    m_impl->renderer->ResetCameraClippingRange();
    m_impl->renderWindow->Render();
}

void VtkCloudView::setViewAxis(int axis)
{
    if (!m_impl->hasBound)
        return;
    const QVector3D c = m_impl->lastCenter;
    const double d = std::max(1e-3, static_cast<double>(m_impl->lastRadius) * 3.0);
    auto* cam = m_impl->renderer->GetActiveCamera();
    if (axis == 0)      { cam->SetPosition(c.x() + d, c.y(), c.z()); cam->SetViewUp(0, 0, 1); }
    else if (axis == 1) { cam->SetPosition(c.x(), c.y() + d, c.z()); cam->SetViewUp(0, 0, 1); }
    else                { cam->SetPosition(c.x(), c.y(), c.z() + d); cam->SetViewUp(0, 1, 0); }
    cam->SetFocalPoint(c.x(), c.y(), c.z());
    m_impl->renderer->ResetCameraClippingRange();
    m_impl->renderWindow->Render();
}

void VtkCloudView::setShapes3D(const std::vector<Frame3DGraphicBase*>& editable,
                               const std::vector<Frame3DGraphicBase*>& results)
{
    // 第一版：只画可编辑/只读图形的线框（Box/Rect/Segment/Polyline/Marker 的 handles）；
    // 拾取、手柄拖拽、旋转轴、标签等后续阶段补齐。
    (void)editable;
    (void)results;
}

void VtkCloudView::setShowResult3D(bool on)
{
    m_showResult3D = on;
}

void VtkCloudView::select3DShape(int index)
{
    m_sel3D = index;
    emit shape3DSelected(index);
}

void VtkCloudView::refreshShapes3D()
{
    // 图形由 setShapes3D 重建；首版无缓存，后续接入
}

bool VtkCloudView::saveImage(const QString& path)
{
    return m_impl->widget->grab().save(path);
}

VtkCloudView::CameraState VtkCloudView::cameraState() const
{
    CameraState s;
    auto* cam = m_impl->renderer->GetActiveCamera();
    if (cam)
    {
        cam->GetPosition(s.pos);
        cam->GetFocalPoint(s.focal);
        cam->GetViewUp(s.up);
        s.viewAngle = cam->GetViewAngle();
    }
    return s;
}

void VtkCloudView::setCameraState(const CameraState& s)
{
    auto* cam = m_impl->renderer->GetActiveCamera();
    if (!cam)
        return;
    cam->SetPosition(s.pos);
    cam->SetFocalPoint(s.focal);
    cam->SetViewUp(s.up);
    cam->SetViewAngle(s.viewAngle);
    m_impl->renderer->ResetCameraClippingRange();
    m_impl->renderWindow->Render();
}

void VtkCloudView::mousePressEvent(QMouseEvent* e)
{
    if (e->button() == Qt::RightButton)
    {
        m_rightPressPos = e->pos();
        m_rightMoved = false;
    }
    QWidget::mousePressEvent(e);
}

void VtkCloudView::mouseReleaseEvent(QMouseEvent* e)
{
    if (e->button() == Qt::RightButton && !m_rightMoved)
        emit displaySettingsRequested(mapToGlobal(e->pos()));
    QWidget::mouseReleaseEvent(e);
}

void VtkCloudView::resizeEvent(QResizeEvent* e)
{
    QWidget::resizeEvent(e);
}
