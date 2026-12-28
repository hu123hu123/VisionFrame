#include "PointCloudCanvas.h"

#include <QMouseEvent>
#include <QMatrix4x4>
#include <QPainter>
#include <QVector4D>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
void jetColor(double t, float& r, float& g, float& b)
{
    t = std::clamp(t, 0.0, 1.0);
    double rr = 0, gg = 0, bb = 0;
    if (t < 0.25) { bb = 1.0; gg = t / 0.25; }
    else if (t < 0.5) { bb = 1.0 - (t - 0.25) / 0.25; gg = 1.0; }
    else if (t < 0.75) { gg = 1.0; rr = (t - 0.5) / 0.25; }
    else { gg = 1.0 - (t - 0.75) / 0.25; rr = 1.0; }
    r = static_cast<float>(rr);
    g = static_cast<float>(gg);
    b = static_cast<float>(bb);
}
} // namespace

PointCloudCanvas::PointCloudCanvas(QWidget* parent)
    : QOpenGLWidget(parent)
{
    setMinimumSize(120, 100);
    setFocusPolicy(Qt::StrongFocus);
}

PointCloudCanvas::~PointCloudCanvas()
{
    if (m_glReady)
    {
        makeCurrent();
        m_vbo.destroy();
        m_vao.destroy();
        m_overlayVbo.destroy();
        m_overlayVao.destroy();
        m_program.removeAllShaders();
        doneCurrent();
    }
}

void PointCloudCanvas::setCloud(FPointCloudPtr cloud)
{
    const bool hadCloud = m_cloud && !m_cloud->empty();
    m_cloud = std::move(cloud);
    if (!m_cloud || m_cloud->empty())
    {
        m_vertices.clear();
        m_pointCount = 0;
        m_uploadPending = true;
        m_hasCamera = false;
        update();
        return;
    }

    rebuildVertices();

    // 相机：首次有数据时自动取景；后续同场景数据更新保留用户视角，
    // 只有范围变化超过 50% 才重新取景（避免实时跑流程时视角被反复重置）。
    double xmin = 1e300, xmax = -1e300, ymin = 1e300, ymax = -1e300, zmin = 1e300, zmax = -1e300;
    const size_t n = m_cloud->size();
    for (size_t i = 0; i < n; ++i)
    {
        const double x = m_cloud->x(i), y = m_cloud->y(i), z = m_cloud->z(i);
        xmin = std::min(xmin, x); xmax = std::max(xmax, x);
        ymin = std::min(ymin, y); ymax = std::max(ymax, y);
        zmin = std::min(zmin, z); zmax = std::max(zmax, z);
    }
    const QVector3D center(static_cast<float>((xmin + xmax) * 0.5),
                           static_cast<float>((ymin + ymax) * 0.5),
                           static_cast<float>((zmin + zmax) * 0.5));
    const float radius = std::max(1e-4f, static_cast<float>(
        0.5 * std::sqrt((xmax - xmin) * (xmax - xmin) + (ymax - ymin) * (ymax - ymin) +
                        (zmax - zmin) * (zmax - zmin))));

    const bool bigChange = !m_hasCamera || !hadCloud ||
        (center - m_target).length() > radius * 0.5f ||
        std::abs(radius - m_radius) > radius * 0.5f;
    if (bigChange)
    {
        m_target = center;
        m_radius = radius;
        fitCameraForBounds();
        m_hasCamera = true;
    }
    else
    {
        m_target = center;
        m_radius = radius;
    }

    update();
}

void PointCloudCanvas::fitCameraForBounds()
{
    m_yaw = 45.0f;
    m_pitch = 30.0f;
    m_distance = std::max(1e-3f, m_radius * 2.6f);
}

void PointCloudCanvas::resetView()
{
    if (m_cloud && !m_cloud->empty())
    {
        fitCameraForBounds();
        update();
    }
}

void PointCloudCanvas::setColorMode(int mode)
{
    if (m_colorMode == mode)
        return;
    m_colorMode = mode;
    if (m_cloud && !m_cloud->empty())
        rebuildVertices();
    update();
}

void PointCloudCanvas::setGraphics(const CloudGraphics& g)
{
    m_graphics = g;
    update();
}

void PointCloudCanvas::setPointSize(int px)
{
    m_pointSize = std::clamp(px, 1, 12);
    update();
}

