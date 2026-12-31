#include "VtkCloudView.h"

#include "PointCloudMesher.h"

#include <QApplication>
#include <QMouseEvent>
#include <QVBoxLayout>

#include <array>
#include <utility>

#include <QVTKOpenGLNativeWidget.h>

#include <vtkActor.h>
#include <vtkAxesActor.h>
#include <vtkCallbackCommand.h>
#include <vtkCamera.h>
#include <vtkCellArray.h>
#include <vtkFloatArray.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkGlyph3D.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkLookupTable.h>
#include <vtkNew.h>
#include <vtkOrientationMarkerWidget.h>
#include <vtkOutputWindow.h>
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
#include <cstdio>
#include <limits>
#include <vector>

namespace {

// VTK 在 Windows 默认装 vtkWin32OutputWindow：每条 vtkWarningMacro 都往独立窗口里刷，
// 用户手测时看到的就是满屏重复告警的弹窗。换成只写 stderr 的实现（不弹窗、不弹 QMessageBox）。
class StderrOutputWindow : public vtkOutputWindow
{
public:
    static StderrOutputWindow* New() { return new StderrOutputWindow(); }
    vtkTypeMacro(StderrOutputWindow, vtkOutputWindow);

    void DisplayText(const char* t) override { toStderr(t); }
    void DisplayErrorText(const char* t) override { toStderr(t); }
    void DisplayWarningText(const char* t) override { toStderr(t); }
    void DisplayGenericWarningText(const char* t) override { toStderr(t); }
    void DisplayDebugText(const char*) override {}

private:
    static void toStderr(const char* t)
    {
        if (t)
            std::fprintf(stderr, "%s", t);
    }
};

void installOutputWindow()
{
    // 函数内静态：多视图共用、只装一次（C++11 起初始化线程安全）。
    // SetInstance 内部会 Register，局部引用释放后仍由 VTK 单例持有，无须另外保活。
    static const bool done = [] {
        vtkSmartPointer<StderrOutputWindow> ow = vtkSmartPointer<StderrOutputWindow>::New();
        vtkOutputWindow::SetInstance(ow);
        return true;
    }();
    Q_UNUSED(done);
}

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

// 与旧画布一致的图形配色：选中=琥珀黄；指定色；只读=蓝；可编辑=浅蓝
QColor shapeColorOf(const Frame3DGraphicBase* g, bool editable)
{
    if (g->selected && editable)
        return QColor(0xff, 0xd2, 0x4d);
    if (g->color != 0)
        return QColor::fromRgba(static_cast<QRgb>(g->color));
    if (!editable || g->readOnly)
        return QColor(0x4d, 0xd2, 0xff);
    return QColor(0x7d, 0xe0, 0xff);
}

// 将 Frame3DGraphic 转成线框线段（与 PointCloudCanvas::collectSegments 同规则）
void collectShapeSegments(const Frame3DGraphicBase* g, float sceneRadius,
                          std::vector<std::pair<QVector3D, QVector3D>>& segs)
{
    if (!g)
        return;
    const std::string tn = g->typeName();
    const double PI = 3.14159265358979323846;
    if (tn == "Segment")
    {
        segs.emplace_back(QVector3D(static_cast<float>(g->getNumber("x1")), static_cast<float>(g->getNumber("y1")), static_cast<float>(g->getNumber("z1"))),
                          QVector3D(static_cast<float>(g->getNumber("x2")), static_cast<float>(g->getNumber("y2")), static_cast<float>(g->getNumber("z2"))));
    }
    else if (tn == "Polyline")
    {
        const auto pts = g->getDoubles("points");
        for (size_t i = 0; i + 5 < pts.size(); i += 3)
            segs.emplace_back(QVector3D(static_cast<float>(pts[i]), static_cast<float>(pts[i + 1]), static_cast<float>(pts[i + 2])),
                              QVector3D(static_cast<float>(pts[i + 3]), static_cast<float>(pts[i + 4]), static_cast<float>(pts[i + 5])));
    }
    else if (tn == "Box")
    {
        const auto* box = dynamic_cast<const Frame3DGraphicBox*>(g);
        if (!box)
            return;
        const auto c = box->corners();
        auto P = [&c](int i) { return QVector3D(static_cast<float>(c[i * 3]), static_cast<float>(c[i * 3 + 1]), static_cast<float>(c[i * 3 + 2])); };
        for (int i = 0; i < 8; ++i)
            for (int b = 0; b < 3; ++b)
            {
                const int j = i ^ (1 << b);
                if (j > i)
                    segs.emplace_back(P(i), P(j));
            }
    }
    else if (tn == "Rect")
    {
        const auto* rect = dynamic_cast<const Frame3DGraphicRect*>(g);
        const auto c = rect ? rect->corners() : std::vector<double>();
        if (c.size() < 12)
            return;
        auto P = [&c](int i) { return QVector3D(static_cast<float>(c[i * 3]), static_cast<float>(c[i * 3 + 1]), static_cast<float>(c[i * 3 + 2])); };
        for (int i = 0; i < 4; ++i)
            segs.emplace_back(P(i), P((i + 1) % 4));
    }
    else if (tn == "LineCaliper3D")
    {
        const auto* cal = dynamic_cast<const Frame3DGraphicLineCaliper*>(g);
        if (!cal)
            return;
        const auto c = cal->corners();
        auto P = [&c](int i) { return QVector3D(static_cast<float>(c[i * 3]), static_cast<float>(c[i * 3 + 1]), static_cast<float>(c[i * 3 + 2])); };
        segs.emplace_back(P(0), P(1));
        segs.emplace_back(P(1), P(2));
        segs.emplace_back(P(2), P(3));
        segs.emplace_back(P(3), P(0));
        const auto teeth = cal->teethSegments();
        for (size_t i = 0; i + 5 < teeth.size(); i += 6)
            segs.emplace_back(QVector3D(static_cast<float>(teeth[i]), static_cast<float>(teeth[i + 1]), static_cast<float>(teeth[i + 2])),
                              QVector3D(static_cast<float>(teeth[i + 3]), static_cast<float>(teeth[i + 4]), static_cast<float>(teeth[i + 5])));
    }
    else if (tn == "Plane")
    {
        QVector3D n(static_cast<float>(g->getNumber("nx")), static_cast<float>(g->getNumber("ny")), static_cast<float>(g->getNumber("nz")));
        if (n.lengthSquared() < 1e-12f)
            n = QVector3D(0, 0, 1);
        n.normalize();
        const QVector3D c = n * static_cast<float>(g->getNumber("d"));
        QVector3D u = QVector3D::crossProduct(n, std::fabs(n.z()) < 0.9f ? QVector3D(0, 0, 1) : QVector3D(0, 1, 0));
        u.normalize();
        const QVector3D v = QVector3D::crossProduct(n, u).normalized();
        const float s = std::max(0.02f, sceneRadius * 0.25f);
        const QVector3D p0 = c - u * s - v * s, p1 = c + u * s - v * s;
        const QVector3D p2 = c + u * s + v * s, p3 = c - u * s + v * s;
        segs.emplace_back(p0, p1);
        segs.emplace_back(p1, p2);
        segs.emplace_back(p2, p3);
        segs.emplace_back(p3, p0);
    }
    else if (tn == "Sphere")
    {
        const QVector3D c(static_cast<float>(g->getNumber("centerX")), static_cast<float>(g->getNumber("centerY")), static_cast<float>(g->getNumber("centerZ")));
        const float r = static_cast<float>(g->getNumber("radius"));
        for (int plane = 0; plane < 3; ++plane)
        {
            const int n = 24;
            for (int i = 0; i < n; ++i)
            {
                auto pt = [&](double a) {
                    const double ca = std::cos(a) * r, sa = std::sin(a) * r;
                    if (plane == 0) return c + QVector3D(static_cast<float>(ca), static_cast<float>(sa), 0);
                    if (plane == 1) return c + QVector3D(static_cast<float>(ca), 0, static_cast<float>(sa));
                    return c + QVector3D(0, static_cast<float>(ca), static_cast<float>(sa));
                };
                segs.emplace_back(pt(2.0 * PI * i / n), pt(2.0 * PI * (i + 1) / n));
            }
        }
    }
    else if (tn == "Cylinder")
    {
        const QVector3D center(static_cast<float>(g->getNumber("centerX")), static_cast<float>(g->getNumber("centerY")), static_cast<float>(g->getNumber("centerZ")));
        QVector3D dir(static_cast<float>(g->getNumber("dx")), static_cast<float>(g->getNumber("dy")), static_cast<float>(g->getNumber("dz")));
        if (dir.lengthSquared() < 1e-12f)
            dir = QVector3D(0, 0, 1);
        dir.normalize();
        const float r = static_cast<float>(g->getNumber("radius"));
        const float hl = static_cast<float>(g->getNumber("halfLength"));
        QVector3D u = QVector3D::crossProduct(dir, std::fabs(dir.z()) < 0.9f ? QVector3D(0, 0, 1) : QVector3D(0, 1, 0));
        u.normalize();
        const QVector3D v = QVector3D::crossProduct(dir, u).normalized();
        const QVector3D c0 = center - dir * hl, c1 = center + dir * hl;
        const int n = 20;
        for (int i = 0; i < n; ++i)
        {
            const float a0 = static_cast<float>(2.0 * PI * i / n);
            const float a1 = static_cast<float>(2.0 * PI * (i + 1) / n);
            auto ring = [&](const QVector3D& c, float a) {
                return c + u * (std::cos(a) * r) + v * (std::sin(a) * r);
            };
            segs.emplace_back(ring(c0, a0), ring(c0, a1));
            segs.emplace_back(ring(c1, a0), ring(c1, a1));
        }
        for (int i = 0; i < 4; ++i)
        {
            const float a = static_cast<float>(2.0 * PI * i / 4);
            segs.emplace_back(c0 + u * (std::cos(a) * r) + v * (std::sin(a) * r),
                              c1 + u * (std::cos(a) * r) + v * (std::sin(a) * r));
        }
    }
}

} // namespace

