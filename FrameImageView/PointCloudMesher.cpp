// 点云表面三角网格重建：用 PCL 贪婪投影三角化把散点连成共享顶点的连续三角网格。
// 与 FrameImageView 其它源文件不同，本文件按 C++14 编译并使用 PCL_NO_PRECOMPILE 头文件实例化，
// 只依赖 pcl_common 运行库，不引入 pcl_surface / VTK 依赖链。
//
// 多密度兼容（合并点云）：合并若干来源的点云后，各片点距可能相差很大（例如稀疏平面 + 密集小球）。
// GP3 是全局单一半径的邻域三角化，半径按整体中位点距给出时，稀疏片会因邻域里找不到邻居而整片
// 连不出面片（“仅面片”下整块消失）。
// 处理方式——先聚类，再按聚类分别网格化：
//   1) 去掉坐标重合点（重复点让 GP3 的 mu*最近邻距离退化为 0，整片连不出面）；
//   2) 用 kNN 图 + 并查集按局部点距自适应聚类（dist <= 2.2 * min(d1_i, d1_j)）；
//   3) 每个聚类用自身的统一尺度（簇内最近邻距离中位数 -> MLS 半径 / GP3 半径）单独三角化，
//      同一聚类内面片大小一致，不同聚类互不干扰；结果合并成一张网格。
// 同时剔除重复点（合并重复点云时最近邻距离为 0，会让 GP3 的 mu*d_min 退化成 0，整片无法连面）。
#include "PointCloudMesher.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#define PCL_NO_PRECOMPILE
#include <pcl/common/io.h>
#include <pcl/features/normal_3d.h>
#include <pcl/point_cloud.h>
#include <pcl/point_types.h>
#include <pcl/search/kdtree.h>
#include <pcl/surface/gp3.h>
#include <pcl/surface/mls.h>