void PointCloudCanvas::rebuildVertices()
{
    m_vertices.clear();
    m_pointCount = 0;
    if (!m_cloud || m_cloud->empty())
    {
        m_uploadPending = true;
        return;
    }

    const size_t n = m_cloud->size();
    double zmin = 1e300, zmax = -1e300;
    for (size_t i = 0; i < n; ++i)
    {
        const double z = m_cloud->z(i);
        zmin = std::min(zmin, z);
        zmax = std::max(zmax, z);
    }
    const double zspan = std::max(1e-12, zmax - zmin);
    const bool useRgb = m_colorMode == SourceColor && m_cloud->hasRgb();

    m_vertices.resize(static_cast<int>(n * 6));
    float* dst = m_vertices.data();
    for (size_t i = 0; i < n; ++i)
    {
        *dst++ = m_cloud->x(i);
        *dst++ = m_cloud->y(i);
        *dst++ = m_cloud->z(i);
        if (useRgb)
        {
            *dst++ = m_cloud->rgb[i * 3 + 0] / 255.0f;
            *dst++ = m_cloud->rgb[i * 3 + 1] / 255.0f;
            *dst++ = m_cloud->rgb[i * 3 + 2] / 255.0f;
        }
        else if (m_colorMode == HeightColor)
        {
            float r = 0, g = 0, b = 0;
            jetColor((m_cloud->z(i) - zmin) / zspan, r, g, b);
            *dst++ = r;
            *dst++ = g;
            *dst++ = b;
        }
        else
        {
            *dst++ = 0.62f;
            *dst++ = 0.86f;
            *dst++ = 0.98f;
        }
    }
    m_pointCount = static_cast<int>(n);
    m_uploadPending = true;
}

void PointCloudCanvas::initializeGL()
{
    initializeOpenGLFunctions();
    glClearColor(0.13f, 0.15f, 0.18f, 1.0f);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    const char* vs = R"(
        #version 120
        attribute vec3 aPos;
        attribute vec3 aColor;
        uniform mat4 uMvp;
        uniform float uPointSize;
        varying vec3 vColor;
        void main()
        {
            vColor = aColor;
            gl_Position = uMvp * vec4(aPos, 1.0);
            gl_PointSize = uPointSize;
        }
    )";
    const char* fs = R"(
        #version 120
        varying vec3 vColor;
        void main()
        {
            gl_FragColor = vec4(vColor, 1.0);
        }
    )";
    m_program.addShaderFromSourceCode(QOpenGLShader::Vertex, vs);
    m_program.addShaderFromSourceCode(QOpenGLShader::Fragment, fs);
    m_program.bindAttributeLocation("aPos", 0);
    m_program.bindAttributeLocation("aColor", 1);
    m_program.link();

    m_vao.create();
    m_vbo.create();
    m_vbo.setUsagePattern(QOpenGLBuffer::DynamicDraw);
    m_overlayVao.create();
    m_overlayVbo.create();
    m_overlayVbo.setUsagePattern(QOpenGLBuffer::DynamicDraw);
    m_glReady = true;
    m_uploadPending = true;
}

void PointCloudCanvas::resizeGL(int, int)
{
    // 每帧 paintGL 里按实际宽高算透视矩阵
}

void PointCloudCanvas::uploadIfNeeded()
{
    if (!m_glReady || !m_uploadPending)
        return;
    m_uploadPending = false;

    m_vao.bind();
    m_vbo.bind();
    if (m_pointCount > 0)
        m_vbo.allocate(m_vertices.constData(), m_vertices.size() * static_cast<int>(sizeof(float)));
    const int stride = 6 * static_cast<int>(sizeof(float));
    m_program.enableAttributeArray(0);
    m_program.enableAttributeArray(1);
    m_program.setAttributeBuffer(0, GL_FLOAT, 0, 3, stride);
    m_program.setAttributeBuffer(1, GL_FLOAT, 3 * static_cast<int>(sizeof(float)), 3, stride);
    m_vbo.release();
    m_vao.release();
}

