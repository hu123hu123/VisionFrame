#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "PointCloud.h"

// =============================================================================
// 深度图（Range Image）数据结构（PinType::RangeImage 终端的载荷）
//
// 字段与语义按 doc/range-image-format.md v1.1 §2 定义（架构 §5 的摘要以该文档为准）：
//   - depth 是唯一权威数据：width*height 个 float、单位米、行优先 index = v*width+u，
//     无效像素统一 NaN（等价 VisionPro 的 visible pixel mask=false，不单独存 mask）。
//   - depth 存沿相机光轴的轴向 Z，不是欧氏距离；X/Y 由坐标模型换算：
//       ScaleOffset: X = xOffset + u*xScale,  Y = yOffset + v*yScale
//       Pinhole    : X = (u-cx)*Z/fx,         Y = (v-cy)*Z/fy
//   - 未标定（ScaleOffset 缺 xScale/yScale，或 Pinhole 缺 fx/fy）的深度图只能做像素
//     计算与显示，转物理坐标/点云必须失败并给出原因（§2.2）。
//   - 零 Qt / VTK / PCL / OpenCV 依赖，随 Include/include 对外发布（约束同 PointCloud.h）。
//   - 坐标空间树（FCoordinateSpaceTree）本轮不建文件：coordinateSpace + hasPose 是单空间
//     特例，后续空间树落地后在 toPointCloud / fromPointCloud 里替换为共享树。
//   - 转换函数做成 inline：插件与单元测试不需要链接 FarmeToolBase.dll 就能用。
// =============================================================================
struct FRangeImage
{
    // 坐标模型：二选一，由采集/导入源显式设置（默认 ScaleOffset 且参数为 0 视为未标定）
    enum CoordModel : uint8_t { ScaleOffset = 0, Pinhole = 1 };

    int32_t width  = 0;   // 像素坐标 u: 0..width-1 左->右
    int32_t height = 0;   // 像素坐标 v: 0..height-1 上->下

    // 主数据：width*height 个 float（米），行优先；无效 = NaN
    std::vector<float> depth;

    // ---- 坐标模型 ----
    CoordModel model = ScaleOffset;
    double xScale  = 0.0, yScale  = 0.0;    // 米/像素
    double xOffset = 0.0, yOffset = 0.0;    // 米
    double fx = 0.0, fy = 0.0, cx = 0.0, cy = 0.0; // 像素（畸变由相机端校正，v1 不存畸变系数）

    // ---- 原始量化信息（depth 已换算为米，以下仅记录来源；导出 16 位时用于还原 raw）----
    double zScale     = 0.0;  // 米/原始单位（0 = 未知）
    double zOffset    = 0.0;  // 米：depth = raw * zScale + zOffset
    double invalidRaw = 0.0;  // 原始无效值（常见 0 或 65535；无效像素在 depth 中已为 NaN）

