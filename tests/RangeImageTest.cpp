// FRangeImage / PinType::RangeImage 单元测试（独立控制台程序，不进主程序，不链接 Qt）。
// 覆盖 PRD P1-01 / 验收 A13：未标定转点云失败并给原因、无效像素往返仍为 NaN、
// 尺度往返误差在容差内、既有 PinType 取值不变。
#include "RangeImage.h"
#include "FrameToolBase.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace
{
int g_failed = 0;
int g_passed = 0;

void check(bool ok, const char* what, const std::string& detail = std::string())
{
    if (ok)
        ++g_passed;
    else
        ++g_failed;
    std::printf("  [%s] %s%s%s\n", ok ? "PASS" : "FAIL", what,
                detail.empty() ? "" : " -> ", detail.c_str());
}

bool near(double a, double b, double tol) { return std::fabs(a - b) <= tol; }

// 既有 PinType 取值不可变（工程文件按整数值存终端类型）
static_assert(static_cast<int>(PinType::Image) == 0, "PinType::Image 取值变了");
static_assert(static_cast<int>(PinType::Bool) == 1, "PinType::Bool 取值变了");
static_assert(static_cast<int>(PinType::Int) == 2, "PinType::Int 取值变了");
static_assert(static_cast<int>(PinType::Double) == 3, "PinType::Double 取值变了");
static_assert(static_cast<int>(PinType::String) == 4, "PinType::String 取值变了");
static_assert(static_cast<int>(PinType::Any) == 5, "PinType::Any 取值变了");
static_assert(static_cast<int>(PinType::PointCloud) == 6, "PinType::PointCloud 取值变了");
static_assert(static_cast<int>(PinType::Plane) == 7, "PinType::Plane 取值变了");
static_assert(static_cast<int>(PinType::RangeImage) == 8, "PinType::RangeImage 应追加在末尾");
} // namespace