void PointCloudCanvas::paintGL()
{
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (!m_glReady)
        return;

    uploadIfNeeded();
    if (!m_program.isLinked())
        return;

    QMatrix4x4 view;
    QMatrix4x4 proj;
    computeCamera(view, proj);
    const QMatrix4x4 mvp = proj * view;

    m_program.bind();
    m_program.setUniformValue("uMvp", mvp);

    if (m_pointCount > 0)
    {
        m_program.setUniformValue("uPointSize", static_cast<float>(m_pointSize) *
                                                 static_cast<float>(devicePixelRatioF()));
        m_vao.bind();
        glDrawArrays(GL_POINTS, 0, m_pointCount);
        m_vao.release();
    }

    // 3D 图形叠加层：线段 / 点标记，关深度测试保证始终可见
    if (!m_graphics.isEmpty())
    {
        glDisable(GL_DEPTH_TEST);

        auto drawOverlay = [this](const QVector<float>& data, int vertexCount,
                                  GLenum mode, float pointSize)
        {
            if (vertexCount <= 0 || data.isEmpty())
                return;
            m_program.setUniformValue("uPointSize", pointSize *
                                                     static_cast<float>(devicePixelRatioF()));
            m_overlayVao.bind();
            m_overlayVbo.bind();
            m_overlayVbo.allocate(data.constData(),
                                  data.size() * static_cast<int>(sizeof(float)));
            const int stride = 6 * static_cast<int>(sizeof(float));
            m_program.enableAttributeArray(0);
            m_program.enableAttributeArray(1);
            m_program.setAttributeBuffer(0, GL_FLOAT, 0, 3, stride);
            m_program.setAttributeBuffer(1, GL_FLOAT, 3 * static_cast<int>(sizeof(float)), 3, stride);
            glDrawArrays(mode, 0, vertexCount);
            m_overlayVbo.release();
            m_overlayVao.release();
        };

        QVector<float> lineData;
        lineData.reserve(m_graphics.segments.size() * 12);
        for (const auto& seg : m_graphics.segments)
        {
            lineData << seg.a.x() << seg.a.y() << seg.a.z()
                     << seg.color.x() << seg.color.y() << seg.color.z();
            lineData << seg.b.x() << seg.b.y() << seg.b.z()
                     << seg.color.x() << seg.color.y() << seg.color.z();
        }
        drawOverlay(lineData, m_graphics.segments.size() * 2, GL_LINES, 1.0f);

        QVector<float> markerData;
        markerData.reserve(m_graphics.markers.size() * 6);
        for (const auto& mk : m_graphics.markers)
        {
            markerData << mk.pos.x() << mk.pos.y() << mk.pos.z()
                       << mk.color.x() << mk.color.y() << mk.color.z();
        }
        // 标记统一用较大像素点（逐个 marker 尺寸不同时取平均，当前批次场景一致）
        float mkSize = m_graphics.markers.isEmpty() ? 9.0f : m_graphics.markers.first().size;
        if (mkSize <= 0.0f)
            mkSize = static_cast<float>(m_pointSize) + 5.0f;
        drawOverlay(markerData, m_graphics.markers.size(), GL_POINTS, mkSize);

        glEnable(GL_DEPTH_TEST);
    }

    m_program.release();

    // 3D 图形（QPainter 屏幕叠加层）+ 左下角坐标轴（始终可见）
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::TextAntialiasing, true);
        paint3DOverlay(p, proj, view);
        paintAxisGizmo(p, view);
    }
}

// =============================================================================
// 相机辅助
// =============================================================================
void PointCloudCanvas::computeCamera(QMatrix4x4& view, QMatrix4x4& proj) const
{
    const float w = static_cast<float>(std::max(1, width()));
    const float h = static_cast<float>(std::max(1, height()));
    const float aspect = w / h;

    const float yawRad = m_yaw * 3.14159265358979f / 180.0f;
    const float pitchRad = m_pitch * 3.14159265358979f / 180.0f;
    const QVector3D eye = m_target + QVector3D(std::cos(pitchRad) * std::cos(yawRad),
                                                std::cos(pitchRad) * std::sin(yawRad),
                                                std::sin(pitchRad)) * m_distance;
    const QVector3D forward = (m_target - eye).normalized();
    QVector3D right = QVector3D::crossProduct(forward, QVector3D(0, 0, 1));
    if (right.lengthSquared() < 1e-8f)
        right = QVector3D(1, 0, 0);
    right.normalize();
    const QVector3D up = QVector3D::crossProduct(right, forward).normalized();

    view = QMatrix4x4();
    view.lookAt(eye, m_target, up);
    proj = QMatrix4x4();
    proj.perspective(45.0f, aspect, std::max(1e-4f, m_distance * 0.001f),
                     m_distance * 10.0f + m_radius * 20.0f);
}