// =============================================================================
// PIMPL：VTK 对象与渲染状态
// =============================================================================
struct VtkCloudView::Impl
{
    VtkCloudView* owner{ nullptr };
    QVTKOpenGLNativeWidget* widget{ nullptr };
    vtkSmartPointer<vtkGenericOpenGLRenderWindow> renderWindow;
    vtkSmartPointer<vtkRenderer> renderer;
    vtkSmartPointer<vtkCallbackCommand> lodObserver;
    vtkSmartPointer<vtkOrientationMarkerWidget> axesWidget;

    vtkSmartPointer<vtkActor> cloudActor;
    vtkSmartPointer<vtkActor> surfaceActor;
    vtkSmartPointer<vtkActor> graphicsActor;
    vtkSmartPointer<vtkActor> shapesActor;
    vtkSmartPointer<vtkActor> shapesPointActor;
    vtkSmartPointer<vtkLookupTable> lut;

    bool surfaceValid{ false };
    float surfaceRadius{ 1.0f };
    bool cameraInitialized{ false };
    float lastRadius{ 1.0f };
    QVector3D lastCenter{ 0, 0, 0 };
    bool hasBound{ false };

    // 3D 图形交互状态
    int     dragKind{ 0 };      // 0=无 1=手柄 2=图形体 3=旋转轴
    int     dragShape{ -1 };
    int     dragHandle{ -1 };
    int     dragAxis{ -1 };
    QVector3D dragPlanePoint;
    QVector3D dragLastHit;
    QPointF   rotCenterScreen;
    double    lastRotAngle{ 0.0 };

