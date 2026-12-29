#pragma once

#include <cmath>
#include <memory>

// =============================================================================
// 3D 平面（PinType::Plane 终端的载荷，对应 VisionPro 3D 的 Cog3DPlane）
//
// 表示：单位法向 (nx, ny, nz) + 偏移 offset，平面方程 n·p + offset = 0。
// 点到平面的带符号距离 = n·p + offset（沿法向一侧为正）。
// 与 FPointCloud 一样刻意不依赖 Qt/PCL，可随 Include/include 对外发布。
// =============================================================================
struct FPlane3D
{
    double nx{ 0.0 };
    double ny{ 0.0 };
    double nz{ 1.0 };
    double offset{ 0.0 };   // 平面方程 n·p + offset = 0

    // 归一化法向并同步缩放 offset；法向退化返回 false。
    bool normalize()
    {
        const double len = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (!(len > 1e-12))
            return false;
        nx /= len;
        ny /= len;
        nz /= len;
        offset /= len;
        return true;
    }

    // 点到平面的带符号距离（+法向一侧为正）。
    double signedDistance(double x, double y, double z) const
    {
        return nx * x + ny * y + nz * z + offset;
    }

    // 平面上距原点最近的点（原点在平面上的投影）。
    void originPoint(double& x, double& y, double& z) const
    {
        x = -offset * nx;
        y = -offset * ny;
        z = -offset * nz;
    }

    // 对应 Cog3DPlane.GetTilt()：法向与 +Z 轴夹角（弧度，0~π）。
    double tilt() const
    {
        double c = nz;
        if (c > 1.0) c = 1.0;
        if (c < -1.0) c = -1.0;
        return std::acos(c);
    }

    // 对应 Cog3DPlane.GetRotation()：法向绕 Z 轴的方位角（弧度，-π~π）。
    double rotation() const
    {
        return std::atan2(ny, nx);
    }

    bool isValid() const
    {
        const double len = std::sqrt(nx * nx + ny * ny + nz * nz);
        return std::isfinite(len) && std::fabs(len - 1.0) < 1e-6 && std::isfinite(offset);
    }
};

// 终端内实际承载的对象：std::any 内为 FPlane3DPtr。
using FPlane3DPtr = std::shared_ptr<const FPlane3D>;
