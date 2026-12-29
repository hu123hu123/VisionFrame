#include "PointCloudCanvas.h"

#include <QAction>
#include <QApplication>
#include <QMouseEvent>
#include <QMenu>
#include <QMatrix4x4>
#include <QPainter>
#include <QSurfaceFormat>
#include <QVector4D>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <utility>

#ifdef VF_VIEW_HAS_PCL
#include "PointCloudMesher.h"
#endif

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

struct GridKey3
{
    int x, y, z;
    bool operator==(const GridKey3& o) const noexcept
    {
        return x == o.x && y == o.y && z == o.z;
    }
};
struct GridKey3Hash
{
    size_t operator()(const GridKey3& k) const noexcept
    {
        uint64_t h = static_cast<uint64_t>(static_cast<uint32_t>(k.x)) * 73856093ULL;
        h ^= static_cast<uint64_t>(static_cast<uint32_t>(k.y)) * 19349663ULL;
        h ^= static_cast<uint64_t>(static_cast<uint32_t>(k.z)) * 83492791ULL;
        return static_cast<size_t>(h);
    }
};

// 对称 3x3 矩阵 Jacobi 特征分解：eval=特征值，evec 的列向量为对应单位特征向量
void eigenSym3(double a[3][3], double eval[3], double evec[3][3])
{
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            evec[i][j] = (i == j) ? 1.0 : 0.0;

    for (int iter = 0; iter < 32; ++iter)
    {
        int p = 0, q = 1;
        double maxOff = std::fabs(a[0][1]);
        if (std::fabs(a[0][2]) > maxOff) { maxOff = std::fabs(a[0][2]); p = 0; q = 2; }
        if (std::fabs(a[1][2]) > maxOff) { maxOff = std::fabs(a[1][2]); p = 1; q = 2; }
        const double scale = std::fabs(a[0][0]) + std::fabs(a[1][1]) + std::fabs(a[2][2]) + 1e-30;
        if (maxOff < 1e-12 * scale)
            break;

        const double app = a[p][p], aqq = a[q][q], apq = a[p][q];
        const double theta = 0.5 * std::atan2(2.0 * apq, aqq - app);
        const double c = std::cos(theta), s = std::sin(theta);
        double J[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
        J[p][p] = c; J[q][q] = c; J[p][q] = s; J[q][p] = -s;

        double tmp[3][3];
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                tmp[i][j] = a[i][0] * J[0][j] + a[i][1] * J[1][j] + a[i][2] * J[2][j];
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                a[i][j] = J[0][i] * tmp[0][j] + J[1][i] * tmp[1][j] + J[2][i] * tmp[2][j];

        double V2[3][3];
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                V2[i][j] = evec[i][0] * J[0][j] + evec[i][1] * J[1][j] + evec[i][2] * J[2][j];
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                evec[i][j] = V2[i][j];
    }
    eval[0] = a[0][0];
    eval[1] = a[1][1];
    eval[2] = a[2][2];
}
} // namespace

PointCloudCanvas::DisplayPrefs& PointCloudCanvas::displayPrefs()
{
    static DisplayPrefs s;
    return s;
}

void PointCloudCanvas::applyDisplayPrefs(const DisplayPrefs& prefs)
{
    displayPrefs() = prefs;
    const auto widgets = QApplication::allWidgets();
    for (QWidget* w : widgets)
    {
        auto* c = qobject_cast<PointCloudCanvas*>(w);
        if (!c)
            continue;
        c->m_colorMode = prefs.colorMode;
        c->m_colorLow = prefs.colorLow;
        c->m_colorHigh = prefs.colorHigh;
        c->m_displayMode = prefs.displayMode;
        c->m_lodThreshold = prefs.lodThreshold;
        c->m_pointSize = prefs.pointSize;
        c->m_showResult3D = prefs.showResult3D;
        if (c->m_cloud && !c->m_cloud->empty())
        {
            c->updateVertexColors();
            c->rebuildFaceData();
            c->m_uploadPending = true;
        }
        c->update();
    }
}

PointCloudCanvas::PointCloudCanvas(QWidget* parent)
    : QOpenGLWidget(parent)
{
    // 沿用界面显示设置（颜色/色带/显示方式/点大小/LOD/显示结果）
    {
        const DisplayPrefs& p = displayPrefs();
        m_colorMode = p.colorMode;
        m_colorLow = p.colorLow;
        m_colorHigh = p.colorHigh;
        m_displayMode = p.displayMode;
        m_lodThreshold = p.lodThreshold;
        m_pointSize = p.pointSize;
        m_showResult3D = p.showResult3D;
    }
    setMinimumSize(120, 100);
    setFocusPolicy(Qt::StrongFocus);
    // 4x MSAA：表面轮廓与棱边抗锯齿，接近 VisionPro 3D 查看器的平滑边缘观感
    QSurfaceFormat fmt = format();
    if (fmt.samples() < 4)
    {
        fmt.setSamples(4);
        setFormat(fmt);
    }
}