    // 渲染前按相机距离更新 LOD 可见性/透明度（自动模式：远看面片，放大显示点）
    static void onRenderStart(vtkObject*, unsigned long, void* clientData, void*)
    {
        auto* impl = static_cast<Impl*>(clientData);
        if (impl && impl->owner)
            impl->owner->updatePresentation();
    }
};

void VtkCloudView::updatePresentation()
{
    if (!m_cloud || m_cloud->empty())
        return;
    const bool hasSurface = m_impl->surfaceValid;
    float surfaceOpacity = 0.0f;
    float cloudOpacity = 1.0f;

    if (m_displayMode == FacesOnly && hasSurface)
    {
        surfaceOpacity = 1.0f;
        cloudOpacity = 0.0f;
    }
    else if (m_displayMode == PointsOnly || !hasSurface)
    {
        surfaceOpacity = 0.0f;
        cloudOpacity = 1.0f;
    }
    else
    {
        double p[3], f[3];
        auto* cam = m_impl->renderer->GetActiveCamera();
        cam->GetPosition(p);
        cam->GetFocalPoint(f);
        const double dist = std::sqrt((p[0] - f[0]) * (p[0] - f[0]) +
                                      (p[1] - f[1]) * (p[1] - f[1]) +
                                      (p[2] - f[2]) * (p[2] - f[2]));
        const float ratio = static_cast<float>(dist / std::max(1e-6f, m_impl->lastRadius));
        const float hi = std::max(0.3f, m_lodThreshold);
        const float lo = hi * 0.6f;
        const float s = std::clamp((ratio - lo) / (hi - lo), 0.0f, 1.0f);
        surfaceOpacity = s;
        cloudOpacity = 1.0f - s;
    }

    m_impl->surfaceActor->SetVisibility(surfaceOpacity > 0.02f ? 1 : 0);
    m_impl->cloudActor->SetVisibility(cloudOpacity > 0.02f ? 1 : 0);
    m_impl->surfaceActor->GetProperty()->SetOpacity(surfaceOpacity);
    m_impl->cloudActor->GetProperty()->SetOpacity(cloudOpacity);
}

namespace {

// 会话级偏好提供者（由宿主注入；为空 = 用本 DLL 的进程级默认值）
VtkCloudView::DisplayPrefsProvider g_prefsProvider = nullptr;

} // namespace

void VtkCloudView::setDisplayPrefsProvider(DisplayPrefsProvider provider)
{
    g_prefsProvider = provider;
}

VtkCloudView::DisplayPrefs& VtkCloudView::displayPrefs()
{
    if (g_prefsProvider)
    {
        if (DisplayPrefs* session = g_prefsProvider())
            return *session;
    }
    static DisplayPrefs fallback; // 未注册提供者：进程级默认（老行为）
    return fallback;
}

void VtkCloudView::applyDisplayPrefs(const DisplayPrefs& prefs)
{
    displayPrefs() = prefs;
    for (QWidget* w : QApplication::allWidgets())
    {
        auto* v = qobject_cast<VtkCloudView*>(w);
        if (!v)
            continue;
        v->m_colorMode = prefs.colorMode;
        v->m_pointSize = prefs.pointSize;
        v->m_displayMode = prefs.displayMode;
        v->m_lodThreshold = prefs.lodThreshold;
        v->m_colorLow = prefs.colorLow;
        v->m_colorHigh = prefs.colorHigh;
        v->m_showResult3D = prefs.showResult3D;
        v->setPointSize(prefs.pointSize);
        if (v->m_cloud && !v->m_cloud->empty())
            v->rebuildCloud(v->m_cloud, false);
        v->setShowResult3D(prefs.showResult3D);
    }
}