    // ---- 坐标系 / 外参（等价 VisionPro 的 RootFromSensor3D）----
    std::string coordinateSpace = "Sensor3D";
    bool   hasPose = false;
    double rotation[9]    = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }; // 行主序 3x3
    double translation[3] = { 0, 0, 0 };                    // 米

    // ---- 帧元数据 ----
    double   timestamp = 0.0;  // 秒
    uint64_t frameId   = 0;    // 帧序号（与对齐彩色图配对）
    int64_t  encoder   = 0;    // 编码器计数（激光轮廓/线扫，无则 0）

    // ---- 访问器 ----
    size_t size() const noexcept { return static_cast<size_t>(width) * static_cast<size_t>(height); }
    bool   empty() const noexcept { return width <= 0 || height <= 0 || depth.size() != size(); }
    bool   validPixel(int u, int v) const noexcept
    {
        if (u < 0 || v < 0 || u >= width || v >= height)
            return false;
        const float z = depth[static_cast<size_t>(v) * width + u];
        return z == z; // NaN 自比较为假
    }
    float  at(int u, int v) const noexcept { return depth[static_cast<size_t>(v) * width + u]; }

    // 是否具备换算到物理坐标所需的标定参数
    bool calibrated() const noexcept
    {
        return model == Pinhole ? (fx != 0.0 && fy != 0.0) : (xScale != 0.0 && yScale != 0.0);
    }

    // 深度图 → 点云（§4.1）：逐有效像素换算，行优先；无效像素不产出点。
    // 未标定/空图返回 false 并把原因写进 why（why 可为空）。
    bool toPointCloud(FPointCloudPtr* out, std::string* why = nullptr) const
    {
        if (out)
            out->reset();
        if (why)
            why->clear();

        auto fail = [&](const char* msg) {
            if (why)
                *why = msg;
            return false;
        };

        if (empty())
            return fail("深度图为空（width/height 与 depth 长度不一致）");
        if (model != ScaleOffset && model != Pinhole)
            return fail("深度图坐标模型非法");
        if (!calibrated())
            return fail(model == Pinhole ? "深度图未标定（缺少 fx/fy），无法换算物理坐标"
                                         : "深度图未标定（缺少 xScale/yScale），无法换算物理坐标");

        auto cloud = std::make_shared<FPointCloud>();
        // 只预留 xyz：FPointCloud::reserve() 会连带预留 rgb（3B/点），深度图多数像素可能是 NaN
        cloud->xyz.reserve(size() * 3);
        for (int v = 0; v < height; ++v)
        {
            for (int u = 0; u < width; ++u)
            {
                const float z = depth[static_cast<size_t>(v) * width + u];
                if (z != z)
                    continue; // NaN = 无效像素
                double x = 0.0, y = 0.0, zz = static_cast<double>(z);
                if (model == Pinhole)
                {
                    x = (static_cast<double>(u) - cx) * zz / fx;
                    y = (static_cast<double>(v) - cy) * zz / fy;
                }
                else
                {
                    x = xOffset + static_cast<double>(u) * xScale;
                    y = yOffset + static_cast<double>(v) * yScale;
                }
                if (hasPose)
                {
                    const double px = x, py = y, pz = zz;
                    x  = rotation[0] * px + rotation[1] * py + rotation[2] * pz + translation[0];
                    y  = rotation[3] * px + rotation[4] * py + rotation[5] * pz + translation[1];
                    zz = rotation[6] * px + rotation[7] * py + rotation[8] * pz + translation[2];
                }
                cloud->pushPoint(static_cast<float>(x), static_cast<float>(y), static_cast<float>(zz));
            }
        }
        if (out)
            *out = cloud;
        return true;
    }

    // 点云 → 深度图（§4.3）的参数。只做 ScaleOffset 投影（Pinhole 需相机内参，由转换工具按
    // 源点云携带的内参显式设置后再调用，本轮不做隐式推断）。
    struct Options
    {
        int    width{ 0 };         // <=0 时按点云投影上界自动推导
        int    height{ 0 };
        double xScale{ 0.0 };      // 米/像素：X = xOffset + u*xScale（为 0 时无法投影，输出空图）
        double yScale{ 0.0 };
        double xOffset{ 0.0 };
        double yOffset{ 0.0 };
        // 同一像素落到多个点时的竞争策略：默认取最小 Z（相机视线上的最近可见表面）
        enum ConflictPolicy : uint8_t { MinZ = 0, FarthestZ = 1, MeanZ = 2 };
        ConflictPolicy conflict{ MinZ };
        double      invalidRaw{ 0.0 };
        std::string coordinateSpace{ "Sensor3D" };
    };

    // 点云 → 深度图：ScaleOffset 投影，无点像素为 NaN。
    void fromPointCloud(const FPointCloud& cloud, const Options& opt)
    {
        // 先整体复位：复用同一个对象时，旧图的量化信息/内参/帧元数据/外参不能残留
        // （残留的 zScale/zOffset 会被 16 位导出误读成这帧的换算系数）。
        *this = FRangeImage();
        model = ScaleOffset;
        xScale = opt.xScale;
        yScale = opt.yScale;
        xOffset = opt.xOffset;
        yOffset = opt.yOffset;
        invalidRaw = opt.invalidRaw;
        coordinateSpace = opt.coordinateSpace;
        if (xScale == 0.0 || yScale == 0.0 || cloud.empty())
            return;

        // 投影到整数像素。两条硬约束（否则会 UB 或巨量分配）：
        //   1) NaN/Inf 坐标不能进 std::lround（UB）——直接当无效点跳过；
        //   2) 离群点（如 X=1e6 配 xScale=1e-4 → u≈1e10）不能当成宽高——整型会溢出，
        //      且一旦用于 depth.assign 就是瞬间几 GB 分配。
        constexpr long kMaxIndex  = 65535;                       // 单轴像素索引上限
        constexpr long long kMaxPixels = 64ll * 1024 * 1024;     // 整图像素上限（≈256MB float）
        auto project = [&](size_t i, long& u, long& v) -> bool
        {
            const double x = static_cast<double>(cloud.x(i));
            const double y = static_cast<double>(cloud.y(i));
            if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(static_cast<double>(cloud.z(i))))
                return false;
            const double fu = (x - xOffset) / xScale;
            const double fv = (y - yOffset) / yScale;
            if (!std::isfinite(fu) || !std::isfinite(fv) || fu < -0.5 || fv < -0.5
                || fu > kMaxIndex + 0.5 || fv > kMaxIndex + 0.5)
                return false;
            u = std::lround(fu);
            v = std::lround(fv);
            return u >= 0 && v >= 0 && u <= kMaxIndex && v <= kMaxIndex;
        };

        int w = opt.width, h = opt.height;
        if (w <= 0 || h <= 0)
        {
            w = h = 0;
            for (size_t i = 0; i < cloud.size(); ++i)
            {
                long u = 0, v = 0;
                if (!project(i, u, v))
                    continue;
                w = std::max(w, static_cast<int>(u) + 1);
                h = std::max(h, static_cast<int>(v) + 1);
            }
        }
        // 尺寸非法/越界一律输出空图（签名是 void，调用方按 empty() 判定）；
        // 宁可不产图，也不能拿一个失控尺寸去分配内存。
        if (w <= 0 || h <= 0 || w > kMaxIndex + 1 || h > kMaxIndex + 1
            || static_cast<long long>(w) * h > kMaxPixels)
            return;

        width = w;
        height = h;
        depth.assign(size(), std::numeric_limits<float>::quiet_NaN());
        const bool mean = (opt.conflict == Options::MeanZ);
        std::vector<double> sum;
        std::vector<int> cnt;
        if (mean)
        {
            sum.assign(size(), 0.0);
            cnt.assign(size(), 0);
        }

        for (size_t i = 0; i < cloud.size(); ++i)
        {
            long u = 0, v = 0;
            if (!project(i, u, v) || u >= width || v >= height)
                continue;
            const size_t idx = static_cast<size_t>(v) * width + static_cast<size_t>(u);
            const double z = static_cast<double>(cloud.z(i));
            if (mean)
            {
                sum[idx] += z;
                ++cnt[idx];
                continue;
            }
            const bool emptyPixel = !(depth[idx] == depth[idx]);
            if (emptyPixel || (opt.conflict == Options::MinZ ? z < depth[idx] : z > depth[idx]))
                depth[idx] = static_cast<float>(z);
        }
        if (mean)
        {
            for (size_t i = 0; i < depth.size(); ++i)
                if (cnt[i] > 0)
                    depth[i] = static_cast<float>(sum[i] / cnt[i]);
        }
    }
};

// 终端里实际承载的指针类型：std::any 内为 FRangeImagePtr（不可变快照，同 FPointCloudPtr）。
using FRangeImagePtr = std::shared_ptr<const FRangeImage>;