bool PointCloudCanvas::projectWith(const QMatrix4x4& mvp, const QVector3D& p, QPointF& screen, float* depth) const
{
    const QVector4D clip = mvp * QVector4D(p, 1.0f);
    if (clip.w() <= 1e-6f)
        return false;
    const QVector3D ndc = clip.toVector3D() / clip.w();
    const float w = static_cast<float>(std::max(1, width()));
    const float h = static_cast<float>(std::max(1, height()));
    screen = QPointF((ndc.x() * 0.5f + 0.5f) * w, (1.0f - (ndc.y() * 0.5f + 0.5f)) * h);
    if (depth)
        *depth = clip.w();
    return true;
}

QMatrix4x4 PointCloudCanvas::viewProjection() const
{
    QMatrix4x4 view, proj;
    computeCamera(view, proj);
    return proj * view;
}

bool PointCloudCanvas::projectPoint(const QVector3D& p, QPointF& screen) const
{
    return projectWith(viewProjection(), p, screen);
}

bool PointCloudCanvas::unprojectToPlane(const QPointF& screen, const QVector3D& planePoint,
                                        const QVector3D& planeNormal, QVector3D& out) const
{
    const QMatrix4x4 vp = viewProjection();
    bool ok = false;
    const QMatrix4x4 inv = vp.inverted(&ok);
    if (!ok)
        return false;
    const float w = static_cast<float>(std::max(1, width()));
    const float h = static_cast<float>(std::max(1, height()));
    const float nx = static_cast<float>(screen.x()) / w * 2.0f - 1.0f;
    const float ny = 1.0f - static_cast<float>(screen.y()) / h * 2.0f;
    const QVector4D nearH = inv * QVector4D(nx, ny, -1.0f, 1.0f);
    const QVector4D farH = inv * QVector4D(nx, ny, 1.0f, 1.0f);
    if (std::fabs(nearH.w()) < 1e-9f || std::fabs(farH.w()) < 1e-9f)
        return false;
    const QVector3D nearP = nearH.toVector3D() / nearH.w();
    const QVector3D farP = farH.toVector3D() / farH.w();
    const QVector3D dir = farP - nearP;
    const float denom = QVector3D::dotProduct(dir, planeNormal);
    if (std::fabs(denom) < 1e-9f)
        return false;
    const float t = QVector3D::dotProduct(planePoint - nearP, planeNormal) / denom;
    out = nearP + dir * t;
    return true;
}

// =============================================================================
// 3D 图形
// =============================================================================
void PointCloudCanvas::setShapes3D(const std::vector<Frame3DGraphicBase*>& editable,
                                   const std::vector<Frame3DGraphicBase*>& results)
{
    m_shapes3D = editable;
    m_results3D = results;
    if (m_sel3D >= static_cast<int>(m_shapes3D.size()))
        m_sel3D = -1;
    for (size_t i = 0; i < m_shapes3D.size(); ++i)
        if (m_shapes3D[i])
            m_shapes3D[i]->selected = (static_cast<int>(i) == m_sel3D);
    update();
}

void PointCloudCanvas::select3DShape(int index)
{
    if (index >= static_cast<int>(m_shapes3D.size()))
        index = -1;
    if (m_sel3D == index)
        return;
    m_sel3D = index;
    for (size_t i = 0; i < m_shapes3D.size(); ++i)
        if (m_shapes3D[i])
            m_shapes3D[i]->selected = (static_cast<int>(i) == m_sel3D);
    update();
    emit shape3DSelected(m_sel3D);
}

void PointCloudCanvas::refreshShapes3D()
{
    update();
}

