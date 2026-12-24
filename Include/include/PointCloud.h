#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

// =============================================================================
// 点云数据结构（PinType::PointCloud 终端的载荷）
//
// 刻意不依赖 PCL：本头会随 Include/include 对外发布，第三方插件/界面程序集
// 不需要安装 PCL 也能读写点云终端。算法侧（FramePointTools）在内部转成
// pcl::PointCloud 计算，结果再转回本结构。
//
// 约定：
//   - 坐标系单位由工具自行约定，第一批 3D 工具统一用米（m）；
//   - xyz 每点 3 个 float（x, y, z 连续存放），size() == xyz.size() / 3；
//   - rgb 可选：空表示无颜色；非空时必须与点数一致，每点 3 字节（R, G, B）；
//   - 终端内承载的是 FPointCloudPtr（shared_ptr<const FPointCloud>），
//     拿到后按不可变对象使用——上游写下一帧不会改到已产出的这帧。
// =============================================================================
struct FPointCloud
{
    std::vector<float>   xyz;   // x, y, z 连续排列（点数 * 3）
    std::vector<uint8_t> rgb;   // 可选颜色，点数 * 3；空 = 无颜色

    size_t size() const noexcept { return xyz.size() / 3; }
    bool   empty() const noexcept { return xyz.size() < 3; }
    bool   hasRgb() const noexcept { return !rgb.empty() && rgb.size() == xyz.size(); }
    void   clear() { xyz.clear(); rgb.clear(); }

    void reserve(size_t n)
    {
        xyz.reserve(n * 3);
        rgb.reserve(n * 3);
    }

    // 追加一个点（rgb 传 nullptr 表示无颜色；调用方需保持整片云带颜色与否一致）
    void pushPoint(float x, float y, float z, const uint8_t* color = nullptr)
    {
        xyz.push_back(x);
        xyz.push_back(y);
        xyz.push_back(z);
        if (color)
        {
            rgb.push_back(color[0]);
            rgb.push_back(color[1]);
            rgb.push_back(color[2]);
        }
    }

    float x(size_t i) const noexcept { return xyz[i * 3 + 0]; }
    float y(size_t i) const noexcept { return xyz[i * 3 + 1]; }
    float z(size_t i) const noexcept { return xyz[i * 3 + 2]; }
};

// 终端里实际承载的指针类型：std::any 内为 FPointCloudPtr。
using FPointCloudPtr = std::shared_ptr<const FPointCloud>;
