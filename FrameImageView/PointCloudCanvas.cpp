#include "PointCloudCanvas.h"

#include <QMouseEvent>
#include <QMatrix4x4>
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
    if (m_pointCount <= 0 && m_graphics.isEmpty())
        return;
    if (!m_program.isLinked())
        return;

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

    QMatrix4x4 view;
    view.lookAt(eye, m_target, up);

    QMatrix4x4 proj;
    proj.perspective(45.0f, aspect, std::max(1e-4f, m_distance * 0.001f),
                     m_distance * 10.0f + m_radius * 20.0f);

    QMatrix4x4 mvp = proj * view;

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
}

void PointCloudCanvas::mousePressEvent(QMouseEvent* e)
{
    m_lastMousePos = e->pos();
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