PointCloudCanvas::~PointCloudCanvas()
{
    if (m_glReady)
    {
        makeCurrent();
        m_vbo.destroy();
        m_vao.destroy();
        m_faceVbo.destroy();
        m_faceVao.destroy();
        m_overlayVbo.destroy();
        m_overlayVao.destroy();
        m_program.removeAllShaders();
        m_surfaceProgram.removeAllShaders();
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
        m_surfaceVerts.clear();
        m_faceData.clear();
        m_faceVertexCount = 0;
        m_faceDirty = true;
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

void PointCloudCanvas::setViewAxis(int axis)
{
    if (!m_hasCamera)
        return;
    switch (axis)
    {
    case 0:  m_yaw = 0.0f;   m_pitch = 0.0f;  break; // 垂直于 X 轴显示（沿 X 轴观察 YZ 平面）
    case 1:  m_yaw = 90.0f;  m_pitch = 0.0f;  break; // 垂直于 Y 轴显示（沿 Y 轴观察 XZ 平面）
    default: m_yaw = 0.0f;   m_pitch = 90.0f; break; // 垂直于 Z 轴显示（沿 Z 轴俯视 XY 平面）
    }
    update();
}

void PointCloudCanvas::setColorMode(int mode)
{
    if (m_colorMode == mode)
        return;
    m_colorMode = mode;
    if (m_cloud && !m_cloud->empty())
    {
        updateVertexColors();
        rebuildFaceData();
        m_uploadPending = true;
    }
    update();
}

void PointCloudCanvas::setColorRange(double low, double high)
{
    low = std::clamp(low, 0.0, 1.0);
    high = std::clamp(high, 0.0, 1.0);
    if (low > high)
        std::swap(low, high);
    if (high - low < 0.02)
    {
        // 保证最小色带宽度，避免除零与颜色被压缩到单点
        const double mid = (low + high) * 0.5;
        low = std::clamp(mid - 0.01, 0.0, 0.98);
        high = low + 0.02;
    }
    if (std::abs(low - m_colorLow) < 1e-9 && std::abs(high - m_colorHigh) < 1e-9)
        return;
    m_colorLow = low;
    m_colorHigh = high;
    if (m_cloud && !m_cloud->empty())
    {
        updateVertexColors();
        rebuildFaceData();
        m_uploadPending = true;
    }
    update();
}

void PointCloudCanvas::setDisplayMode(int mode)
{
    mode = std::clamp(mode, static_cast<int>(AutoLOD), static_cast<int>(PointsOnly));
    if (m_displayMode == mode)
        return;
    m_displayMode = mode;
    update();
}

void PointCloudCanvas::setLodThreshold(float ratio)
{
    ratio = std::clamp(ratio, 0.3f, 5.0f);
    if (std::abs(m_lodThreshold - ratio) < 1e-6f)
        return;
    m_lodThreshold = ratio;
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
    m_surfaceVerts.clear();
    if (!m_cloud || m_cloud->empty())
    {
        m_zMin = m_zMax = 0.0;
        rebuildFaceData();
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
    m_zMin = zmin;
    m_zMax = zmax;

    m_vertices.resize(static_cast<int>(n * 6));
    float* dst = m_vertices.data();
    for (size_t i = 0; i < n; ++i)
    {
        *dst++ = m_cloud->x(i);
        *dst++ = m_cloud->y(i);
        *dst++ = m_cloud->z(i);
        *dst++ = 0.0f;
        *dst++ = 0.0f;
        *dst++ = 0.0f;
    }
    m_pointCount = static_cast<int>(n);
    updateVertexColors();
    buildSurfaceMesh();
    rebuildFaceData();
    m_uploadPending = true;
}

void PointCloudCanvas::updateVertexColors()
{
    if (!m_cloud || m_cloud->empty() || m_pointCount <= 0)
        return;
    const size_t n = m_cloud->size();
    const double zspan = std::max(1e-12, m_zMax - m_zMin);
    const double lo = m_colorLow;
    const double hi = std::max(1e-9, m_colorHigh - m_colorLow);
    const bool useRgb = m_colorMode == SourceColor && m_cloud->hasRgb();
    float* dst = m_vertices.data();
    for (size_t i = 0; i < n; ++i)
    {
        float r = 0.62f, g = 0.86f, b = 0.98f;
        if (useRgb)
        {
            r = m_cloud->rgb[i * 3 + 0] / 255.0f;
            g = m_cloud->rgb[i * 3 + 1] / 255.0f;
            b = m_cloud->rgb[i * 3 + 2] / 255.0f;
        }
        else if (m_colorMode == HeightColor || m_colorMode == SourceColor)
        {
            // 无原始颜色的点云在「原始颜色」模式下回退为高度色带
            const double t = ((m_cloud->z(i) - m_zMin) / zspan - lo) / hi;
            jetColor(t, r, g, b);
        }
        dst[i * 6 + 3] = r;
        dst[i * 6 + 4] = g;
        dst[i * 6 + 5] = b;
    }
}

#ifdef VF_VIEW_HAS_PCL
void PointCloudCanvas::buildSurfaceMeshPCL()
{
    const size_t n = m_cloud->size();
    if (n < 3)
        return;

    std::vector<float> xyz(n * 3);
    for (size_t i = 0; i < n; ++i)
    {
        xyz[i * 3 + 0] = static_cast<float>(m_cloud->x(i));
        xyz[i * 3 + 1] = static_cast<float>(m_cloud->y(i));
        xyz[i * 3 + 2] = static_cast<float>(m_cloud->z(i));
    }

    // 共享顶点三角网格：无面片重叠 -> 无 z-fighting（深色覆盖上层色）、无边界四边形外伸毛刺
    std::vector<unsigned char> rgbIn;
    const std::vector<unsigned char>* rgbPtr = nullptr;
    if (m_cloud->hasRgb())
    {
        rgbIn.resize(n * 3);
        for (size_t i = 0; i < n; ++i)
        {
            rgbIn[i * 3 + 0] = static_cast<unsigned char>(std::clamp(static_cast<int>(m_cloud->rgb[i * 3 + 0]), 0, 255));
            rgbIn[i * 3 + 1] = static_cast<unsigned char>(std::clamp(static_cast<int>(m_cloud->rgb[i * 3 + 1]), 0, 255));
            rgbIn[i * 3 + 2] = static_cast<unsigned char>(std::clamp(static_cast<int>(m_cloud->rgb[i * 3 + 2]), 0, 255));
        }
        rgbPtr = &rgbIn;
    }
    vf::TriMeshData mesh;
    if (!vf::triangulatePointCloud(xyz, mesh, rgbPtr))
        return;
    const size_t vn = mesh.vertices.size() / 3;
    const size_t ic = mesh.indices.size();
    if (vn < 3 || ic < 3)
        return;

    std::vector<QVector3D> vpos(vn);
    for (size_t i = 0; i < vn; ++i)
        vpos[i] = QVector3D(mesh.vertices[i * 3 + 0], mesh.vertices[i * 3 + 1], mesh.vertices[i * 3 + 2]);

    // 面积加权顶点法向：共顶点 -> 着色连续平滑；棱边处法向变化仍形成面间明暗分界
    std::vector<QVector3D> vnorm(vn, QVector3D(0, 0, 0));
    for (size_t t = 0; t + 2 < ic; t += 3)
    {
        const unsigned int a = mesh.indices[t + 0];
        const unsigned int b = mesh.indices[t + 1];
        const unsigned int c = mesh.indices[t + 2];
        if (a >= vn || b >= vn || c >= vn)
            continue;
        const QVector3D gn = QVector3D::crossProduct(vpos[b] - vpos[a], vpos[c] - vpos[a]);
        if (gn.lengthSquared() < 1e-24f)
            continue;
        vnorm[a] += gn;
        vnorm[b] += gn;
        vnorm[c] += gn;
    }

    // 法向归一化 + 保边平滑：面内顶点法向沿相邻顶点平均，消除网格噪声带来的明暗斑驳；
    // 棱边两侧法向夹角大不混合，面与面之间的明暗分界保持清晰（棱角分明）。
    for (size_t i = 0; i < vn; ++i)
    {
        if (vnorm[i].lengthSquared() > 1e-24f)
            vnorm[i].normalize();
        else
            vnorm[i] = QVector3D(0, 0, 1);
    }
    {
        std::vector<std::vector<unsigned int>> adj(vn);
        for (size_t t = 0; t + 2 < ic; t += 3)
        {
            const unsigned int a = mesh.indices[t + 0];
            const unsigned int b = mesh.indices[t + 1];
            const unsigned int c = mesh.indices[t + 2];
            if (a >= vn || b >= vn || c >= vn)
                continue;
            adj[a].push_back(b);
            adj[a].push_back(c);
            adj[b].push_back(a);
            adj[b].push_back(c);
            adj[c].push_back(a);
            adj[c].push_back(b);
        }
        const float keepCos = 0.86f;
        std::vector<QVector3D> next(vn);
        for (int pass = 0; pass < 2; ++pass)
        {
            for (size_t i = 0; i < vn; ++i)
            {
                QVector3D acc = vnorm[i];
                for (unsigned int j : adj[i])
                {
                    if (QVector3D::dotProduct(vnorm[i], vnorm[j]) >= keepCos)
                        acc += vnorm[j];
                }
                const float len2 = acc.lengthSquared();
                next[i] = len2 > 1e-12f ? acc / std::sqrt(len2) : vnorm[i];
            }
            vnorm.swap(next);
        }
    }

    // 底色（原始色由网格顶点颜色映射给出；高度色在 rebuildFaceData 里按顶点 Z 计算）
    const bool hasRgb = m_cloud->hasRgb() && (mesh.colors.size() == vn * 3 || vn == n);
    std::vector<float> vr(vn, 0.62f), vg(vn, 0.86f), vb(vn, 0.98f);
    if (hasRgb)
    {
        for (size_t i = 0; i < vn; ++i)
        {
            if (mesh.colors.size() == vn * 3)
            {
                vr[i] = mesh.colors[i * 3 + 0] / 255.0f;
                vg[i] = mesh.colors[i * 3 + 1] / 255.0f;
                vb[i] = mesh.colors[i * 3 + 2] / 255.0f;
            }
            else
            {
                vr[i] = m_cloud->rgb[i * 3 + 0] / 255.0f;
                vg[i] = m_cloud->rgb[i * 3 + 1] / 255.0f;
                vb[i] = m_cloud->rgb[i * 3 + 2] / 255.0f;
            }
        }
    }

    // 顶点法向平滑已完成；光照改为在片元着色器中逐像素计算（Blinn-Phong），
    // 大三角面内部也有连续的高光/明暗变化，接近 VisionPro 的表面质感。
    m_surfaceVerts.reserve(ic);
    for (size_t t = 0; t < ic; ++t)
    {
        const unsigned int idx = mesh.indices[t];
        if (idx >= vn)
            continue;
        SurfaceVert sv;
        sv.pos = vpos[idx];
        sv.normal = vnorm[idx];
        sv.r = vr[idx];
        sv.g = vg[idx];
        sv.b = vb[idx];
        m_surfaceVerts.push_back(sv);
    }
}
#endif

void PointCloudCanvas::buildSurfaceMesh()
{
    // 由点云重建表面面片（类 VisionPro 3D 查看器的表面显示）：
    // 1) 3D 栅格哈希找局部邻域，PCA 估计局部表面法向；
    // 2) 将点投影到邻域拟合平面上（MLS 平滑），去除测点法向噪声，同一平面恢复为平整一片；
    // 3) 在局部切平面内按最近邻方向生成与点距同尺度的方形面片，任意朝向的表面（含竖直面、
    //    斜面、曲面）都能连续铺满；法向用于明暗着色，高度色带随顶点坐标连续插值。
    m_surfaceVerts.clear();
    if (!m_cloud || m_cloud->size() < 3)
        return;

#ifdef VF_VIEW_HAS_PCL
    // PCL 贪婪投影三角化：共享顶点三角网格，无面片重叠 -> 无 z-fighting（颜色被深色盖掉）、
    // 无边界四边形外伸毛刺；顶点法向由网格面法向平滑得到，着色连续柔和。
    buildSurfaceMeshPCL();
    if (!m_surfaceVerts.empty())
        return;
#endif

    const size_t n = m_cloud->size();
    double mn[3] = { 1e300, 1e300, 1e300 };
    double mx[3] = { -1e300, -1e300, -1e300 };
    for (size_t i = 0; i < n; ++i)
    {
        const double p[3] = { m_cloud->x(i), m_cloud->y(i), m_cloud->z(i) };
        for (int k = 0; k < 3; ++k)
        {
            mn[k] = std::min(mn[k], p[k]);
            mx[k] = std::max(mx[k], p[k]);
        }
    }
    const double ext[3] = { mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2] };
    const double maxExt = std::max(ext[0], std::max(ext[1], ext[2]));
    if (maxExt < 1e-9)
        return;

    const double base = std::max(1e-9, maxExt / std::sqrt(static_cast<double>(n)));
    const double cellSize = base;

    std::unordered_map<GridKey3, std::vector<int>, GridKey3Hash> grid;
    grid.reserve(n * 2);
    std::vector<GridKey3> keys(n);
    for (size_t i = 0; i < n; ++i)
    {
        const GridKey3 key{
            static_cast<int>(std::floor((m_cloud->x(i) - mn[0]) / cellSize)),
            static_cast<int>(std::floor((m_cloud->y(i) - mn[1]) / cellSize)),
            static_cast<int>(std::floor((m_cloud->z(i) - mn[2]) / cellSize)) };
        keys[i] = key;
        grid[key].push_back(static_cast<int>(i));
    }

    const int kNeighbors = 12; // 参与 PCA / 平滑的最近邻数（不含自身）
    const bool hasRgb = m_cloud->hasRgb();

    m_surfaceVerts.reserve(n * 6);

    struct NB { double d2; int idx; };
    std::vector<NB> cand;
    std::vector<NB> nbrs;
    cand.reserve(256);
    nbrs.reserve(32);

    // 每个有效点保存一份局部表面节点，第二遍做平面内法向平滑后再生成面片
    struct SurfNode
    {
        bool valid{ false };
        double sx{ 0 }, sy{ 0 }, sz{ 0 }; // MLS 平滑后的中心
        double nx{ 0 }, ny{ 0 }, nz{ 0 }; // 原始 PCA 法向
        double snx{ 0 }, sny{ 0 }, snz{ 0 }; // 平面内平滑法向（用于着色）
        double t0x{ 0 }, t0y{ 0 }, t0z{ 0 };
        double t1x{ 0 }, t1y{ 0 }, t1z{ 0 };
        double half{ 0 };
        float r{ 0 }, g{ 0 }, b{ 0 };
        int nb[32];
        int nbCount{ 0 };
    };
    std::vector<SurfNode> nodes(n);

    for (size_t i = 0; i < n; ++i)
    {
        const double px = m_cloud->x(i), py = m_cloud->y(i), pz = m_cloud->z(i);
        const GridKey3 k0 = keys[i];

        // 局部邻域：先搜 3x3x3 格，点数不够再扩到 5x5x5
        nbrs.clear();
        for (int radius = 1; radius <= 2; ++radius)
        {
            cand.clear();
            for (int dx = -radius; dx <= radius; ++dx)
                for (int dy = -radius; dy <= radius; ++dy)
                    for (int dz = -radius; dz <= radius; ++dz)
                    {
                        const auto it = grid.find(GridKey3{ k0.x + dx, k0.y + dy, k0.z + dz });
                        if (it == grid.end())
                            continue;
                        for (int j : it->second)
                        {
                            if (j == static_cast<int>(i))
                                continue;
                            const double qx = m_cloud->x(j) - px;
                            const double qy = m_cloud->y(j) - py;
                            const double qz = m_cloud->z(j) - pz;
                            cand.push_back({ qx * qx + qy * qy + qz * qz, j });
                        }
                    }
            if (!cand.empty())
            {
                const size_t keep = std::min<size_t>(cand.size(), static_cast<size_t>(kNeighbors));
                if (cand.size() > keep)
                    std::nth_element(cand.begin(), cand.begin() + keep, cand.end(),
                                     [](const NB& a, const NB& b) { return a.d2 < b.d2; });
                nbrs.assign(cand.begin(), cand.begin() + keep);
                std::sort(nbrs.begin(), nbrs.end(),
                          [](const NB& a, const NB& b) { return a.d2 < b.d2; });
            }
            if (nbrs.size() >= 6)
                break;
        }
        if (nbrs.size() < 3)
            continue; // 孤立点不生成面片

        // 邻域质心与协方差（含自身）
        const int m = static_cast<int>(nbrs.size());
        double cx = px, cy = py, cz = pz;
        for (const NB& nb : nbrs)
        {
            cx += m_cloud->x(nb.idx);
            cy += m_cloud->y(nb.idx);
            cz += m_cloud->z(nb.idx);
        }
        const double inv = 1.0 / static_cast<double>(m + 1);
        cx *= inv; cy *= inv; cz *= inv;

        double cov[3][3] = { { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 } };
        auto accum = [&](double x, double y, double z) {
            const double a = x - cx, b = y - cy, c = z - cz;
            cov[0][0] += a * a; cov[0][1] += a * b; cov[0][2] += a * c;
            cov[1][1] += b * b; cov[1][2] += b * c;
            cov[2][2] += c * c;
        };
        accum(px, py, pz);
        for (const NB& nb : nbrs)
            accum(m_cloud->x(nb.idx), m_cloud->y(nb.idx), m_cloud->z(nb.idx));
        cov[1][0] = cov[0][1];
        cov[2][0] = cov[0][2];
        cov[2][1] = cov[1][2];

        double eval[3];
        double evec[3][3];
        eigenSym3(cov, eval, evec);
        int minIdx = 0;
        if (eval[1] < eval[minIdx]) minIdx = 1;
        if (eval[2] < eval[minIdx]) minIdx = 2;
        double nx = evec[0][minIdx], ny = evec[1][minIdx], nz = evec[2][minIdx];
        const double nlen = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (nlen < 1e-12)
            continue;
        nx /= nlen; ny /= nlen; nz /= nlen;

        // MLS 平滑：把点投影到邻域拟合平面上（去掉法向噪声，保留切向真实形状）
        const double off = (px - cx) * nx + (py - cy) * ny + (pz - cz) * nz;
        const double sx = px - off * nx;
        const double sy = py - off * ny;
        const double sz = pz - off * nz;

        // 切平面基：取最近邻方向在切平面上的投影作为 t0，同一平面上方向一致
        const int j0 = nbrs.front().idx;
        double tx = m_cloud->x(j0) - px;
        double ty = m_cloud->y(j0) - py;
        double tz = m_cloud->z(j0) - pz;
        const double tn = tx * nx + ty * ny + tz * nz;
        tx -= tn * nx; ty -= tn * ny; tz -= tn * nz;
        double tlen = std::sqrt(tx * tx + ty * ty + tz * tz);
        if (tlen < 1e-9)
        {
            // 退化：用与法向最不平行的坐标轴叉乘出切向
            const double ax = std::fabs(nx) < 0.9 ? 1.0 : 0.0;
            const double ay = (ax == 0.0 && std::fabs(ny) < 0.9) ? 1.0 : 0.0;
            const double az = (ax == 0.0 && ay == 0.0) ? 1.0 : 0.0;
            tx = ny * az - nz * ay;
            ty = nz * ax - nx * az;
            tz = nx * ay - ny * ax;
            tlen = std::sqrt(tx * tx + ty * ty + tz * tz);
        }
        if (tlen < 1e-12)
            continue;
        tx /= tlen; ty /= tlen; tz /= tlen;
        double ux = ny * tz - nz * ty;
        double uy = nz * tx - nx * tz;
        double uz = nx * ty - ny * tx;
        const double ulen = std::sqrt(ux * ux + uy * uy + uz * uz);
        if (ulen < 1e-12)
            continue;
        ux /= ulen; uy /= ulen; uz /= ulen;

        // 面片边长按局部点距（第 4 近邻）确定，略大于点距以互相搭接，不露缝
        const size_t d4i = std::min<size_t>(nbrs.size() - 1, 3);
        const double d4 = std::sqrt(nbrs[d4i].d2);
        double half = 0.60 * d4;
        half = std::clamp(half, base * 0.2, base * 6.0);
        if (half < 1e-12)
            continue;

        SurfNode& nd = nodes[i];
        nd.valid = true;
        nd.sx = sx; nd.sy = sy; nd.sz = sz;
        nd.nx = nx; nd.ny = ny; nd.nz = nz;
        nd.t0x = tx; nd.t0y = ty; nd.t0z = tz;
        nd.t1x = ux; nd.t1y = uy; nd.t1z = uz;
        nd.half = half;
        if (hasRgb)
        {
            nd.r = m_cloud->rgb[i * 3 + 0] / 255.0f;
            nd.g = m_cloud->rgb[i * 3 + 1] / 255.0f;
            nd.b = m_cloud->rgb[i * 3 + 2] / 255.0f;
        }
        nd.nbCount = std::min<int>(static_cast<int>(nbrs.size()), 32);
        for (int k = 0; k < nd.nbCount; ++k)
            nd.nb[k] = nbrs[k].idx;
    }

    // 平面内平滑法向：只合并朝向相近的邻域法向（|n·n| >= 0.86），跨棱边/拐角不混合。
    // 作用：同一平面内各面片明暗连续、消除面片棋盘格与亮边；棱边两侧法向仍突变，
    // 因此热力色带同色时也能靠光照明暗分辨正六面体的各个面（不再呈“透明”状）。
    for (size_t i = 0; i < n; ++i)
    {
        SurfNode& nd = nodes[i];
        if (!nd.valid)
            continue;
        const double ax = nd.nx, ay = nd.ny, az = nd.nz;
        double sx = ax, sy = ay, sz = az;
        for (int k = 0; k < nd.nbCount; ++k)
        {
            const SurfNode& o = nodes[nd.nb[k]];
            if (!o.valid)
                continue;
            const double d = ax * o.nx + ay * o.ny + az * o.nz;
            if (std::fabs(d) < 0.86)
                continue;
            const double w = 0.6 * (d < 0.0 ? -1.0 : 1.0);
            sx += w * o.nx; sy += w * o.ny; sz += w * o.nz;
        }
        const double len = std::sqrt(sx * sx + sy * sy + sz * sz);
        if (len < 1e-12)
        {
            nd.snx = ax; nd.sny = ay; nd.snz = az;
        }
        else
        {
            nd.snx = sx / len; nd.sny = sy / len; nd.snz = sz / len;
        }
    }

    // 生成面片：法向交给片元着色器做双面 Blinn-Phong 光照。
    for (size_t i = 0; i < n; ++i)
    {
        const SurfNode& nd = nodes[i];
        if (!nd.valid)
            continue;
        const float fh = static_cast<float>(nd.half);
        const QVector3D sp(static_cast<float>(nd.sx), static_cast<float>(nd.sy), static_cast<float>(nd.sz));
        const QVector3D t0(static_cast<float>(nd.t0x), static_cast<float>(nd.t0y), static_cast<float>(nd.t0z));
        const QVector3D t1(static_cast<float>(nd.t1x), static_cast<float>(nd.t1y), static_cast<float>(nd.t1z));
        const QVector3D c0 = sp - t0 * fh - t1 * fh;
        const QVector3D c1 = sp + t0 * fh - t1 * fh;
        const QVector3D c2 = sp + t0 * fh + t1 * fh;
        const QVector3D c3 = sp - t0 * fh + t1 * fh;

        auto pushVert = [&](const QVector3D& q) {
            SurfaceVert sv;
            sv.pos = q;
            sv.normal = QVector3D(static_cast<float>(nd.snx), static_cast<float>(nd.sny),
                                  static_cast<float>(nd.snz));
            sv.r = nd.r;
            sv.g = nd.g;
            sv.b = nd.b;
            m_surfaceVerts.push_back(sv);
        };
        pushVert(c0); pushVert(c1); pushVert(c2);
        pushVert(c0); pushVert(c2); pushVert(c3);
    }
}

void PointCloudCanvas::rebuildFaceData()
{
    m_faceData.clear();
    m_faceVertexCount = static_cast<int>(m_surfaceVerts.size());
    if (m_surfaceVerts.empty())
    {
        m_faceDirty = true;
        return;
    }
    const double zspan = std::max(1e-12, m_zMax - m_zMin);
    const double lo = m_colorLow;
    const double hi = std::max(1e-9, m_colorHigh - m_colorLow);
    const bool useRgb = m_colorMode == SourceColor && m_cloud && m_cloud->hasRgb();
    m_faceData.reserve(m_faceVertexCount * 9);
    for (const SurfaceVert& v : m_surfaceVerts)
    {
        float r = 0.62f, g = 0.86f, b = 0.98f;
        if (useRgb)
        {
            r = v.r;
            g = v.g;
            b = v.b;
        }
        else if (m_colorMode == HeightColor || m_colorMode == SourceColor)
        {
            const double t = ((v.pos.z() - m_zMin) / zspan - lo) / hi;
            jetColor(t, r, g, b);
        }
        m_faceData << v.pos.x() << v.pos.y() << v.pos.z()
                   << r << g << b
                   << v.normal.x() << v.normal.y() << v.normal.z();
    }
    m_faceDirty = true;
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
        uniform float uAlpha;
        varying vec3 vColor;
        void main()
        {
            gl_FragColor = vec4(vColor, uAlpha);
        }
    )";
    m_program.addShaderFromSourceCode(QOpenGLShader::Vertex, vs);
    m_program.addShaderFromSourceCode(QOpenGLShader::Fragment, fs);
    m_program.bindAttributeLocation("aPos", 0);
    m_program.bindAttributeLocation("aColor", 1);
    m_program.link();

    // 表面专用着色器：逐片元双面 Blinn-Phong（环境 + 漫反射 + 高光），
    // 贴近 VisionPro 表面显示的柔和明暗与高光质感。
    const char* svs = R"(
        #version 120
        attribute vec3 aPos;
        attribute vec3 aColor;
        attribute vec3 aNormal;
        uniform mat4 uMvp;
        varying vec3 vColor;
        varying vec3 vNormal;
        varying vec3 vWorldPos;
        void main()
        {
            vColor = aColor;
            vNormal = aNormal;
            vWorldPos = aPos;
            gl_Position = uMvp * vec4(aPos, 1.0);
        }
    )";
    const char* sfs = R"(
        #version 120
        uniform float uAlpha;
        uniform vec3 uEye;
        varying vec3 vColor;
        varying vec3 vNormal;
        varying vec3 vWorldPos;
        void main()
        {
            vec3 N = normalize(vNormal);
            vec3 V = normalize(uEye - vWorldPos);
            if (dot(N, V) < 0.0)
                N = -N;
            vec3 L = normalize(vec3(0.36, 0.44, 0.82));
            vec3 H = normalize(L + V);
            float diff = abs(dot(N, L));
            float spec = pow(max(dot(N, H), 0.0), 42.0);
            vec3 col = vColor * (0.38 + 0.62 * diff) + vec3(0.18) * spec;
            gl_FragColor = vec4(clamp(col, 0.0, 1.0), uAlpha);
        }
    )";
    m_surfaceProgram.addShaderFromSourceCode(QOpenGLShader::Vertex, svs);
    m_surfaceProgram.addShaderFromSourceCode(QOpenGLShader::Fragment, sfs);
    m_surfaceProgram.bindAttributeLocation("aPos", 0);
    m_surfaceProgram.bindAttributeLocation("aColor", 1);
    m_surfaceProgram.bindAttributeLocation("aNormal", 2);
    m_surfaceProgram.link();

    m_vao.create();
    m_vbo.create();
    m_vbo.setUsagePattern(QOpenGLBuffer::DynamicDraw);
    m_faceVao.create();
    m_faceVbo.create();
    m_faceVbo.setUsagePattern(QOpenGLBuffer::DynamicDraw);
    m_overlayVao.create();
    m_overlayVbo.create();
    m_overlayVbo.setUsagePattern(QOpenGLBuffer::DynamicDraw);
    m_glReady = true;
    m_uploadPending = true;
    m_faceDirty = true;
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