void PointCloudCanvas::collectSegments(const Frame3DGraphicBase* g,
                                       std::vector<std::pair<QVector3D, QVector3D>>& segs) const
{
    if (!g)
        return;
    const std::string tn = g->typeName();
    const double PI = 3.14159265358979323846;
    if (tn == "Segment")
    {
        segs.emplace_back(QVector3D(g->getNumber("x1"), g->getNumber("y1"), g->getNumber("z1")),
                          QVector3D(g->getNumber("x2"), g->getNumber("y2"), g->getNumber("z2")));
    }
    else if (tn == "Polyline")
    {
        const auto pts = g->getDoubles("points");
        for (size_t i = 0; i + 5 < pts.size(); i += 3)
            segs.emplace_back(QVector3D(pts[i], pts[i + 1], pts[i + 2]),
                              QVector3D(pts[i + 3], pts[i + 4], pts[i + 5]));
    }
    else if (tn == "Box")
    {
        const auto* box = dynamic_cast<const Frame3DGraphicBox*>(g);
        if (!box)
            return;
        const auto c = box->corners();
        auto P = [&c](int i) { return QVector3D(c[i * 3], c[i * 3 + 1], c[i * 3 + 2]); };
        // 12 条棱：两个角点下标只差一个位
        for (int i = 0; i < 8; ++i)
            for (int b = 0; b < 3; ++b)
            {
                const int j = i ^ (1 << b);
                if (j > i)
                    segs.emplace_back(P(i), P(j));
            }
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
        QVector3D n(static_cast<float>(g->getNumber("nx")), static_cast<float>(g->getNumber("ny")),
                    static_cast<float>(g->getNumber("nz")));
        if (n.lengthSquared() < 1e-12f)
            n = QVector3D(0, 0, 1);
        n.normalize();
        const QVector3D c = n * static_cast<float>(g->getNumber("d"));
        QVector3D u = QVector3D::crossProduct(n, std::fabs(n.z()) < 0.9f ? QVector3D(0, 0, 1) : QVector3D(0, 1, 0));
        u.normalize();
        const QVector3D v = QVector3D::crossProduct(n, u).normalized();
        const float s = std::max(0.02f, m_radius * 0.25f);
        const QVector3D p0 = c - u * s - v * s, p1 = c + u * s - v * s;
        const QVector3D p2 = c + u * s + v * s, p3 = c - u * s + v * s;
        segs.emplace_back(p0, p1);
        segs.emplace_back(p1, p2);
        segs.emplace_back(p2, p3);
        segs.emplace_back(p3, p0);
    }
    else if (tn == "Sphere")
    {
        const QVector3D c(static_cast<float>(g->getNumber("centerX")), static_cast<float>(g->getNumber("centerY")),
                          static_cast<float>(g->getNumber("centerZ")));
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
        QVector3D center(static_cast<float>(g->getNumber("centerX")), static_cast<float>(g->getNumber("centerY")),
                         static_cast<float>(g->getNumber("centerZ")));
        QVector3D dir(static_cast<float>(g->getNumber("dx")), static_cast<float>(g->getNumber("dy")),
                      static_cast<float>(g->getNumber("dz")));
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

int PointCloudCanvas::hitHandle3D(const QPointF& pos, int& shapeIndex) const
{
    if (!m_edit3D)
        return -1;
    const QMatrix4x4 vp = viewProjection();
    int bestShape = -1, bestIdx = -1;
    double bestD = 10.0;
    for (int si = 0; si < static_cast<int>(m_shapes3D.size()); ++si)
    {
        const auto* g = m_shapes3D[si];
        if (!g || !g->visible || g->readOnly)
            continue;
        const auto hs = g->handles();
        for (int k = 0; k * 3 + 2 < static_cast<int>(hs.size()); ++k)
        {
            QPointF sp;
            if (!projectWith(vp, QVector3D(hs[k * 3], hs[k * 3 + 1], hs[k * 3 + 2]), sp))
                continue;
            const double d = QLineF(pos, sp).length();
            if (d <= bestD)
            {
                bestD = d;
                bestShape = si;
                bestIdx = k;
            }
        }
    }
    shapeIndex = bestShape;
    return bestIdx;
}

int PointCloudCanvas::hitBody3D(const QPointF& pos) const
{
    if (!m_edit3D)
        return -1;
    const QMatrix4x4 vp = viewProjection();
    std::vector<std::pair<QVector3D, QVector3D>> segs;
    for (int si = 0; si < static_cast<int>(m_shapes3D.size()); ++si)
    {
        const auto* g = m_shapes3D[si];
        if (!g || !g->visible || g->readOnly)
            continue;
        segs.clear();
        collectSegments(g, segs);
        for (const auto& sg : segs)
        {
            QPointF a, b;
            if (!projectWith(vp, sg.first, a) || !projectWith(vp, sg.second, b))
                continue;
            // 点到线段距离
            const QPointF ab = b - a;
            const double len2 = ab.x() * ab.x() + ab.y() * ab.y();
            double t = len2 < 1e-9 ? 0.0 : ((pos.x() - a.x()) * ab.x() + (pos.y() - a.y()) * ab.y()) / len2;
            t = std::clamp(t, 0.0, 1.0);
            const QPointF q = a + ab * t;
            if (QLineF(pos, q).length() <= 8.0)
                return si;
        }
    }
    return -1;
}

void PointCloudCanvas::paint3DOverlay(QPainter& p, const QMatrix4x4& proj, const QMatrix4x4& view)
{
    if (m_shapes3D.empty() && m_results3D.empty())
        return;
    const QMatrix4x4 mvp = proj * view;

    auto colorOf = [](const Frame3DGraphicBase* g, int idx, bool editable) {
        if (g->selected && editable)
            return QColor(0xff, 0xd2, 0x4d);
        if (g->color != 0)
            return QColor::fromRgba(static_cast<QRgb>(g->color));
        if (!editable || g->readOnly)
            return QColor(0x4d, 0xd2, 0xff);
        return QColor(0x7d, 0xe0, 0xff);
    };

    auto drawOne = [&](const Frame3DGraphicBase* g, int idx, bool editable) {
        if (!g || !g->visible)
            return;
        const std::string tn = g->typeName();
        const QColor col = colorOf(g, idx, editable);
        QPen pen(col);
        pen.setWidthF((g->selected && editable) ? 2.2 : 1.4);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);

        auto project = [&](double x, double y, double z, QPointF& out) {
            return projectWith(mvp, QVector3D(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)), out);
        };

        if (tn == "Marker")
        {
            QPointF sp;
            if (project(g->getNumber("centerX"), g->getNumber("centerY"), g->getNumber("centerZ"), sp))
            {
                const double r = 4.0;
                p.setBrush(col);
                p.drawEllipse(sp, r, r);
                p.setBrush(Qt::NoBrush);
                p.drawLine(QPointF(sp.x() - 7, sp.y()), QPointF(sp.x() + 7, sp.y()));
                p.drawLine(QPointF(sp.x(), sp.y() - 7), QPointF(sp.x(), sp.y() + 7));
            }
        }
        else if (tn == "Label")
        {
            QPointF sp;
            if (project(g->getNumber("centerX"), g->getNumber("centerY"), g->getNumber("centerZ"), sp))
            {
                QFont f = p.font();
                f.setPixelSize(std::max(8, static_cast<int>(std::lround(g->getNumber("fontSize")))));
                p.setFont(f);
                p.setPen(col);
                p.drawText(sp + QPointF(4, -4), QString::fromStdString(g->getString("text")));
            }
        }
        else
        {
            std::vector<std::pair<QVector3D, QVector3D>> segs;
            collectSegments(g, segs);
            for (const auto& sg : segs)
            {
                QPointF a, b;
                if (!projectWith(mvp, sg.first, a) || !projectWith(mvp, sg.second, b))
                    continue;
                p.drawLine(a, b);
            }
            // 3D 卡尺结果：边点（黄）与拟合直线（橙）
            if (tn == "LineCaliper3D")
            {
                const auto ep = g->getDoubles("edgePoints");
                p.setPen(QPen(QColor(0xff, 0xe0, 0x66), 1.2));
                p.setBrush(QColor(0xff, 0xe0, 0x66));
                for (size_t k = 0; k + 3 < ep.size(); k += 4)
                {
                    if (ep[k + 3] < 0.5)
                        continue;
                    QPointF sp;
                    if (projectWith(mvp, QVector3D(static_cast<float>(ep[k]), static_cast<float>(ep[k + 1]), static_cast<float>(ep[k + 2])), sp))
                        p.drawEllipse(sp, 2.6, 2.6);
                }
                p.setBrush(Qt::NoBrush);
                const auto fl = g->getDoubles("fitLine");
                if (fl.size() >= 6)
                {
                    QPointF a, b;
                    if (projectWith(mvp, QVector3D(static_cast<float>(fl[0]), static_cast<float>(fl[1]), static_cast<float>(fl[2])), a) &&
                        projectWith(mvp, QVector3D(static_cast<float>(fl[3]), static_cast<float>(fl[4]), static_cast<float>(fl[5])), b))
                    {
                        p.setPen(QPen(QColor(0xff, 0x6b, 0x3d), 2.4));
                        p.drawLine(a, b);
                    }
                }
                p.setPen(pen);
            }
            // 选中（可编辑）图形：画手柄（8px 方块）
            if (editable && g->selected && m_edit3D)
            {
                const auto hs = g->handles();
                p.setPen(QPen(col, 1.0));
                p.setBrush(Qt::white);
                for (int k = 0; k * 3 + 2 < static_cast<int>(hs.size()); ++k)
                {
                    QPointF sp;
                    if (projectWith(mvp, QVector3D(hs[k * 3], hs[k * 3 + 1], hs[k * 3 + 2]), sp))
                        p.drawRect(QRectF(sp.x() - 4, sp.y() - 4, 8, 8));
                }
                p.setBrush(Qt::NoBrush);
            }
        }
    };

    for (int i = 0; i < static_cast<int>(m_results3D.size()); ++i)
        drawOne(m_results3D[i], i, false);
    for (int i = 0; i < static_cast<int>(m_shapes3D.size()); ++i)
        drawOne(m_shapes3D[i], i, true);
}