namespace vf
{
namespace
{

// 重复点量化键（按 dupEps 网格取整，同格视为同一点）
struct QuantKey
{
    long long x, y, z;
    bool operator==(const QuantKey& o) const { return x == o.x && y == o.y && z == o.z; }
};

struct QuantKeyHash
{
    size_t operator()(const QuantKey& k) const
    {
        size_t h = std::hash<long long>()(k.x);
        h ^= std::hash<long long>()(k.y) + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
        h ^= std::hash<long long>()(k.z) + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
        return h;
    }
};

// 抽样估计给定点云的典型最近邻间距（跳过重复点）
double estimateSpacing(const pcl::PointCloud<pcl::PointXYZ>::Ptr& cloud, double dupEps2)
{
    const size_t m = cloud->size();
    if (m < 2)
        return 0.0;
    pcl::search::KdTree<pcl::PointXYZ>::Ptr tree(new pcl::search::KdTree<pcl::PointXYZ>());
    tree->setInputCloud(cloud);
    std::vector<double> ds;
    const size_t maxSamples = 512;
    const size_t step = std::max<size_t>(1, m / maxSamples);
    std::vector<int> idx(4);
    std::vector<float> sq(4);
    for (size_t i = 0; i < m; i += step)
    {
        const int id = static_cast<int>(i);
        const int found = tree->nearestKSearch((*cloud)[id], 4, idx, sq);
        for (int k = 0; k < found; ++k)
        {
            if (idx[k] == id || sq[k] <= static_cast<float>(dupEps2))
                continue;
            ds.push_back(std::sqrt(static_cast<double>(sq[k])));
            break;
        }
    }
    if (ds.empty())
        return 0.0;
    std::nth_element(ds.begin(), ds.begin() + ds.size() / 2, ds.end());
    return ds[ds.size() / 2];
}

// 三角形绕向统一：沿共享边做 BFS，相邻三角形对公共边必须反向经过，不一致就翻转。
// GP3 输出的相邻三角形绕向不一致，按面法向累加顶点法向会相互抵消（随机明暗斑块）。
void orientTriangles(std::vector<unsigned int>& indices)
{
    const size_t tn = indices.size() / 3;
    if (tn == 0)
        return;
    auto edgeKey = [](unsigned int u, unsigned int v) -> uint64_t {
        if (u > v)
            std::swap(u, v);
        return (static_cast<uint64_t>(u) << 32) | static_cast<uint64_t>(v);
    };
    std::unordered_map<uint64_t, std::vector<std::pair<unsigned int, bool>>> dir;
    dir.reserve(tn * 2);
    for (size_t t = 0; t < tn; ++t)
    {
        const unsigned int tri[3] = { indices[t * 3 + 0], indices[t * 3 + 1], indices[t * 3 + 2] };
        for (int k = 0; k < 3; ++k)
        {
            const unsigned int u = tri[k];
            const unsigned int v = tri[(k + 1) % 3];
            dir[edgeKey(u, v)].push_back({ static_cast<unsigned int>(t), u < v });
        }
    }
    std::vector<signed char> flip(tn, -1);
    std::vector<unsigned int> stack;
    stack.reserve(tn);
    for (size_t seed = 0; seed < tn; ++seed)
    {
        if (flip[seed] >= 0)
            continue;
        flip[seed] = 0;
        stack.push_back(static_cast<unsigned int>(seed));
        while (!stack.empty())
        {
            const unsigned int t = stack.back();
            stack.pop_back();
            const unsigned int tri[3] = { indices[t * 3 + 0], indices[t * 3 + 1], indices[t * 3 + 2] };
            for (int k = 0; k < 3; ++k)
            {
                const unsigned int u = tri[k];
                const unsigned int v = tri[(k + 1) % 3];
                const auto it = dir.find(edgeKey(u, v));
                if (it == dir.end())
                    continue;
                const bool thisFwd = (u < v) != (flip[t] != 0);
                for (const auto& pr : it->second)
                {
                    if (pr.first == t)
                        continue;
                    const unsigned int nb = pr.first;
                    if (flip[nb] >= 0)
                        continue;
                    flip[nb] = (pr.second == thisFwd) ? 1 : 0;
                    stack.push_back(nb);
                }
            }
        }
    }
    for (size_t t = 0; t < tn; ++t)
    {
        if (flip[t] == 1)
            std::swap(indices[t * 3 + 1], indices[t * 3 + 2]);
    }
}

// 对给定子集做一轮：MLS 平滑 -> 法向估计 -> GP3 三角化 -> 绕向统一，结果追加到 mesh。
// subset 为原始点云索引；usedMask 标记被三角形实际引用的原始点。
// 返回是否生成了三角形。
bool triangulateSubset(const pcl::PointCloud<pcl::PointXYZ>::Ptr& full,
                       const std::vector<int>& subset,
                       double radius, double mlsRadius,
                       float vpx, float vpy, float vpz,
                       TriMeshData& mesh, std::vector<unsigned char>& usedMask)
{
    const size_t sn = subset.size();
    if (sn < 3)
        return false;

    pcl::PointCloud<pcl::PointXYZ>::Ptr sub(new pcl::PointCloud<pcl::PointXYZ>());
    sub->resize(sn);
    for (size_t i = 0; i < sn; ++i)
        (*sub)[i] = (*full)[subset[i]];

    // 保边平滑：原始测点带噪声，直接三角化会生成锯齿、翻折小面片；先 MLS 去噪再三角化。
    // 半径按该子集自身的点距给出（合并点云的不同密度片各自匹配）。
    pcl::PointCloud<pcl::PointXYZ>::Ptr surf = sub;
    if (mlsRadius > 0.0)
    {
        pcl::MovingLeastSquares<pcl::PointXYZ, pcl::PointXYZ> mls;
        mls.setInputCloud(sub);
        mls.setSearchRadius(mlsRadius);
        mls.setPolynomialOrder(2);
        mls.setComputeNormals(false);
        mls.setUpsamplingMethod(pcl::MovingLeastSquares<pcl::PointXYZ, pcl::PointXYZ>::NONE);
        pcl::PointCloud<pcl::PointXYZ>::Ptr smoothed(new pcl::PointCloud<pcl::PointXYZ>());
        mls.process(*smoothed);
        if (smoothed->size() == sn)
            surf = smoothed;
    }

    // 法向估计：视点取点云外侧斜上方（仅用于法向定向）
    pcl::NormalEstimation<pcl::PointXYZ, pcl::Normal> ne;
    pcl::search::KdTree<pcl::PointXYZ>::Ptr tree(new pcl::search::KdTree<pcl::PointXYZ>());
    ne.setInputCloud(surf);
    ne.setSearchMethod(tree);
    ne.setKSearch(static_cast<int>(std::min<size_t>(12, sn - 1)));
    ne.setViewPoint(vpx, vpy, vpz);
    pcl::PointCloud<pcl::Normal>::Ptr normals(new pcl::PointCloud<pcl::Normal>());
    ne.compute(*normals);
    if (normals->size() != sn)
        return false;

    pcl::PointCloud<pcl::PointNormal>::Ptr cloudNormals(new pcl::PointCloud<pcl::PointNormal>());
    pcl::concatenateFields(*surf, *normals, *cloudNormals);

    pcl::GreedyProjectionTriangulation<pcl::PointNormal> gp3;
    pcl::PolygonMesh polyMesh;
    gp3.setSearchRadius(radius);
    gp3.setMu(3.0);
    gp3.setMaximumNearestNeighbors(240);
    gp3.setMaximumSurfaceAngle(M_PI / 3.0);   // 相邻表面夹角上限 60°
    gp3.setMinimumAngle(M_PI / 36.0);         // 三角形最小内角 5°
    gp3.setMaximumAngle(5.0 * M_PI / 6.0);    // 三角形最大内角 150°
    gp3.setNormalConsistency(false);
    pcl::search::KdTree<pcl::PointNormal>::Ptr tree2(new pcl::search::KdTree<pcl::PointNormal>());
    gp3.setSearchMethod(tree2);
    gp3.setInputCloud(cloudNormals);
    gp3.reconstruct(polyMesh);
    if (polyMesh.polygons.empty())
        return false;

    pcl::PointCloud<pcl::PointXYZ>::Ptr verts(new pcl::PointCloud<pcl::PointXYZ>());
    pcl::fromPCLPointCloud2(polyMesh.cloud, *verts);
    const size_t vn = verts->size();
    if (vn < 3)
        return false;

    std::vector<unsigned int> tri;
    tri.reserve(polyMesh.polygons.size() * 3);
    for (const pcl::Vertices& poly : polyMesh.polygons)
    {
        const size_t pc = poly.vertices.size();
        if (pc < 3)
            continue;
        const unsigned int a = poly.vertices[0];
        for (size_t k = 1; k + 1 < pc; ++k)
        {
            const unsigned int b = poly.vertices[k];
            const unsigned int c = poly.vertices[k + 1];
            if (a >= vn || b >= vn || c >= vn)
                continue;
            tri.push_back(a);
            tri.push_back(b);
            tri.push_back(c);
        }
    }
    if (tri.empty())
        return false;

    orientTriangles(tri);

    const unsigned int vertexOffset = static_cast<unsigned int>(mesh.vertices.size() / 3);
    mesh.vertices.reserve(mesh.vertices.size() + vn * 3);
    for (size_t i = 0; i < vn; ++i)
    {
        mesh.vertices.push_back((*verts)[i].x);
        mesh.vertices.push_back((*verts)[i].y);
        mesh.vertices.push_back((*verts)[i].z);
    }
    mesh.indices.reserve(mesh.indices.size() + tri.size());
    for (size_t t = 0; t + 2 < tri.size(); t += 3)
    {
        for (int k = 0; k < 3; ++k)
        {
            const unsigned int lv = tri[t + k];
            // polyMesh.cloud 顶点顺序与输入子集一致：lv 对应原始点 subset[lv]
            if (lv < sn)
                usedMask[subset[lv]] = 1;
            mesh.indices.push_back(vertexOffset + lv);
        }
    }
    return true;
}

} // namespace

bool triangulatePointCloud(const std::vector<float>& xyz, TriMeshData& mesh,
                           const std::vector<unsigned char>* rgbIn)
{
    mesh.vertices.clear();
    mesh.indices.clear();
    mesh.colors.clear();
    const size_t n = xyz.size() / 3;
    if (n < 3)
        return false;

    double mn[3] = { 1e300, 1e300, 1e300 };
    double mx[3] = { -1e300, -1e300, -1e300 };
    for (size_t i = 0; i < n; ++i)
    {
        for (int k = 0; k < 3; ++k)
        {
            const double v = xyz[i * 3 + k];
            mn[k] = std::min(mn[k], v);
            mx[k] = std::max(mx[k], v);
        }
    }
    const double ext[3] = { mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2] };
    const double maxExt = std::max(ext[0], std::max(ext[1], ext[2]));
    if (maxExt < 1e-9)
        return false;
    const double diag = std::sqrt(ext[0] * ext[0] + ext[1] * ext[1] + ext[2] * ext[2]);