void PointCloudCanvas::uploadFaceIfNeeded()
{
    if (!m_glReady || !m_faceDirty)
        return;
    m_faceDirty = false;

    m_faceVao.bind();
    m_faceVbo.bind();
    if (m_faceVertexCount > 0)
        m_faceVbo.allocate(m_faceData.constData(), m_faceData.size() * static_cast<int>(sizeof(float)));
    const int stride = 9 * static_cast<int>(sizeof(float));
    m_surfaceProgram.enableAttributeArray(0);
    m_surfaceProgram.enableAttributeArray(1);
    m_surfaceProgram.enableAttributeArray(2);
    m_surfaceProgram.setAttributeBuffer(0, GL_FLOAT, 0, 3, stride);
    m_surfaceProgram.setAttributeBuffer(1, GL_FLOAT, 3 * static_cast<int>(sizeof(float)), 3, stride);
    m_surfaceProgram.setAttributeBuffer(2, GL_FLOAT, 6 * static_cast<int>(sizeof(float)), 3, stride);
    m_faceVbo.release();
    m_faceVao.release();
}

void PointCloudCanvas::paintGL()
{
    if (!m_glReady)
    {
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        return;
    }

    // 每帧开头复位 GL 状态：paintGL 末尾用 QPainter 画的 3D 图形叠加层 / 坐标轴会改动
    // 深度测试、深度掩码、混合、剪裁、视口等状态（Qt 的 2D 绘制不保证还原），
    // 若不复位，下一帧面片/点云会按绘制顺序相互覆盖（旋转时出现大块面片被吞掉/穿出）。
    const int fbw = std::max(1, static_cast<int>(std::lround(width() * devicePixelRatioF())));
    const int fbh = std::max(1, static_cast<int>(std::lround(height() * devicePixelRatioF())));
    glViewport(0, 0, fbw, fbh);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    uploadIfNeeded();
    uploadFaceIfNeeded();
    if (!m_program.isLinked())
        return;

    QMatrix4x4 view;
    QMatrix4x4 proj;
    computeCamera(view, proj);
    const QMatrix4x4 mvp = proj * view;

    m_program.bind();
    m_program.setUniformValue("uMvp", mvp);
    m_program.setUniformValue("uAlpha", 1.0f);

    // ---- 点云主体：远景面片（表面网格），放大到细节后切换为点 ----
    float faceAlpha = 0.0f;
    float pointAlpha = 1.0f;
    if (m_faceVertexCount > 0 && m_displayMode != PointsOnly)
    {
        if (m_displayMode == FacesOnly)
        {
            faceAlpha = 1.0f;
            pointAlpha = 0.0f;
        }
        else
        {
            const float radius = std::max(1e-6f, m_radius);
            const float ratio = m_distance / radius;
            const float hi = std::max(0.3f, m_lodThreshold);
            const float lo = hi * 0.6f;
            const float s = std::clamp((ratio - lo) / (hi - lo), 0.0f, 1.0f);
            faceAlpha = s;
            pointAlpha = 1.0f - s;
        }
    }

    if (faceAlpha > 0.01f && m_faceVertexCount > 0)
    {
        if (faceAlpha < 0.999f)
        {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(1.0f, 1.0f);
        const QVector3D eye = view.inverted().map(QVector3D(0.0f, 0.0f, 0.0f));
        m_surfaceProgram.bind();
        m_surfaceProgram.setUniformValue("uMvp", mvp);
        m_surfaceProgram.setUniformValue("uEye", eye);
        m_surfaceProgram.setUniformValue("uAlpha", faceAlpha);
        m_faceVao.bind();
        glDrawArrays(GL_TRIANGLES, 0, m_faceVertexCount);
        m_faceVao.release();
        m_program.bind();
        glDisable(GL_POLYGON_OFFSET_FILL);
        if (faceAlpha < 0.999f)
            glDisable(GL_BLEND);
    }

    if (pointAlpha > 0.01f && m_pointCount > 0)
    {
        if (pointAlpha < 0.999f)
        {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
        m_program.setUniformValue("uAlpha", pointAlpha);
        m_program.setUniformValue("uPointSize", static_cast<float>(m_pointSize) *
                                                 static_cast<float>(devicePixelRatioF()));
        m_vao.bind();
        glDrawArrays(GL_POINTS, 0, m_pointCount);
        m_vao.release();
        if (pointAlpha < 0.999f)
            glDisable(GL_BLEND);
    }
    m_program.setUniformValue("uAlpha", 1.0f);

    // 3D 图形半透明面：与点云共用深度缓冲（只测不写），点云被面前后遮挡时着色不同，
    // 便于判断点是否超出图形面；随后 QPainter 叠加层负责明亮的线框与手柄。
    if (!m_shapes3D.empty() || !m_results3D.empty())
    {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);

        const int stride = 6 * static_cast<int>(sizeof(float));
        auto drawShapeFaces = [&](const Frame3DGraphicBase* g, bool editable)
        {
            if (!g || !g->visible || (!m_showResult3D && !editable))
                return;
            std::vector<QVector3D> tris;
            collectFaceTris(g, tris);
            if (tris.size() < 3)
                return;
            const QColor col = shapeColorOf(g, editable);
            const float alpha = !editable ? 0.10f : (g->selected ? 0.30f : 0.17f);
            QVector<float> data;
            data.reserve(static_cast<int>(tris.size()) * 6);
            for (const QVector3D& v : tris)
            {
                data << v.x() << v.y() << v.z()
                     << static_cast<float>(col.redF()) << static_cast<float>(col.greenF())
                     << static_cast<float>(col.blueF());
            }
            m_program.setUniformValue("uAlpha", alpha);
            m_overlayVao.bind();
            m_overlayVbo.bind();
            m_overlayVbo.allocate(data.constData(), data.size() * static_cast<int>(sizeof(float)));
            m_program.enableAttributeArray(0);
            m_program.enableAttributeArray(1);
            m_program.setAttributeBuffer(0, GL_FLOAT, 0, 3, stride);
            m_program.setAttributeBuffer(1, GL_FLOAT, 3 * static_cast<int>(sizeof(float)), 3, stride);
            glDrawArrays(GL_TRIANGLES, 0, tris.size());
            m_overlayVbo.release();
            m_overlayVao.release();
        };

        for (const Frame3DGraphicBase* g : m_results3D)
            drawShapeFaces(g, false);
        for (const Frame3DGraphicBase* g : m_shapes3D)
            drawShapeFaces(g, true);

        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        m_program.setUniformValue("uAlpha", 1.0f);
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
    // 近远裁剪面收紧：点云尺度下深度范围越小，深度缓冲精度越高，
    // 面片与同位置点/相邻薄层不会相互穿插闪烁。
    const float zNear = std::max(1e-4f, m_distance * 0.01f);
    const float zFar = m_distance * 8.0f + m_radius * 12.0f;
    proj.perspective(45.0f, aspect, zNear, zFar);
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

void PointCloudCanvas::setShowResult3D(bool on)
{
    if (m_showResult3D == on)
        return;
    m_showResult3D = on;
    update();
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

void PointCloudCanvas::collectFaceTris(const Frame3DGraphicBase* g,
                                       std::vector<QVector3D>& tris) const
{
    if (!g)
        return;
    auto addQuad = [&tris](const QVector3D& a, const QVector3D& b,
                           const QVector3D& c, const QVector3D& d) {
        tris.push_back(a); tris.push_back(b); tris.push_back(c);
        tris.push_back(a); tris.push_back(c); tris.push_back(d);
    };
    const std::string tn = g->typeName();
    const double PI = 3.14159265358979323846;

    if (tn == "Box")
    {
        const auto* box = dynamic_cast<const Frame3DGraphicBox*>(g);
        if (!box)
            return;
        const auto c = box->corners();
        if (c.size() < 24)
            return;
        auto P = [&c](int i) {
            return QVector3D(static_cast<float>(c[i * 3]), static_cast<float>(c[i * 3 + 1]),
                             static_cast<float>(c[i * 3 + 2]));
        };
        // 角点索引位：bit0=X, bit1=Y, bit2=Z；六个面各取四角点
        static const int faces[6][4] = {
            { 0, 2, 6, 4 }, // X-
            { 1, 5, 7, 3 }, // X+
            { 0, 4, 5, 1 }, // Y-
            { 2, 3, 7, 6 }, // Y+
            { 0, 1, 3, 2 }, // Z-
            { 4, 6, 7, 5 }, // Z+
        };
        for (const auto& f : faces)
            addQuad(P(f[0]), P(f[1]), P(f[2]), P(f[3]));
    }
    else if (tn == "Rect")
    {
        const auto* rect = dynamic_cast<const Frame3DGraphicRect*>(g);
        const auto c = rect ? rect->corners() : std::vector<double>();
        if (c.size() < 12)
            return;
        auto P = [&c](int i) {
            return QVector3D(static_cast<float>(c[i * 3]), static_cast<float>(c[i * 3 + 1]),
                             static_cast<float>(c[i * 3 + 2]));
        };
        addQuad(P(0), P(1), P(2), P(3));
    }
    else if (tn == "LineCaliper3D")
    {
        const auto* cal = dynamic_cast<const Frame3DGraphicLineCaliper*>(g);
        if (!cal)
            return;
        const auto c = cal->corners();
        if (c.size() < 12)
            return;
        auto P = [&c](int i) {
            return QVector3D(static_cast<float>(c[i * 3]), static_cast<float>(c[i * 3 + 1]),
                             static_cast<float>(c[i * 3 + 2]));
        };
        // 搜索框矩形面（半透明，便于看清框内点云）
        addQuad(P(0), P(1), P(2), P(3));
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
        addQuad(c - u * s - v * s, c + u * s - v * s, c + u * s + v * s, c - u * s + v * s);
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
        const int n = 24;
        auto ring = [&](const QVector3D& c, double a) {
            return c + u * static_cast<float>(std::cos(a) * r) + v * static_cast<float>(std::sin(a) * r);
        };
        for (int i = 0; i < n; ++i)
        {
            const double a0 = 2.0 * PI * i / n, a1 = 2.0 * PI * (i + 1) / n;
            addQuad(ring(c0, a0), ring(c0, a1), ring(c1, a1), ring(c1, a0));
            // 两端端盖（扇形三角）
            tris.push_back(c0); tris.push_back(ring(c0, a1)); tris.push_back(ring(c0, a0));
            tris.push_back(c1); tris.push_back(ring(c1, a0)); tris.push_back(ring(c1, a1));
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

bool PointCloudCanvas::rotationGizmoScreen(const Frame3DGraphicBase* g, QPointF& center,
                                           QPointF tips[3], QVector3D axesWorld[3]) const
{
    if (!g || !m_hasCamera || m_distance <= 0.0f)
        return false;
    double c[3] = { 0, 0, 0 };
    double axes[9] = { 0 };
    if (!g->rotationFrame(c, axes))
        return false;
    const QVector3D cw(static_cast<float>(c[0]), static_cast<float>(c[1]), static_cast<float>(c[2]));
    const QMatrix4x4 vp = viewProjection();
    if (!projectWith(vp, cw, center))
        return false;

    // 屏幕手柄固定 64px 长：轴上取一小段世界长度投影得到屏幕方向，再统一拉到固定像素长度
    const float worldLen = std::max(m_radius * 0.35f, 1e-3f);
    const qreal screenLen = 64.0;
    for (int k = 0; k < 3; ++k)
    {
        axesWorld[k] = QVector3D(static_cast<float>(axes[k * 3]),
                                 static_cast<float>(axes[k * 3 + 1]),
                                 static_cast<float>(axes[k * 3 + 2]));
        if (axesWorld[k].lengthSquared() < 1e-12f)
            return false;
        axesWorld[k].normalize();
        QPointF p2;
        if (!projectWith(vp, cw + axesWorld[k] * worldLen, p2))
            return false;
        const QPointF d = p2 - center;
        const double dl = std::hypot(d.x(), d.y());
        if (dl < 1e-3)
            return false; // 轴几乎正对相机，屏幕投影退化
        tips[k] = center + d / dl * screenLen;
    }
    return true;
}

int PointCloudCanvas::hitRotationAxis3D(const QPointF& pos, int& axisIdx) const
{
    axisIdx = -1;
    if (!m_edit3D || m_sel3D < 0 || m_sel3D >= static_cast<int>(m_shapes3D.size()))
        return -1;
    const auto* g = m_shapes3D[m_sel3D];
    if (!g || !g->visible || g->readOnly)
        return -1;
    QPointF center, tips[3];
    QVector3D axes[3];
    if (!rotationGizmoScreen(g, center, tips, axes))
        return -1;

    // 只拾取轴的外侧 75%（靠中心处留给整体平移，避免抢占图形中心）
    int best = -1;
    double bestD = 9.0;
    for (int k = 0; k < 3; ++k)
    {
        const QPointF ab = tips[k] - center;
        const double len2 = ab.x() * ab.x() + ab.y() * ab.y();
        if (len2 < 1e-9)
            continue;
        double t = ((pos.x() - center.x()) * ab.x() + (pos.y() - center.y()) * ab.y()) / len2;
        t = std::clamp(t, 0.25, 1.0);
        const QPointF q = center + ab * t;
        if (QLineF(pos, q).length() <= bestD)
        {
            bestD = QLineF(pos, q).length();
            best = k;
        }
    }
    axisIdx = best;
    return best;
}

void PointCloudCanvas::paint3DOverlay(QPainter& p, const QMatrix4x4& proj, const QMatrix4x4& view)
{
    if (m_shapes3D.empty() && m_results3D.empty())
        return;
    const QMatrix4x4 mvp = proj * view;

    auto colorOf = [](const Frame3DGraphicBase* g, int idx, bool editable) {
        (void)idx;
        return shapeColorOf(g, editable);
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
                // 旋转轴手柄：选中时在旋转中心显示三条局部轴（X 红 / Y 绿 / Z 蓝），拖拽端点绕轴旋转
                if (!g->readOnly)
                {
                    QPointF rc, tips[3];
                    QVector3D axesW[3];
                    if (rotationGizmoScreen(g, rc, tips, axesW))
                    {
                        const QColor axisCol[3] = { QColor(0xff, 0x5a, 0x5a),
                                                    QColor(0x52, 0xd0, 0x6a),
                                                    QColor(0x4d, 0xa6, 0xff) };
                        const char* axisName[3] = { "X", "Y", "Z" };
                        QFont gzFont = p.font();
                        gzFont.setPixelSize(10);
                        gzFont.setBold(true);
                        p.setFont(gzFont);
                        for (int k = 0; k < 3; ++k)
                        {
                            const bool active = (k == m_dragRotAxis);
                            QPen ap(axisCol[k]);
                            ap.setWidthF(active ? 3.2 : 2.2);
                            p.setPen(ap);
                            p.setBrush(Qt::NoBrush);
                            p.drawLine(rc, tips[k]);
                            p.setBrush(axisCol[k]);
                            p.drawEllipse(tips[k], active ? 6.5 : 5.2, active ? 6.5 : 5.2);
                            p.setBrush(Qt::NoBrush);
                            const QPointF d = tips[k] - rc;
                            const double dl = std::hypot(d.x(), d.y());
                            const QPointF lp = dl > 1e-6 ? tips[k] + d / dl * 10.0 : tips[k];
                            p.setPen(axisCol[k]);
                            p.drawText(QRectF(lp.x() - 6, lp.y() - 7, 12, 14),
                                       Qt::AlignCenter, QString::fromLatin1(axisName[k]));
                        }
                        // 旋转中心标记
                        p.setPen(QPen(QColor(255, 255, 255, 170), 1.0));
                        p.setBrush(QColor(0, 0, 0, 120));
                        p.drawEllipse(rc, 3.5, 3.5);
                        p.setBrush(Qt::NoBrush);
                    }
                }
            }
        }
    };

    for (int i = 0; i < static_cast<int>(m_results3D.size()); ++i)
    {
        if (!m_showResult3D)
            break;
        drawOne(m_results3D[i], i, false);
    }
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
        // 选中图形的旋转轴优先级高于整体平移
        if (m_sel3D >= 0)
        {
            int axisIdx = -1;
            if (hitRotationAxis3D(e->pos(), axisIdx) >= 0)
            {
                QPointF rc, tips[3];
                QVector3D axesW[3];
                if (rotationGizmoScreen(m_shapes3D[m_sel3D], rc, tips, axesW))
                {
                    m_dragRotAxis = axisIdx;
                    m_dragShape3D = m_sel3D;
                    m_dragHandle3D = -1;
                    m_rotCenterScreen = rc;
                    m_lastRotAngle = std::atan2(e->pos().y() - rc.y(), e->pos().x() - rc.x());
                    e->accept();
                    return;
                }
            }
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
    {
        m_panning = true;
        m_rightPressPos = e->pos();
        m_rightMoved = false;
    }
    e->accept();
}

void PointCloudCanvas::mouseMoveEvent(QMouseEvent* e)
{
    if (!m_hasCamera)
        return;
    // 绕选中图形的旋转轴拖拽：按鼠标相对旋转中心的屏幕角度增量旋转
    if (m_dragRotAxis >= 0 && m_dragShape3D >= 0 && m_dragShape3D < static_cast<int>(m_shapes3D.size()))
    {
        auto* g = m_shapes3D[m_dragShape3D];
        const double kPi = 3.14159265358979323846;
        const double cur = std::atan2(e->pos().y() - m_rotCenterScreen.y(),
                                      e->pos().x() - m_rotCenterScreen.x());
        double delta = cur - m_lastRotAngle;
        while (delta > kPi) delta -= 2.0 * kPi;
        while (delta < -kPi) delta += 2.0 * kPi;
        m_lastRotAngle = cur;
        if (std::fabs(delta) > 1e-7)
        {
            double c[3] = { 0, 0, 0 };
            double axesD[9] = { 0 };
            if (g->rotationFrame(c, axesD))
            {
                const float yawRad = m_yaw * 3.14159265358979f / 180.0f;
                const float pitchRad = m_pitch * 3.14159265358979f / 180.0f;
                // 旋转中心指向相机：轴朝向相机时屏幕角减小对应正角度旋转
                const QVector3D toCam(std::cos(pitchRad) * std::cos(yawRad),
                                      std::cos(pitchRad) * std::sin(yawRad),
                                      std::sin(pitchRad));
                const int k = m_dragRotAxis;
                const QVector3D ax(static_cast<float>(axesD[k * 3]),
                                   static_cast<float>(axesD[k * 3 + 1]),
                                   static_cast<float>(axesD[k * 3 + 2]));
                const double sign = QVector3D::dotProduct(ax, toCam) >= 0.0f ? -1.0 : 1.0;
                const double deg = sign * delta * 180.0 / kPi;
                if (g->rotateAboutAxis(k, deg))
                {
                    update();
                    emit shape3DEdited(m_dragShape3D);
                }
            }
        }
        m_lastMousePos = e->pos();
        e->accept();
        return;
    }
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
        if (!m_rightMoved && (e->pos() - m_rightPressPos).manhattanLength() > 4)
            m_rightMoved = true;
        if (!m_rightMoved)
        {
            e->accept();
            return;
        }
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
    if (e->button() == Qt::RightButton)
    {
        const bool showMenu = m_panning && !m_rightMoved;
        m_panning = false;
        m_rightMoved = false;
        if (showMenu)
        {
            const QPoint globalPos = mapToGlobal(e->pos());
            QMenu menu(this);
            QAction* actReset = menu.addAction(QString::fromUtf8("复位视角"));
            menu.addSeparator();
            QAction* actX = menu.addAction(QString::fromUtf8("垂直于 X 轴显示"));
            QAction* actY = menu.addAction(QString::fromUtf8("垂直于 Y 轴显示"));
            QAction* actZ = menu.addAction(QString::fromUtf8("垂直于 Z 轴显示"));
            menu.addSeparator();
            QAction* actSettings = menu.addAction(QString::fromUtf8("显示设置..."));
            QAction* chosen = menu.exec(globalPos);
            if (chosen == actReset)
                resetView();
            else if (chosen == actX)
                setViewAxis(0);
            else if (chosen == actY)
                setViewAxis(1);
            else if (chosen == actZ)
                setViewAxis(2);
            else if (chosen == actSettings)
                emit displaySettingsRequested(globalPos);
        }
        e->accept();
        return;
    }
    if (m_dragShape3D >= 0)
    {
        const int idx = m_dragShape3D;
        m_dragShape3D = -1;
        m_dragHandle3D = -1;
        m_dragRotAxis = -1;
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