void PointCloudCanvas::paintAxisGizmo(QPainter& p, const QMatrix4x4& view)
{
    // 左下角固定 70px 视口：按相机旋转矩阵投影单位轴（X 红 / Y 绿 / Z 蓝）
    const QPointF origin(46.0, height() - 46.0);
    const qreal len = 28.0;
    const QVector3D r0(view(0, 0), view(0, 1), view(0, 2));
    const QVector3D r1(view(1, 0), view(1, 1), view(1, 2));
    const QVector3D r2(view(2, 0), view(2, 1), view(2, 2));
    struct Axis
    {
        QVector3D dir;
        QColor    color;
        const char* name;
    };
    const Axis axes[3] = {
        { QVector3D(1, 0, 0), QColor(0xff, 0x5a, 0x5a), "X" },
        { QVector3D(0, 1, 0), QColor(0x52, 0xd0, 0x6a), "Y" },
        { QVector3D(0, 0, 1), QColor(0x4d, 0xa6, 0xff), "Z" },
    };
    // 背景圆盘
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 110));
    p.drawEllipse(origin, 36, 36);
    p.setBrush(Qt::NoBrush);

    // 远的先画：按旋转后 z 排序
    struct Item { QPointF tip; QColor color; const char* name; float depth; };
    std::vector<Item> items;
    for (const Axis& a : axes)
    {
        const float vx = QVector3D::dotProduct(r0, a.dir);
        const float vy = QVector3D::dotProduct(r1, a.dir);
        const float vz = QVector3D::dotProduct(r2, a.dir);
        const QPointF tip(origin.x() + vx * len, origin.y() - vy * len);
        items.push_back({ tip, a.color, a.name, vz });
    }
    std::sort(items.begin(), items.end(), [](const Item& l, const Item& r) { return l.depth < r.depth; });

    QFont f = p.font();
    f.setPixelSize(11);
    f.setBold(true);
    p.setFont(f);
    for (const Item& it : items)
    {
        p.setPen(QPen(it.color, 2.0));
        p.drawLine(origin, it.tip);
        const QPointF dir = it.tip - origin;
        const double dl = std::hypot(dir.x(), dir.y());
        const QPointF labelPos = dl > 1e-6 ? it.tip + dir / dl * 9.0 : it.tip;
        p.setPen(it.color);
        p.drawText(QRectF(labelPos.x() - 6, labelPos.y() - 7, 12, 14), Qt::AlignCenter, QString::fromLatin1(it.name));
    }
}