    pcl::PointCloud<pcl::PointXYZ>::Ptr cloud(new pcl::PointCloud<pcl::PointXYZ>());
    cloud->resize(n);
    for (size_t i = 0; i < n; ++i)
    {
        (*cloud)[i].x = xyz[i * 3 + 0];
        (*cloud)[i].y = xyz[i * 3 + 1];
        (*cloud)[i].z = xyz[i * 3 + 2];
    }

    // 去重（合并重复点云时坐标重合点会让 GP3 的 mu*最近邻距离退化成 0，整片连不出面）。
    // 每个坐标只保留一个点参与聚类与网格，原索引映射保留以便颜色按全部原始点匹配。
    const double dupEps = std::max(1e-12, maxExt * 1e-6);
    const double dupEps2 = dupEps * dupEps;
    std::vector<int> uniqOrig; // 去重点 -> 原始点索引
    uniqOrig.reserve(n);
    {
        std::unordered_map<QuantKey, int, QuantKeyHash> seen;
        seen.reserve(n * 2);
        const double inv = 1.0 / dupEps;
        for (size_t i = 0; i < n; ++i)
        {
            const QuantKey key{ static_cast<long long>(std::llround(xyz[i * 3 + 0] * inv)),
                                static_cast<long long>(std::llround(xyz[i * 3 + 1] * inv)),
                                static_cast<long long>(std::llround(xyz[i * 3 + 2] * inv)) };
            if (seen.find(key) != seen.end())
                continue;
            seen.emplace(key, static_cast<int>(i));
            uniqOrig.push_back(static_cast<int>(i));
        }
    }
    const size_t m = uniqOrig.size();
    if (m < 3)
        return false;
    pcl::PointCloud<pcl::PointXYZ>::Ptr uniq(new pcl::PointCloud<pcl::PointXYZ>());
    uniq->resize(m);
    for (size_t i = 0; i < m; ++i)
        (*uniq)[i] = (*cloud)[uniqOrig[i]];

