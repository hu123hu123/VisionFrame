#pragma once

#include <vector>

// 点云表面三角网格重建（PCL GreedyProjectionTriangulation，头文件实例化，不依赖 pcl_surface/VTK）。
// 单独成编译单元（C++14）：PCL 头文件模板与项目默认 C++17 的标准库不完全兼容。
namespace vf
{
struct TriMeshData
{
    std::vector<float>        vertices; // x y z 每顶点 3 个 float
    std::vector<unsigned int> indices;  // 每 3 个索引构成一个三角形
    std::vector<unsigned char> colors;  // 可选：每个网格顶点的 r g b（来自最近原始点），可能为空
};

// xyz 每点 3 个 float；rgbIn 可选（每点 3 字节 r g b，可为空）。
// 成功返回 true（indices 非空）
bool triangulatePointCloud(const std::vector<float>& xyz, TriMeshData& mesh,
                           const std::vector<unsigned char>* rgbIn = nullptr);
}