void PointCloudCanvas::mousePressEvent(QMouseEvent* e)
{
    m_lastMousePos = e->pos();
    if (e->button() == Qt::LeftButton && m_edit3D && !m_shapes3D.empty() && m_hasCamera)
    {
        int shapeIdx = -1;
        const int h = hitHandle3D(e->pos(), shapeIdx);
        if (h >= 0 && shapeIdx >= 0)
        {
            select3DShape(shapeIdx);
            auto* g = m_shapes3D[shapeIdx];
            const auto hs = g->handles();
            m_dragHandle3D = h;
            m_dragShape3D = shapeIdx;
            m_dragPlanePoint = QVector3D(hs[h * 3], hs[h * 3 + 1], hs[h * 3 + 2]);
            e->accept();
            return;
        }
        const int body = hitBody3D(e->pos());
        if (body >= 0)
        {
            select3DShape(body);
            // 以图形中心/首个手柄所在深度作为拖动平面
            auto* g = m_shapes3D[body];
            const auto hs = g->handles();
            m_dragShape3D = body;
            m_dragHandle3D = -1;
            QVector3D anchor(0, 0, 0);
            if (hs.size() >= 3)
                anchor = QVector3D(hs[0], hs[1], hs[2]);
            // 鼠标点投影到过锚点、法向为相机视线的平面
            const QMatrix4x4 vp = viewProjection();
            const QMatrix4x4 inv = vp.inverted();
            const float yawRad = m_yaw * 3.14159265358979f / 180.0f;
            const float pitchRad = m_pitch * 3.14159265358979f / 180.0f;
            const QVector3D forward(-std::cos(pitchRad) * std::cos(yawRad),
                                    -std::cos(pitchRad) * std::sin(yawRad), -std::sin(pitchRad));
            if (unprojectToPlane(e->pos(), anchor, forward.normalized(), m_dragLastHit))
            {
                m_dragPlanePoint = anchor;
                e->accept();
                return;
            }
            m_dragShape3D = -1;
        }
        else
        {
            select3DShape(-1);
        }
    }
    if (e->button() == Qt::LeftButton)
        m_orbiting = true;
    else if (e->button() == Qt::RightButton)
        m_panning = true;
    e->accept();
}