    pcl::search::KdTree<pcl::PointXYZ>::Ptr tree(new pcl::search::KdTree<pcl::PointXYZ>());
    tree->setInputCloud(uniq);

    // 每个点的最近邻距离（局部点距）：用于自适应聚类邻接阈值与每簇的统一网格尺度
    std::vector<float> d1(m, 0.0f);
    {
        std::vector<int> idx(2);
        std::vector<float> sq(2);
        for (size_t i = 0; i < m; ++i)
        {
            float best = 0.0f;
            if (tree->nearestKSearch((*uniq)[i], 2, idx, sq) >= 2)
            {
                for (int k = 0; k < 2; ++k)
                {
                    if (idx[k] != static_cast<int>(i))
                    {
                        best = sq[k];
                        break;
                    }
                }
            }
            else if (!sq.empty())
            {
                best = sq[0];
            }
            d1[i] = std::sqrt(std::max(0.0f, best));
        }
    }

    // 聚类：kNN 图 + 并查集。邻接条件 dist <= 2.2 * min(d1_i, d1_j)：
    // 同一片内部（点距相近）能连成一片；两片密度不同或相距较远（如合并的稀疏平板 + 密集球）
    // 则不会互相粘连（用较小一侧的 d1 做阈值，稀疏片不会因为它的点距大而吞并密集片）。
    // 每个聚类使用自己的统一尺度做网格（面片大小一致），不会出现同一簇里大小不一或拼接裂缝。
    std::vector<int> parent(m);
    for (size_t i = 0; i < m; ++i)
        parent[i] = static_cast<int>(i);
    auto findRoot = [&parent](int x) {
        int r = x;
        while (parent[r] != r)
            r = parent[r];
        while (parent[x] != r)
        {
            const int nx = parent[x];
            parent[x] = r;
            x = nx;
        }
        return r;
    };
    auto unite = [&parent, &findRoot](int x, int y) {
        x = findRoot(x);
        y = findRoot(y);
        if (x != y)
            parent[y] = x;
    };

    {
        const int kn = static_cast<int>(std::min<size_t>(12, m - 1));
        std::vector<int> idx(kn + 1);
        std::vector<float> sq(kn + 1);
        for (size_t i = 0; i < m; ++i)
        {
            const int found = tree->nearestKSearch((*uniq)[i], kn + 1, idx, sq);
            for (int k = 0; k < found; ++k)
            {
                const int j = idx[k];
                if (j == static_cast<int>(i))
                    continue;
                const double dist = std::sqrt(static_cast<double>(sq[k]));
                const double dmin = std::max(1e-12, static_cast<double>(std::min(d1[i], d1[j])));
                if (dist <= 2.2 * dmin)
                    unite(static_cast<int>(i), j);
            }
        }
    }