VtkCloudView::VtkCloudView(QWidget* parent)
    : QWidget(parent)
    , m_impl(new Impl)
{
    m_impl->owner = this;
    installOutputWindow(); // 必须早于任何 VTK 调用，否则仍会走默认弹窗
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    m_impl->widget = new QVTKOpenGLNativeWidget(this);
    lay->addWidget(m_impl->widget);
    m_impl->widget->installEventFilter(this);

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

    m_impl->lodObserver = vtkSmartPointer<vtkCallbackCommand>::New();
    m_impl->lodObserver->SetCallback(&Impl::onRenderStart);
    m_impl->lodObserver->SetClientData(m_impl.get());
    m_impl->renderer->AddObserver(vtkCommand::StartEvent, m_impl->lodObserver);

    vtkSmartPointer<vtkInteractorStyleTrackballCamera> style =
        vtkSmartPointer<vtkInteractorStyleTrackballCamera>::New();
    style->SetDefaultRenderer(m_impl->renderer);
    m_impl->renderWindow->GetInteractor()->SetInteractorStyle(style);

    m_impl->cloudActor = vtkSmartPointer<vtkActor>::New();
    m_impl->surfaceActor = vtkSmartPointer<vtkActor>::New();
    m_impl->graphicsActor = vtkSmartPointer<vtkActor>::New();
    m_impl->shapesActor = vtkSmartPointer<vtkActor>::New();
    m_impl->shapesPointActor = vtkSmartPointer<vtkActor>::New();
    m_impl->renderer->AddActor(m_impl->cloudActor);
    m_impl->renderer->AddActor(m_impl->surfaceActor);
    m_impl->renderer->AddActor(m_impl->graphicsActor);
    m_impl->renderer->AddActor(m_impl->shapesActor);
    m_impl->renderer->AddActor(m_impl->shapesPointActor);
    m_impl->cloudActor->VisibilityOff();
    m_impl->surfaceActor->VisibilityOff();
    m_impl->graphicsActor->VisibilityOff();
    m_impl->shapesActor->VisibilityOff();
    m_impl->shapesPointActor->VisibilityOff();

    m_impl->lut = vtkSmartPointer<vtkLookupTable>::New();
    m_impl->lut->SetNumberOfTableValues(256);
    m_impl->lut->Build();
    for (int i = 0; i < 256; ++i)
    {
        double r, g, b;
        jetColor(i / 255.0, r, g, b);
        m_impl->lut->SetTableValue(i, r, g, b, 1.0);
    }

    // 左下角固定 XYZ 坐标轴（与旧画布一致，随相机旋转，仅指示方向）
    if (auto* iren = m_impl->renderWindow->GetInteractor())
    {
        vtkNew<vtkAxesActor> axes;
        axes->SetShaftTypeToLine();
        axes->SetTotalLength(1.0, 1.0, 1.0);
        m_impl->axesWidget = vtkSmartPointer<vtkOrientationMarkerWidget>::New();
        m_impl->axesWidget->SetOrientationMarker(axes);
        m_impl->axesWidget->SetInteractor(iren);
        m_impl->axesWidget->SetViewport(0.0, 0.0, 0.16, 0.20);
        m_impl->axesWidget->SetEnabled(1);
        m_impl->axesWidget->InteractiveOff();
    }
}

VtkCloudView::~VtkCloudView() = default;

void VtkCloudView::setCloud(FPointCloudPtr cloud)
{
    rebuildCloud(std::move(cloud), true);
}

void VtkCloudView::rebuildCloud(FPointCloudPtr cloud, bool resetCamera)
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
        // 注意：不能用 UseLookupTableScalarRange(true)，否则会忽略上面的 ScalarRange 而用 LUT 默认 0..1。
        mapper->SetScalarRange(m_zMin + zr * m_colorLow, m_zMin + zr * m_colorHigh);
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
    // 始终构建：显示方式可在「仅点/自动/仅面片」间切换，避免切换时重建网格。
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

    // 相机：首次/换点云时复位；仅改着色/范围时保留当前视角。
    if (resetCamera)
    {
        m_impl->cloudActor->SetVisibility(1);
        m_impl->surfaceActor->SetVisibility(m_impl->surfaceValid ? 1 : 0);
        // 视线与 view-up 平行时 vtkRenderer::ResetCamera 会重设 up 并刷告警（俯视/默认相机都会命中），
        // 所以按当前视线方向挑一个不平行的 up；视线方向本身保留，只重设缩放。
        auto* cam = m_impl->renderer->GetActiveCamera();
        double dir[3];
        cam->GetDirectionOfProjection(dir);
        const double len = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
        const double dz = len > 1e-12 ? std::fabs(dir[2]) / len : 0.0;
        if (dz > 0.999)
            cam->SetViewUp(0, 1, 0);
        else
            cam->SetViewUp(0, 0, 1);
        m_impl->renderer->ResetCamera();
        m_impl->renderer->ResetCameraClippingRange();
    }
    updatePresentation();
    m_impl->renderWindow->Render();
}