void PointCloudCanvas::mouseMoveEvent(QMouseEvent* e)
{
    if (!m_hasCamera)
        return;
    // 3D 图形拖拽（角点/整体平移）：相机不动
    if (m_dragShape3D >= 0 && m_dragShape3D < static_cast<int>(m_shapes3D.size()))
    {
        auto* g = m_shapes3D[m_dragShape3D];
        const float yawRad = m_yaw * 3.14159265358979f / 180.0f;
        const float pitchRad = m_pitch * 3.14159265358979f / 180.0f;
        const QVector3D forward = QVector3D(-std::cos(pitchRad) * std::cos(yawRad),
                                            -std::cos(pitchRad) * std::sin(yawRad), -std::sin(pitchRad));
        QVector3D hit;
        if (unprojectToPlane(e->pos(), m_dragPlanePoint, forward, hit))
        {
            if (m_dragHandle3D >= 0)
            {
                g->moveHandle(m_dragHandle3D, hit.x(), hit.y(), hit.z());
            }
            else
            {
                const QVector3D d = hit - m_dragLastHit;
                g->translate(d.x(), d.y(), d.z());
                m_dragLastHit = hit;
            }
            update();
            emit shape3DEdited(m_dragShape3D);
        }
        m_lastMousePos = e->pos();
        e->accept();
        return;
    }
    const QPoint delta = e->pos() - m_lastMousePos;
    m_lastMousePos = e->pos();

    if (m_orbiting)
    {
        m_yaw -= delta.x() * 0.4f;
        m_pitch = std::clamp(m_pitch + delta.y() * 0.4f, -89.0f, 89.0f);
        update();
    }
    else if (m_panning)
    {
        const float yawRad = m_yaw * 3.14159265358979f / 180.0f;
        const float pitchRad = m_pitch * 3.14159265358979f / 180.0f;
        const QVector3D eyeDir(std::cos(pitchRad) * std::cos(yawRad),
                               std::cos(pitchRad) * std::sin(yawRad),
                               std::sin(pitchRad));
        const QVector3D forward = -eyeDir;
        QVector3D right = QVector3D::crossProduct(forward, QVector3D(0, 0, 1));
        if (right.lengthSquared() < 1e-8f)
            right = QVector3D(1, 0, 0);
        right.normalize();
        const QVector3D up = QVector3D::crossProduct(right, forward).normalized();
        const float scale = m_distance * 0.0016f;
        m_target -= right * (delta.x() * scale);
        m_target += up * (delta.y() * scale);
        update();
    }
    e->accept();
}

void PointCloudCanvas::mouseReleaseEvent(QMouseEvent* e)
{
    if (m_dragShape3D >= 0)
    {
        const int idx = m_dragShape3D;
        m_dragShape3D = -1;
        m_dragHandle3D = -1;
        emit shape3DEdited(idx);
        e->accept();
        return;
    }
    m_orbiting = false;
    m_panning = false;
    e->accept();
}

void PointCloudCanvas::wheelEvent(QWheelEvent* e)
{
    if (!m_hasCamera)
        return;
    const float steps = e->angleDelta().y() / 120.0f;
    m_distance = std::clamp(m_distance * std::pow(0.85f, steps),
                            std::max(1e-4f, m_radius * 0.02f), m_radius * 200.0f);
    update();
    e->accept();
}

void PointCloudCanvas::mouseDoubleClickEvent(QMouseEvent* e)
{
    resetView();
    e->accept();
}