    std::unordered_map<int, std::vector<int>> clusterMap;
    clusterMap.reserve(m / 8 + 1);
    for (size_t i = 0; i < m; ++i)
        clusterMap[findRoot(static_cast<int>(i))].push_back(static_cast<int>(i));
    std::vector<std::vector<int>> clusters;
    clusters.reserve(clusterMap.size());
    for (auto& kv : clusterMap)
        clusters.push_back(std::move(kv.second));
    std::sort(clusters.begin(), clusters.end(),
              [](const std::vector<int>& a, const std::vector<int>& b) { return a.size() > b.size(); });

    const double ccx = (mn[0] + mx[0]) * 0.5, ccy = (mn[1] + mx[1]) * 0.5, ccz = (mn[2] + mx[2]) * 0.5;
    const float vpx = static_cast<float>(ccx + diag);
    const float vpy = static_cast<float>(ccy + 0.8 * diag);
    const float vpz = static_cast<float>(ccz + 1.2 * diag);

    std::vector<unsigned char> used(n, 0);
    std::vector<int> subset;
    size_t processed = 0;
    for (const std::vector<int>& cl : clusters)
    {
        if (cl.size() < 3)
            break; // 已按大小降序，后面的更小
        if (processed >= 64)
            break;

        // 该簇的统一尺度：簇内各点最近邻距离的中位数（不受边界点/噪声拉偏）
        std::vector<float> lens;
        lens.reserve(cl.size());
        for (int u : cl)
            lens.push_back(d1[u]);
        std::nth_element(lens.begin(), lens.begin() + lens.size() / 2, lens.end());
        const double spacing = std::max(1e-9, static_cast<double>(lens[lens.size() / 2]));
        double radius = std::min(std::max(spacing * 3.5, maxExt * 1e-4), maxExt * 0.5);
        double mlsRadius = std::min(std::max(spacing * 5.0, maxExt * 1e-4), maxExt * 0.5);

        subset.clear();
        subset.reserve(cl.size());
        for (int u : cl)
            subset.push_back(uniqOrig[u]);
        std::sort(subset.begin(), subset.end()); // 与 uniq 顺序一致，便于按索引取色

        // 簇内统一半径做 GP3；若该簇一个面片都没连出（严重非均匀），放宽半径重试一次
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            const size_t before = mesh.indices.size();
            triangulateSubset(cloud, subset, radius, mlsRadius, vpx, vpy, vpz, mesh, used);
            if (mesh.indices.size() > before)
                break;
            radius = std::min(radius * 1.8, maxExt * 0.7);
            mlsRadius = std::min(mlsRadius * 1.5, maxExt * 0.7);
        }
        ++processed;
    }

    // 每个网格顶点按最近原始点取颜色（平滑后顶点与原始点不再一一对应）
    if (rgbIn && rgbIn->size() >= n * 3 && !mesh.vertices.empty())
    {
        const size_t vn = mesh.vertices.size() / 3;
        mesh.colors.resize(vn * 3);
        pcl::search::KdTree<pcl::PointXYZ>::Ptr origTree(new pcl::search::KdTree<pcl::PointXYZ>());
        origTree->setInputCloud(cloud);
        std::vector<int> idx(1);
        std::vector<float> sq(1);
        for (size_t i = 0; i < vn; ++i)
        {
            const pcl::PointXYZ q(mesh.vertices[i * 3 + 0], mesh.vertices[i * 3 + 1], mesh.vertices[i * 3 + 2]);
            int best = 0;
            if (origTree->nearestKSearch(q, 1, idx, sq) > 0)
                best = idx[0];
            mesh.colors[i * 3 + 0] = (*rgbIn)[static_cast<size_t>(best) * 3 + 0];
            mesh.colors[i * 3 + 1] = (*rgbIn)[static_cast<size_t>(best) * 3 + 1];
            mesh.colors[i * 3 + 2] = (*rgbIn)[static_cast<size_t>(best) * 3 + 2];
        }
    }
    return !mesh.indices.empty();
}
}