int main()
{
    std::printf("== RangeImage 单元测试 ==\n");

    // ---- 1) 未标定深度图转点云：必须失败并给出原因 ----
    std::printf("[1] 未标定图 toPointCloud\n");
    {
        FRangeImage img;
        img.width = 2;
        img.height = 2;
        img.depth = { 0.5f, 0.5f, 0.5f, 0.5f }; // model 默认 ScaleOffset，xScale/yScale 为 0
        FPointCloudPtr cloud;
        std::string why;
        const bool ok = img.toPointCloud(&cloud, &why);
        check(!ok, "未标定 ScaleOffset 返回 false");
        check(!why.empty(), "给出失败原因", why);
        check(cloud == nullptr, "失败时不产出点云");

        FRangeImage pin;         // Pinhole 缺 fx/fy
        pin.width = 1;
        pin.height = 1;
        pin.depth = { 1.0f };
        pin.model = FRangeImage::Pinhole;
        why.clear();
        check(!pin.toPointCloud(&cloud, &why) && !why.empty(), "Pinhole 缺 fx/fy 也失败", why);

        FRangeImage empty;      // 空图
        why.clear();
        check(!empty.toPointCloud(&cloud, &why) && !why.empty(), "空图失败", why);
    }

    // ---- 2) 尺度往返：点云 → 深度图 → 点云 ----
    std::printf("[2] 尺度往返误差\n");
    {
        const double xs = 0.001, ys = 0.002; // 米/像素
        auto src = std::make_shared<FPointCloud>();
        for (int v = 0; v < 4; ++v)
            for (int u = 0; u < 5; ++u)
                src->pushPoint(static_cast<float>(u * xs), static_cast<float>(v * ys), 0.1f + 0.01f * (u + v));

        FRangeImage::Options opt;
        opt.width = 5;
        opt.height = 4;
        opt.xScale = xs;
        opt.yScale = ys;
        FRangeImage img;
        img.fromPointCloud(*src, opt);

        check(img.width == 5 && img.height == 4 && !img.empty(), "深度图尺寸正确");
        FPointCloudPtr back;
        std::string why;
        check(img.toPointCloud(&back, &why), "已标定图转点云成功", why);
        check(back && back->size() == src->size(), "点数守恒",
              std::to_string(back ? back->size() : 0) + " / " + std::to_string(src->size()));

        double maxErr = 0.0;
        if (back)
        {
            for (size_t i = 0; i < back->size() && i < src->size(); ++i)
            {
                maxErr = std::max(maxErr, std::fabs(static_cast<double>(back->x(i)) - src->x(i)));
                maxErr = std::max(maxErr, std::fabs(static_cast<double>(back->y(i)) - src->y(i)));
                maxErr = std::max(maxErr, std::fabs(static_cast<double>(back->z(i)) - src->z(i)));
            }
        }
        char buf[96];
        std::snprintf(buf, sizeof(buf), "最大往返误差 %.3e m", maxErr);
        check(maxErr < 1e-6, "往返误差在容差(1e-6 m)内", buf);
    }

    // ---- 3) 无效像素（NaN）往返仍为 NaN，且不产出点 ----
    std::printf("[3] 无效像素往返\n");
    {
        FRangeImage img;
        img.width = 3;
        img.height = 1;
        img.xScale = 0.01;
        img.yScale = 0.01;
        img.depth = { 0.5f, std::numeric_limits<float>::quiet_NaN(), 0.7f };

        check(!img.validPixel(1, 0), "validPixel 识别 NaN 为无效");
        check(img.validPixel(0, 0) && img.validPixel(2, 0), "有效像素判定正确");

        FPointCloudPtr cloud;
        std::string why;
        check(img.toPointCloud(&cloud, &why), "含 NaN 的图仍能转点云", why);
        check(cloud && cloud->size() == 2, "无效像素不产出点",
              std::to_string(cloud ? cloud->size() : 0) + " 点");

        // 反向：带无效像素的深度图 → 点云 → 深度图，空洞仍是 NaN
        FRangeImage::Options opt;
        opt.width = 3;
        opt.height = 1;
        opt.xScale = 0.01;
        opt.yScale = 0.01;
        FRangeImage again;
        if (cloud)
            again.fromPointCloud(*cloud, opt);
        check(again.width == 3 && again.height == 1, "反向深度图尺寸正确");
        check(again.validPixel(0, 0) && again.validPixel(2, 0), "有效像素往返后仍有效");
        check(!again.validPixel(1, 0), "无效像素往返后仍为 NaN");
    }

    // ---- 4) 同像素竞争策略（MinZ / FarthestZ / MeanZ）----
    std::printf("[4] 同像素竞争策略\n");
    {
        auto src = std::make_shared<FPointCloud>();
        src->pushPoint(0.0f, 0.0f, 1.0f);
        src->pushPoint(0.0f, 0.0f, 3.0f); // 同像素第二个点
        FRangeImage::Options opt;
        opt.width = 1;
        opt.height = 1;
        opt.xScale = 0.01;
        opt.yScale = 0.01;

        FRangeImage a;
        opt.conflict = FRangeImage::Options::MinZ;
        a.fromPointCloud(*src, opt);
        check(near(a.at(0, 0), 1.0, 1e-6), "MinZ 取最小 Z", std::to_string(a.at(0, 0)));

        FRangeImage b;
        opt.conflict = FRangeImage::Options::FarthestZ;
        b.fromPointCloud(*src, opt);
        check(near(b.at(0, 0), 3.0, 1e-6), "FarthestZ 取最大 Z", std::to_string(b.at(0, 0)));

        FRangeImage c;
        opt.conflict = FRangeImage::Options::MeanZ;
        c.fromPointCloud(*src, opt);
        check(near(c.at(0, 0), 2.0, 1e-6), "MeanZ 取均值", std::to_string(c.at(0, 0)));
    }

    // ---- 5) Pinhole 模型换算（§4.1 第二分支）----
    std::printf("[5] Pinhole 换算\n");
    {
        FRangeImage img;
        img.width = 1;
        img.height = 1;
        img.model = FRangeImage::Pinhole;
        img.fx = 100.0;
        img.fy = 200.0;
        img.cx = 1.0;
        img.cy = 2.0;
        img.depth = { 4.0f }; // u=0,v=0
        FPointCloudPtr cloud;
        std::string why;
        const bool ok = img.toPointCloud(&cloud, &why);
        check(ok && cloud && cloud->size() == 1, "Pinhole 图转点云成功", why);
        if (ok && cloud && cloud->size() == 1)
        {
            check(near(cloud->x(0), (0.0 - 1.0) * 4.0 / 100.0, 1e-5), "X=(u-cx)*Z/fx",
                  std::to_string(cloud->x(0)));
            check(near(cloud->y(0), (0.0 - 2.0) * 4.0 / 200.0, 1e-5), "Y=(v-cy)*Z/fy",
                  std::to_string(cloud->y(0)));
            check(near(cloud->z(0), 4.0, 1e-6), "Z=depth", std::to_string(cloud->z(0)));
        }
    }

    std::printf("== 结果：%d 项通过，%d 项失败 ==\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
