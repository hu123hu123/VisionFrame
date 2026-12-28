// 点云表面三角网格重建：用 PCL 贪婪投影三角化把散点连成共享顶点的连续三角网格。
// 与 FrameImageView 其它源文件不同，本文件按 C++14 编译并使用 PCL_NO_PRECOMPILE 头文件实例化，
// 只依赖 pcl_common 运行库，不引入 pcl_surface / VTK 依赖链。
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

    // 采样估计典型点距（中位最近邻距离），自适应决定三角化搜索半径
    double spacing = maxExt / std::sqrt(static_cast<double>(n));
    {
        const size_t maxSamples = 64;
        const size_t step = std::max<size_t>(1, n / maxSamples);
        std::vector<double> nnd;
        nnd.reserve((n + step - 1) / step);
        for (size_t i = 0; i < n; i += step)
        {
            const double px = xyz[i * 3 + 0], py = xyz[i * 3 + 1], pz = xyz[i * 3 + 2];
            double best = 1e300;
            for (size_t j = 0; j < n; ++j)
            {
                if (j == i)
                    continue;
                const double dx = xyz[j * 3 + 0] - px;
                const double dy = xyz[j * 3 + 1] - py;
                const double dz = xyz[j * 3 + 2] - pz;
                const double d2 = dx * dx + dy * dy + dz * dz;
                if (d2 > 1e-30 && d2 < best)
                    best = d2;
            }
            if (best < 1e299)
                nnd.push_back(std::sqrt(best));
        }
        if (!nnd.empty())
        {
            const size_t mid = nnd.size() / 2;
            std::nth_element(nnd.begin(), nnd.begin() + static_cast<std::ptrdiff_t>(mid), nnd.end());
            spacing = nnd[mid];
        }
    }
    const double searchRadius = std::min(std::max(spacing * 3.5, maxExt * 1e-4), maxExt * 0.5);

    pcl::PointCloud<pcl::PointXYZ>::Ptr cloud(new pcl::PointCloud<pcl::PointXYZ>());
    cloud->resize(n);
    for (size_t i = 0; i < n; ++i)
    {
        (*cloud)[i].x = xyz[i * 3 + 0];
        (*cloud)[i].y = xyz[i * 3 + 1];
        (*cloud)[i].z = xyz[i * 3 + 2];
    }

    // 保边平滑：原始扫描点带测量噪声，直接三角化时 GP3 会生成大量锯齿、翻折的小面片，
    // 面片间相互穿插留缝，斜视时缝隙透出背景（看起来像颜色被盖住/缺了快）。先按法向一致性
    // 做保边平滑再三角化：平面区域被压平、三角网贴合真实表面，棱边两侧不混合保持锐利。
    // 点数与索引保持不变，颜色/高度仍按原顶点索引对应。
    pcl::PointCloud<pcl::PointXYZ>::Ptr surf = cloud;
    {
        // MLS 位置平滑：压掉测量噪声，使三角网贴合真实表面。平滑半径 5×点距：
        // 平面被压平、曲面顺滑；棱边的几何保留由后续法向平滑与着色共同完成。
        const double mlsRadius = std::min(std::max(spacing * 5.0, maxExt * 1e-4), maxExt * 0.5);
        pcl::MovingLeastSquares<pcl::PointXYZ, pcl::PointXYZ> mls;
        mls.setInputCloud(cloud);
        mls.setSearchRadius(mlsRadius);
        mls.setPolynomialOrder(2);
        mls.setComputeNormals(false);
        mls.setUpsamplingMethod(pcl::MovingLeastSquares<pcl::PointXYZ, pcl::PointXYZ>::NONE);
        pcl::PointCloud<pcl::PointXYZ>::Ptr smoothed(new pcl::PointCloud<pcl::PointXYZ>());
        mls.process(*smoothed);
        if (smoothed->size() == n)
            surf = smoothed;
    }
    const size_t nSurf = surf->size();
    if (nSurf < 3)
        return false;

    // 法向估计：视点取点云外侧斜上方（仅用于法向定向，着色用 |n·L| 与之无关）
    pcl::NormalEstimation<pcl::PointXYZ, pcl::Normal> ne;
    pcl::search::KdTree<pcl::PointXYZ>::Ptr tree(new pcl::search::KdTree<pcl::PointXYZ>());
    ne.setInputCloud(surf);
    ne.setSearchMethod(tree);
    ne.setKSearch(static_cast<int>(std::min<size_t>(12, nSurf - 1)));
    const double ccx = (mn[0] + mx[0]) * 0.5, ccy = (mn[1] + mx[1]) * 0.5, ccz = (mn[2] + mx[2]) * 0.5;
    ne.setViewPoint(static_cast<float>(ccx + diag), static_cast<float>(ccy + 0.8 * diag),
                    static_cast<float>(ccz + 1.2 * diag));
    pcl::PointCloud<pcl::Normal>::Ptr normals(new pcl::PointCloud<pcl::Normal>());
    ne.compute(*normals);
    if (normals->size() != nSurf)
        return false;

    pcl::PointCloud<pcl::PointNormal>::Ptr cloudNormals(new pcl::PointCloud<pcl::PointNormal>());
    pcl::concatenateFields(*surf, *normals, *cloudNormals);

    pcl::GreedyProjectionTriangulation<pcl::PointNormal> gp3;
    pcl::PolygonMesh polyMesh;
    gp3.setSearchRadius(searchRadius);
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

    mesh.vertices.resize(vn * 3);
    for (size_t i = 0; i < vn; ++i)
    {
        mesh.vertices[i * 3 + 0] = (*verts)[i].x;
        mesh.vertices[i * 3 + 1] = (*verts)[i].y;
        mesh.vertices[i * 3 + 2] = (*verts)[i].z;
    }
    mesh.indices.reserve(polyMesh.polygons.size() * 3);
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
            mesh.indices.push_back(a);
            mesh.indices.push_back(b);
            mesh.indices.push_back(c);
        }
    }
    // 统一三角形绕向：GP3 输出的相邻三角形绕向不一致（约一半反向），直接按面法向累加顶点法向
    // 会相互抵消，导致法向方向随机、着色出现三角形明暗斑块。沿共享边做 BFS 传播：相邻三角形
    // 对公共边必须反向经过，不一致就翻转该三角形，使整个连通片绕向一致（双面光照不依赖正反）。
    {
        const size_t tn = mesh.indices.size() / 3;
        auto edgeKey = [](unsigned int u, unsigned int v) -> uint64_t {
            if (u > v)
                std::swap(u, v);
            return (static_cast<uint64_t>(u) << 32) | static_cast<uint64_t>(v);
        };
        // 每条无向边对应的（三角形, 经过方向）：方向以端点编号 a<b 为正
        std::unordered_map<uint64_t, std::vector<std::pair<unsigned int, bool>>> dir;
        dir.reserve(tn * 2);
        for (size_t t = 0; t < tn; ++t)
        {
            const unsigned int tri[3] = { mesh.indices[t * 3 + 0], mesh.indices[t * 3 + 1], mesh.indices[t * 3 + 2] };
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
                const unsigned int tri[3] = { mesh.indices[t * 3 + 0], mesh.indices[t * 3 + 1], mesh.indices[t * 3 + 2] };
                for (int k = 0; k < 3; ++k)
                {
                    const unsigned int u = tri[k];
                    const unsigned int v = tri[(k + 1) % 3];
                    const uint64_t key = edgeKey(u, v);
                    const auto it = dir.find(key);
                    if (it == dir.end())
                        continue;
                    // 本三角形经过该边的方向（翻转后会取反）
                    const bool thisFwd = (u < v) != (flip[t] != 0);
                    for (const auto& pr : it->second)
                    {
                        if (pr.first == t)
                            continue;
                        const unsigned int nb = pr.first;
                        if (flip[nb] >= 0)
                            continue;
                        // 要求邻边方向与本三角形相反
                        flip[nb] = (pr.second == thisFwd) ? 1 : 0;
                        stack.push_back(nb);
                    }
                }
            }
        }
        for (size_t t = 0; t < tn; ++t)
        {
            if (flip[t] == 1)
                std::swap(mesh.indices[t * 3 + 1], mesh.indices[t * 3 + 2]);
        }
    }

    // 每个网格顶点按最近原始点取颜色：加密/平滑后顶点与原始点不再一一对应，
    // 仍能让“原始颜色”模式保持正确着色（也避免加密后颜色映射失效）。
    if (rgbIn && rgbIn->size() >= n * 3)
    {
        mesh.colors.resize(vn * 3);
        pcl::search::KdTree<pcl::PointXYZ>::Ptr origTree(new pcl::search::KdTree<pcl::PointXYZ>());
        origTree->setInputCloud(cloud);
        std::vector<int> idx(1);
        std::vector<float> sq(1);
        for (size_t i = 0; i < vn; ++i)
        {
            const pcl::PointXYZ q((*verts)[i].x, (*verts)[i].y, (*verts)[i].z);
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