void VtkCloudView::setColorMode(int mode)
{
    m_colorMode = mode;
    if (m_cloud)
        rebuildCloud(m_cloud, false);
}

void VtkCloudView::setColorRange(double low, double high)
{
    m_colorLow = std::clamp(low, 0.0, 1.0);
    m_colorHigh = std::clamp(high, 0.0, 1.0);
    if (m_colorLow > m_colorHigh)
        std::swap(m_colorLow, m_colorHigh);
    if (m_cloud && m_colorMode == HeightColor)
        rebuildCloud(m_cloud, false);
}

void VtkCloudView::setDisplayMode(int mode)
{
    m_displayMode = mode;
    if (!m_cloud)
        return;
    updatePresentation();
    m_impl->renderWindow->Render();
}

void VtkCloudView::setLodThreshold(float ratio)
{
    m_lodThreshold = ratio;
    if (m_cloud)
    {
        updatePresentation();
        m_impl->renderWindow->Render();
    }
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
    m_shapes3D = editable;
    m_results3D = results;
    if (m_sel3D >= static_cast<int>(m_shapes3D.size()))
        m_sel3D = -1;
    for (size_t i = 0; i < m_shapes3D.size(); ++i)
        if (m_shapes3D[i])
            m_shapes3D[i]->selected = (static_cast<int>(i) == m_sel3D);
    rebuildShapes3D();
}

void VtkCloudView::setEdit3DEnabled(bool on)
{
    m_edit3D = on;
    rebuildShapes3D();
}

void VtkCloudView::setShowResult3D(bool on)
{
    m_showResult3D = on;
    rebuildShapes3D();
}

void VtkCloudView::select3DShape(int index)
{
    if (index >= static_cast<int>(m_shapes3D.size()))
        index = -1;
    m_sel3D = index;
    for (size_t i = 0; i < m_shapes3D.size(); ++i)
        if (m_shapes3D[i])
            m_shapes3D[i]->selected = (static_cast<int>(i) == m_sel3D);
    rebuildShapes3D();
    emit shape3DSelected(m_sel3D);
}

void VtkCloudView::refreshShapes3D()
{
    rebuildShapes3D();
}

void VtkCloudView::rebuildShapes3D()
{
    struct SegDraw { QVector3D a, b; QColor c; float width; };
    std::vector<SegDraw> segs;
    struct PointDraw { QVector3D p; QColor c; };
    std::vector<PointDraw> points;

    auto addShape = [&](Frame3DGraphicBase* g, bool editable) {
        if (!g || !g->visible)
            return;
        const QColor col = shapeColorOf(g, editable);
        const float w = static_cast<float>(std::max(1.0, g->lineWidth));
        std::vector<std::pair<QVector3D, QVector3D>> s;
        collectShapeSegments(g, m_impl->lastRadius, s);
        for (const auto& seg : s)
            segs.push_back({ seg.first, seg.second, col, w });

        if (g->typeName() == "Marker")
        {
            points.push_back({ QVector3D(static_cast<float>(g->getNumber("x")), static_cast<float>(g->getNumber("y")), static_cast<float>(g->getNumber("z"))), col });
        }
        if (editable && m_edit3D)
        {
            const auto h = g->handles();
            for (size_t i = 0; i + 2 < h.size(); i += 3)
                points.push_back({ QVector3D(static_cast<float>(h[i]), static_cast<float>(h[i + 1]), static_cast<float>(h[i + 2])),
                                   g->selected ? QColor(0xff, 0xff, 0xff) : col });
        }
    };
    for (Frame3DGraphicBase* g : m_shapes3D)
        addShape(g, true);
    if (m_showResult3D)
        for (Frame3DGraphicBase* g : m_results3D)
            addShape(g, false);

    auto toRGB = [](const QColor& c) {
        return std::array<unsigned char, 3>{ static_cast<unsigned char>(c.red()), static_cast<unsigned char>(c.green()), static_cast<unsigned char>(c.blue()) };
    };

    if (segs.empty())
    {
        m_impl->shapesActor->VisibilityOff();
    }
    else
    {
        vtkNew<vtkPoints> pts;
        pts->SetDataTypeToFloat();
        pts->SetNumberOfPoints(static_cast<vtkIdType>(segs.size() * 2));
        vtkNew<vtkCellArray> lines;
        lines->AllocateExact(static_cast<vtkIdType>(segs.size()), static_cast<vtkIdType>(segs.size() * 2));
        vtkNew<vtkUnsignedCharArray> colors;
        colors->SetNumberOfComponents(3);
        colors->SetNumberOfTuples(static_cast<vtkIdType>(segs.size() * 2));
        for (size_t i = 0; i < segs.size(); ++i)
        {
            const vtkIdType a = static_cast<vtkIdType>(i * 2), b = a + 1;
            pts->SetPoint(a, segs[i].a.x(), segs[i].a.y(), segs[i].a.z());
            pts->SetPoint(b, segs[i].b.x(), segs[i].b.y(), segs[i].b.z());
            const vtkIdType ids[2] = { a, b };
            lines->InsertNextCell(2, ids);
            const auto c = toRGB(segs[i].c);
            colors->SetTypedTuple(a, c.data());
            colors->SetTypedTuple(b, c.data());
        }
        vtkNew<vtkPolyData> poly;
        poly->SetPoints(pts);
        poly->SetLines(lines);
        poly->GetPointData()->SetScalars(colors);
        vtkNew<vtkPolyDataMapper> mapper;
        mapper->SetInputData(poly);
        mapper->SetColorModeToDirectScalars();
        mapper->ScalarVisibilityOn();
        m_impl->shapesActor->SetMapper(mapper);
        m_impl->shapesActor->GetProperty()->SetLineWidth(2.0f);
        m_impl->shapesActor->GetProperty()->LightingOff();
        m_impl->shapesActor->VisibilityOn();
    }

    if (points.empty())
    {
        m_impl->shapesPointActor->VisibilityOff();
    }
    else
    {
        vtkNew<vtkPoints> pts;
        pts->SetDataTypeToFloat();
        pts->SetNumberOfPoints(static_cast<vtkIdType>(points.size()));
        vtkNew<vtkCellArray> verts;
        verts->AllocateExact(static_cast<vtkIdType>(points.size()), static_cast<vtkIdType>(points.size()));
        vtkNew<vtkUnsignedCharArray> colors;
        colors->SetNumberOfComponents(3);
        colors->SetNumberOfTuples(static_cast<vtkIdType>(points.size()));
        for (size_t i = 0; i < points.size(); ++i)
        {
            const vtkIdType id = static_cast<vtkIdType>(i);
            pts->SetPoint(id, points[i].p.x(), points[i].p.y(), points[i].p.z());
            verts->InsertNextCell(1, &id);
            const auto c = toRGB(points[i].c);
            colors->SetTypedTuple(id, c.data());
        }
        vtkNew<vtkPolyData> poly;
        poly->SetPoints(pts);
        poly->SetVerts(verts);
        poly->GetPointData()->SetScalars(colors);
        vtkNew<vtkPolyDataMapper> mapper;
        mapper->SetInputData(poly);
        mapper->SetColorModeToDirectScalars();
        mapper->ScalarVisibilityOn();
        m_impl->shapesPointActor->SetMapper(mapper);
        m_impl->shapesPointActor->GetProperty()->SetPointSize(7.0f);
        m_impl->shapesPointActor->GetProperty()->LightingOff();
        m_impl->shapesPointActor->VisibilityOn();
    }
    m_impl->renderWindow->Render();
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

bool VtkCloudView::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != m_impl->widget)
        return QWidget::eventFilter(watched, event);
    if (!m_impl->renderer)
        return QWidget::eventFilter(watched, event);

    auto project = [this](const QVector3D& p, QPointF& out) -> bool {
        m_impl->renderer->SetWorldPoint(p.x(), p.y(), p.z(), 1.0);
        m_impl->renderer->WorldToDisplay();
        double d[3];
        m_impl->renderer->GetDisplayPoint(d);
        const int* sz = m_impl->renderWindow->GetSize();
        const int sh = (sz && sz[1] > 0) ? sz[1] : std::max(1, m_impl->widget->height());
        out = QPointF(d[0], sh - 1 - d[1]);
        return true;
    };
    auto viewDir = [this]() -> QVector3D {
        double d[3];
        m_impl->renderer->GetActiveCamera()->GetDirectionOfProjection(d);
        return QVector3D(static_cast<float>(d[0]), static_cast<float>(d[1]), static_cast<float>(d[2])).normalized();
    };
    auto rayToPlane = [this](const QPointF& pos, const QVector3D& planePoint, const QVector3D& planeNormal, QVector3D& out) -> bool {
        const int* sz = m_impl->renderWindow->GetSize();
        const double h = (sz && sz[1] > 0) ? sz[1] - 1.0 : std::max(1, m_impl->widget->height()) - 1.0;
        auto worldAt = [&](double z, QVector3D& w) {
            m_impl->renderer->SetDisplayPoint(pos.x(), h - pos.y(), z);
            m_impl->renderer->DisplayToWorld();
            double ww[4];
            m_impl->renderer->GetWorldPoint(ww);
            if (std::fabs(ww[3]) < 1e-12)
                return false;
            w = QVector3D(static_cast<float>(ww[0] / ww[3]), static_cast<float>(ww[1] / ww[3]), static_cast<float>(ww[2] / ww[3]));
            return true;
        };
        QVector3D a, b;
        if (!worldAt(0.0, a) || !worldAt(1.0, b))
            return false;
        const QVector3D ray = b - a;
        const float den = QVector3D::dotProduct(planeNormal, ray);
        if (std::fabs(den) < 1e-9f)
            return false;
        const float t = QVector3D::dotProduct(planeNormal, planePoint - a) / den;
        out = a + ray * t;
        return true;
    };
    auto distToSeg = [](const QPointF& p, const QPointF& a, const QPointF& b) -> double {
        const QPointF ab = b - a;
        const double l2 = ab.x() * ab.x() + ab.y() * ab.y();
        if (l2 < 1e-9)
            return std::hypot(p.x() - a.x(), p.y() - a.y());
        double t = ((p.x() - a.x()) * ab.x() + (p.y() - a.y()) * ab.y()) / l2;
        t = std::clamp(t, 0.0, 1.0);
        const double x = a.x() + t * ab.x(), y = a.y() + t * ab.y();
        return std::hypot(p.x() - x, p.y() - y);
    };

    if (event->type() == QEvent::MouseButtonPress)
    {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::RightButton)
        {
            m_rightPressPos = me->pos();
            m_rightMoved = false;
            return false;
        }
        if (me->button() != Qt::LeftButton)
            return false;
        const QPointF pos = me->pos();
        const QVector3D camDir = viewDir();

        // 1) 旋转轴（仅选中的可编辑图形）
        if (m_edit3D && m_sel3D >= 0 && m_sel3D < static_cast<int>(m_shapes3D.size()) && m_shapes3D[m_sel3D])
        {
            Frame3DGraphicBase* g = m_shapes3D[m_sel3D];
            double center[3], axes[9];
            if (g->rotationFrame(center, axes))
            {
                const QVector3D c(static_cast<float>(center[0]), static_cast<float>(center[1]), static_cast<float>(center[2]));
                QPointF cs;
                if (project(c, cs))
                {
                    const float len = std::max(0.02f, m_impl->lastRadius * 0.35f);
                    for (int i = 0; i < 3; ++i)
                    {
                        const QVector3D tip = c + QVector3D(static_cast<float>(axes[i * 3]), static_cast<float>(axes[i * 3 + 1]), static_cast<float>(axes[i * 3 + 2])) * len;
                        QPointF ts;
                        project(tip, ts);
                        if (distToSeg(pos, cs, ts) <= 8.0)
                        {
                            m_impl->dragKind = 3;
                            m_impl->dragShape = m_sel3D;
                            m_impl->dragAxis = i;
                            m_impl->rotCenterScreen = cs;
                            m_impl->lastRotAngle = std::atan2(pos.y() - cs.y(), pos.x() - cs.x());
                            return true;
                        }
                    }
                }
            }
        }

        // 2) 手柄（可编辑图形）
        int hitShape = -1, hitHandle = -1;
        double best = 11.0;
        if (m_edit3D)
        {
            for (int i = 0; i < static_cast<int>(m_shapes3D.size()); ++i)
            {
                Frame3DGraphicBase* g = m_shapes3D[i];
                if (!g || !g->visible)
                    continue;
                const auto h = g->handles();
                for (int k = 0; k + 2 < static_cast<int>(h.size()); k += 3)
                {
                    QPointF sp;
                    project(QVector3D(static_cast<float>(h[k]), static_cast<float>(h[k + 1]), static_cast<float>(h[k + 2])), sp);
                    const double d = std::hypot(pos.x() - sp.x(), pos.y() - sp.y());
                    if (d < best)
                    {
                        best = d;
                        hitShape = i;
                        hitHandle = k / 3;
                    }
                }
            }
        }
        if (hitShape >= 0 && hitHandle >= 0)
        {
            Frame3DGraphicBase* g = m_shapes3D[hitShape];
            const auto h = g->handles();
            const QVector3D hp(static_cast<float>(h[hitHandle * 3]), static_cast<float>(h[hitHandle * 3 + 1]), static_cast<float>(h[hitHandle * 3 + 2]));
            m_sel3D = hitShape;
            for (int i = 0; i < static_cast<int>(m_shapes3D.size()); ++i)
                if (m_shapes3D[i])
                    m_shapes3D[i]->selected = (i == m_sel3D);
            m_impl->dragKind = 1;
            m_impl->dragShape = hitShape;
            m_impl->dragHandle = hitHandle;
            m_impl->dragPlanePoint = hp;
            m_impl->dragLastHit = hp;
            rebuildShapes3D();
            emit shape3DSelected(m_sel3D);
            return true;
        }

        // 3) 图形体（投影包围框判定）
        int bodyIdx = -1;
        if (m_edit3D)
        {
            for (int i = static_cast<int>(m_shapes3D.size()) - 1; i >= 0; --i)
            {
                Frame3DGraphicBase* g = m_shapes3D[i];
                if (!g || !g->visible)
                    continue;
                const auto h = g->handles();
                if (h.size() < 3)
                    continue;
                double xmin = 1e300, xmax = -1e300, ymin = 1e300, ymax = -1e300;
                for (int k = 0; k + 2 < static_cast<int>(h.size()); k += 3)
                {
                    QPointF sp;
                    project(QVector3D(static_cast<float>(h[k]), static_cast<float>(h[k + 1]), static_cast<float>(h[k + 2])), sp);
                    xmin = std::min<double>(xmin, sp.x()); xmax = std::max<double>(xmax, sp.x());
                    ymin = std::min<double>(ymin, sp.y()); ymax = std::max<double>(ymax, sp.y());
                }
                if (pos.x() >= xmin - 4 && pos.x() <= xmax + 4 && pos.y() >= ymin - 4 && pos.y() <= ymax + 4)
                {
                    bodyIdx = i;
                    break;
                }
            }
        }
        if (bodyIdx >= 0)
        {
            Frame3DGraphicBase* g = m_shapes3D[bodyIdx];
            QVector3D center(0, 0, 0);
            const auto h = g->handles();
            int cnt = 0;
            for (int k = 0; k + 2 < static_cast<int>(h.size()); k += 3)
            {
                center += QVector3D(static_cast<float>(h[k]), static_cast<float>(h[k + 1]), static_cast<float>(h[k + 2]));
                ++cnt;
            }
            if (cnt > 0)
                center /= static_cast<float>(cnt);
            QVector3D hit;
            rayToPlane(pos, center, camDir, hit);
            m_sel3D = bodyIdx;
            for (int i = 0; i < static_cast<int>(m_shapes3D.size()); ++i)
                if (m_shapes3D[i])
                    m_shapes3D[i]->selected = (i == m_sel3D);
            m_impl->dragKind = 2;
            m_impl->dragShape = bodyIdx;
            m_impl->dragPlanePoint = hit;
            m_impl->dragLastHit = hit;
            rebuildShapes3D();
            emit shape3DSelected(m_sel3D);
            return true;
        }

        // 空白点击：取消选中，但事件放行给轨迹球旋转
        if (m_sel3D >= 0)
        {
            m_sel3D = -1;
            for (Frame3DGraphicBase* g : m_shapes3D)
                if (g)
                    g->selected = false;
            rebuildShapes3D();
            emit shape3DSelected(-1);
        }
        return false;
    }

    if (event->type() == QEvent::MouseMove)
    {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->buttons() & Qt::RightButton)
        {
            if ((me->pos() - m_rightPressPos).manhattanLength() > 4)
                m_rightMoved = true;
            return false;
        }
        if (m_impl->dragKind == 0)
            return false;
        if (m_impl->dragShape < 0 || m_impl->dragShape >= static_cast<int>(m_shapes3D.size()))
            return true;
        Frame3DGraphicBase* g = m_shapes3D[m_impl->dragShape];
        if (!g)
            return true;
        const QPointF pos = me->pos();
        bool changed = false;
        if (m_impl->dragKind == 1)
        {
            QVector3D hit;
            if (rayToPlane(pos, m_impl->dragPlanePoint, viewDir(), hit))
            {
                const QVector3D delta = hit - m_impl->dragLastHit;
                m_impl->dragLastHit = hit;
                auto h = g->handles();
                if (m_impl->dragHandle >= 0 && (m_impl->dragHandle * 3 + 2) < static_cast<int>(h.size()))
                {
                    const QVector3D np = QVector3D(static_cast<float>(h[m_impl->dragHandle * 3]),
                                                   static_cast<float>(h[m_impl->dragHandle * 3 + 1]),
                                                   static_cast<float>(h[m_impl->dragHandle * 3 + 2])) + delta;
                    g->moveHandle(m_impl->dragHandle, np.x(), np.y(), np.z());
                    changed = true;
                }
            }
        }
        else if (m_impl->dragKind == 2)
        {
            QVector3D hit;
            if (rayToPlane(pos, m_impl->dragPlanePoint, viewDir(), hit))
            {
                const QVector3D delta = hit - m_impl->dragLastHit;
                m_impl->dragLastHit = hit;
                g->translate(delta.x(), delta.y(), delta.z());
                changed = true;
            }
        }
        else if (m_impl->dragKind == 3)
        {
            const double ang = std::atan2(pos.y() - m_impl->rotCenterScreen.y(), pos.x() - m_impl->rotCenterScreen.x());
            double dDeg = (ang - m_impl->lastRotAngle) * 180.0 / 3.14159265358979323846;
            if (dDeg > 180.0) dDeg -= 360.0;
            if (dDeg < -180.0) dDeg += 360.0;
            m_impl->lastRotAngle = ang;
            if (std::fabs(dDeg) > 1e-6)
            {
                g->rotateAboutAxis(m_impl->dragAxis, dDeg);
                changed = true;
            }
        }
        if (changed)
        {
            rebuildShapes3D();
            emit shape3DEdited(m_impl->dragShape);
        }
        return true;
    }

    if (event->type() == QEvent::MouseButtonRelease)
    {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::RightButton)
        {
            // 右键单击（未拖动）请求上下文菜单；右键拖动交给轨迹球缩放
            if (!m_rightMoved)
                emit contextMenuRequested(mapToGlobal(me->pos()));
            return false;
        }
        if (me->button() == Qt::LeftButton && m_impl->dragKind != 0)
        {
            m_impl->dragKind = 0;
            m_impl->dragShape = -1;
            m_impl->dragHandle = -1;
            m_impl->dragAxis = -1;
            return true;
        }
        return false;
    }
    return QWidget::eventFilter(watched, event);
}

void VtkCloudView::resizeEvent(QResizeEvent* e)
{
    QWidget::resizeEvent(e);
}
