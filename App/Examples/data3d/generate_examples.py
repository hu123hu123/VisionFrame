#!/usr/bin/env python3
"""合成 3D 示例点云与深度图（data3d/*.xyz、*.png）。

生成 App/Examples/data3d 下的全部 .xyz 示例点云与 14 示例用的 16 位深度图 /
对齐彩色图（rabbit.pcd 为 PCL 自带，不在本脚本生成）。几何尺寸与各示例工程
（05/06/07/13/14）的说明一致，单位为米。

采样方式：均匀抖动网格（每面点距 1.25 mm）+ 约 0.1 mm 高斯噪声，模拟结构光 /
线激光扫描得到的有序表面点云；台阶、凸台、平板侧面补全竖直壁面、不再有底面
穿透点，便于 3D 视窗做表面重建显示。所有数据由固定随机种子生成，可重复复现。

深度图口径（与 14 示例的深度图读取参数一致）：16 位单通道 PNG、
z = raw*zScale + zOffset（zScale=2e-5，zOffset=0）、无点像素写 invalidRaw=65535。
台阶板为 1.25 mm 栅格的顶视可见面（每像素最大 Z），与 step_plate_visible.xyz 同源；
零件为 5e-5 细栅格、与「点云转深度图」转换器逐点同口径（同像素取 z 最小），
供 14 示例做「深度图路 vs 点云路」对照。

用法：
    python generate_examples.py
"""
import os
import struct
import zlib

import numpy as np

OUT_DIR = os.path.dirname(os.path.abspath(__file__))
H = 1.25e-3        # 网格点距（米）
JITTER = 0.15      # 网格抖动幅度（占点距比例）
NOISE = 1.0e-4     # 坐标噪声 sigma（米）

# 深度图编码：16 位单通道，z = raw*zScale + zOffset（zOffset=0，故负 Z 无法表示）
Z_SCALE = 2e-5     # 20 µm/LSB
Z_OFFSET = 0.0
INVALID_RAW = 65535

EX = np.array([1.0, 0.0, 0.0])
EY = np.array([0.0, 1.0, 0.0])
EZ = np.array([0.0, 0.0, 1.0])


def grid(lo, hi, h=H):
    n = int(round((hi - lo) / h))
    return np.linspace(lo, hi, n + 1)


def save_xyz(name, pts):
    path = os.path.join(OUT_DIR, name)
    np.savetxt(path, np.asarray(pts, dtype=np.float64), fmt="%.6f")
    print(f"  {name:24s} {len(pts):6d} pts")


def save_png(name, arr):
    """手写 PNG（只用 zlib+struct，不引入 PIL）：二维 uint16 存 16 位灰度，三维 uint8 存 8 位 RGB。"""
    arr = np.ascontiguousarray(arr)
    h, w = arr.shape[:2]
    if arr.ndim == 2:
        bit_depth, color_type, raw = 16, 0, arr.astype(">u2").tobytes()
    else:
        bit_depth, color_type, raw = 8, 2, arr.astype(np.uint8).tobytes()
    stride = len(raw) // h
    # 每行前缀 1 字节 filter 类型 0（None）：扫描线不做行内预测，压缩率略低但实现最短
    scanlines = b"".join(b"\x00" + raw[i * stride:(i + 1) * stride] for i in range(h))

    def chunk(tag, data):
        return (struct.pack(">I", len(data)) + tag + data
                + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))

    with open(os.path.join(OUT_DIR, name), "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n"
                + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, bit_depth, color_type, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(scanlines, 9))
                + chunk(b"IEND", b""))
    print(f"  {name:24s} {w}x{h} {bit_depth}bit")


def visible_surface(pts, x0, y0):
    """顶视可见面：按 H 栅格取每像素最大 Z（相机在 +Z 侧看到的表面），返回 (z 栅格, 有效掩码)。

    栅格原点 (x0, y0) 对应像素 (0,0)，与 14 示例的 xOffset/yOffset 一致。
    """
    u = np.rint((pts[:, 0] - x0) / H).astype(int)
    v = np.rint((pts[:, 1] - y0) / H).astype(int)
    w, h = int(u.max()) + 1, int(v.max()) + 1
    z = np.full((h, w), -np.inf)
    np.maximum.at(z, (v, u), pts[:, 2])
    valid = np.isfinite(z)
    return z, valid


def range_raster_minz(pts, x0, y0, scale):
    """与 PointCloudToRangeTool（FRangeImage::fromPointCloud：ScaleOffset + MinZ 竞争 + 自动宽高）
    逐点同口径的栅格化，返回 (z 栅格, 有效掩码)。

    两处容易踩的坑：
    - FPointCloud 坐标是 float32，先转 float32 再进投影，否则边界点与工具差 1 像素（ValidPixels 8463≠8459）；
    - lround 是远离零取整，不能用 np.rint（银行家舍入）。
    """
    p32 = pts.astype(np.float32)
    fu = (p32[:, 0].astype(np.float64) - x0) / scale
    fv = (p32[:, 1].astype(np.float64) - y0) / scale
    ok = (np.isfinite(fu) & np.isfinite(fv) & np.isfinite(p32[:, 2])
          & (fu >= -0.5) & (fv >= -0.5) & (fu <= 65535.5) & (fv <= 65535.5))
    u = np.where(fu >= 0, np.floor(fu + 0.5), -np.floor(-fu + 0.5)).astype(int)
    v = np.where(fv >= 0, np.floor(fv + 0.5), -np.floor(-fv + 0.5)).astype(int)
    ok &= (u >= 0) & (v >= 0) & (u <= 65535) & (v <= 65535)
    u, v, z = u[ok], v[ok], p32[ok, 2].astype(np.float64)
    g = np.full((int(v.max()) + 1, int(u.max()) + 1), np.inf)
    np.minimum.at(g, (v, u), z)
    return g, np.isfinite(g)


def depth_raw(z, valid):
    """z 栅格 → 16 位 raw；无效像素写 INVALID_RAW（raw 上限留 1 给有效值，避免与无效值撞码）。"""
    raw = np.rint((z - Z_OFFSET) / Z_SCALE)
    return np.where(valid, np.clip(raw, 0, INVALID_RAW - 1), INVALID_RAW).astype(np.uint16)


def color_by_height(z, valid):
    """按高度做蓝→黄伪彩（对齐彩图只为验证「彩色图与深度图同尺寸读入」，不含语义）。"""
    lo, hi = z[valid].min(), z[valid].max()
    t = np.clip((np.where(valid, z, lo) - lo) / max(hi - lo, 1e-9), 0.0, 1.0)
    rgb = np.stack([60 + 195 * t, 40 + 180 * t, 200 - 180 * t], axis=-1).astype(np.uint8)
    rgb[~valid] = 0
    return rgb


def visible_xyz(z, valid, x0, y0):
    """可见面 z 栅格 → 点云（XY 落在栅格上，与深度图换算出的点云同一坐标系）。"""
    h, w = z.shape
    v, u = np.meshgrid(np.arange(h), np.arange(w), indexing="ij")
    return np.c_[x0 + u[valid] * H, y0 + v[valid] * H, z[valid]]


def rect_face(origin, u_axis, v_axis, u_vals, v_vals, rng, mask=None, amount=JITTER):
    """矩形面上的抖动网格点：origin + u*u_axis + v*v_axis。

    mask(u, v) 按未抖动参数筛选要保留的网格点。
    """
    U, V = np.meshgrid(u_vals, v_vals, indexing="ij")
    Uj = U + rng.uniform(-amount * H, amount * H, U.shape)
    Vj = V + rng.uniform(-amount * H, amount * H, V.shape)
    P = (np.asarray(origin, float)[None, None, :]
         + Uj[..., None] * np.asarray(u_axis, float)[None, None, :]
         + Vj[..., None] * np.asarray(v_axis, float)[None, None, :])
    P = P.reshape(-1, 3)
    if mask is not None:
        keep = mask(U, V).reshape(-1)
        P = P[keep]
    return P


def with_noise(pts, rng, sigma=NOISE):
    return pts + rng.normal(0.0, sigma, pts.shape)


def make_plane_with_box(rng):
    """0.2×0.2 m 基准面（z=0，整块平板）+ 0.08×0.06 m 台阶（z=0.03），台阶带四壁。

    基准面按整块平板铺满（含台阶下方）；四壁自 z=2.5 mm 起采样、底边留 2.5 mm，
    避免壁点落入 05 示例平面分割的 1.5 mm 阈值、把基准面平面度读数拉大。
    """
    xs = grid(-0.1, 0.1)
    ys = grid(-0.1, 0.1)
    X, Y = np.meshgrid(xs, ys, indexing="ij")
    Xj = X + rng.uniform(-JITTER * H, JITTER * H, X.shape)
    Yj = Y + rng.uniform(-JITTER * H, JITTER * H, Y.shape)
    base = np.c_[Xj.ravel(), Yj.ravel(), np.zeros(X.size)]

    # 台阶顶面
    xt = grid(-0.04, 0.04)
    yt = grid(-0.03, 0.03)
    top = rect_face((0, 0, 0.03), EX, EY, xt, yt, rng)

    # 台阶四壁：z 从 0.0025 到 0.02875（顶边由顶面边界点提供）
    zs = 0.0025 + H * np.arange(0, 22)
    xs_b = grid(-0.04, 0.04)
    ys_b = grid(-0.03, 0.03)
    walls = [
        rect_face(( 0.04, 0, 0), EY, EZ, ys_b, zs, rng),
        rect_face((-0.04, 0, 0), EY, EZ, ys_b, zs, rng),
        rect_face((0,  0.03, 0), EX, EZ, xs_b, zs, rng),
        rect_face((0, -0.03, 0), EX, EZ, xs_b, zs, rng),
    ]
    return with_noise(np.vstack([base, top] + walls), rng)


def make_plane_tilted(rng):
    """绕 Y 倾斜 20° 的平面（z = x*tan20°），0.12×0.12 m。"""
    xs = grid(-0.06, 0.06)
    ys = grid(-0.06, 0.06)
    X, Y = np.meshgrid(xs, ys, indexing="ij")
    Xj = X + rng.uniform(-JITTER * H, JITTER * H, X.shape)
    Yj = Y + rng.uniform(-JITTER * H, JITTER * H, Y.shape)
    Z = Xj * np.tan(np.radians(20.0))
    return with_noise(np.c_[Xj.ravel(), Yj.ravel(), Z.ravel()], rng)


def make_sphere(rng):
    """球心 (0,0,0.03)、半径 0.03 的球面（Fibonacci 均匀采样）。"""
    n = 10000
    i = np.arange(n) + 0.5
    phi = np.arccos(1.0 - 2.0 * i / n)
    theta = np.pi * (1.0 + np.sqrt(5.0)) * i
    d = np.c_[np.cos(theta) * np.sin(phi),
              np.sin(theta) * np.sin(phi),
              np.cos(phi)]
    rr = 0.03 + rng.normal(0.0, NOISE, (n, 1))
    return np.array([0.0, 0.0, 0.03]) + d * rr


def make_cylinder(rng):
    """Z 轴圆柱侧面：半径 0.02、高 0.08。"""
    nth, nz = 100, 65
    th0 = np.arange(nth) * (2.0 * np.pi / nth)
    z0 = np.linspace(0.0, 0.08, nz)
    TH, Z = np.meshgrid(th0, z0, indexing="ij")
    TH = TH + rng.uniform(-JITTER, JITTER, TH.shape) * (2.0 * np.pi / nth)
    Z = Z + rng.uniform(-JITTER, JITTER, Z.shape) * H
    r = 0.02 + rng.normal(0.0, NOISE, TH.shape)
    return np.c_[(r * np.cos(TH)).ravel(),
                 (r * np.sin(TH)).ravel(),
                 (Z + rng.normal(0.0, NOISE, Z.shape)).ravel()]


def make_circle(rng):
    """z=0.01 平面内的圆：圆心 (0.05,-0.05)、半径 0.03，720 点等弧长。"""
    n = 720
    th = np.arange(n) * (2.0 * np.pi / n)
    r = 0.03 + rng.normal(0.0, 8e-5, n)
    return np.c_[0.05 + r * np.cos(th),
                 -0.05 + r * np.sin(th),
                 0.01 + rng.normal(0.0, 8e-5, n)]


def make_line(rng):
    """从原点出发、方向 (0.917,0.306,0.255)、长 0.12 m 的线段，800 点等距。"""
    n = 800
    d = np.array([0.917, 0.306, 0.255])
    d = d / np.linalg.norm(d)
    t = np.linspace(0.0, 0.12, n)[:, None]
    return t * d[None, :] + rng.normal(0.0, 8e-5, (n, 3))


def make_cluster_scene(rng):
    """三个分离的均匀实心球点团：200 / 700 / 350 点。"""
    def ball(center, n, radius=0.014):
        v = rng.normal(size=(n, 3))
        v /= np.linalg.norm(v, axis=1, keepdims=True)
        r = radius * rng.random(n) ** (1.0 / 3.0)
        return np.asarray(center, float)[None, :] + v * r[:, None]

    return np.vstack([
        ball((0.0, 0.0, 0.0), 200),
        ball((0.12, 0.0, 0.0), 700),
        ball((0.0, 0.12, 0.0), 350),
    ])


def make_part_template(rng):
    """不对称台阶零件：0.08×0.05×0.015 平板 + 顶部凸台 [0.015,0.035]×[0.005,0.020]×[0.015,0.040]。"""
    xs = grid(-0.04, 0.04)
    ys = grid(-0.025, 0.025)
    zs = grid(0.0, 0.015)
    xs_b = grid(0.015, 0.035)
    ys_b = grid(0.005, 0.020)
    zs_b = grid(0.015, 0.040)

    def outside_boss(U, V):
        inside = ((U >= 0.015 - 1e-9) & (U <= 0.035 + 1e-9)
                  & (V >= 0.005 - 1e-9) & (V <= 0.020 + 1e-9))
        return ~inside

    zs_in = zs[1:-1]          # 平板侧壁去掉顶/底边（由顶面/底面提供）
    zs_bs = zs_b[:-1]         # 凸台侧壁含底边 z=0.015（平板顶面在此挖洞），去顶边
    faces = [
        rect_face((0, 0, 0.015), EX, EY, xs, ys, rng, mask=outside_boss),  # 平板顶面
        rect_face((0, 0, 0.000), EX, EY, xs, ys, rng),                      # 平板底面
        rect_face((0, -0.025, 0), EX, EZ, xs, zs_in, rng),                  # 平板四侧
        rect_face((0,  0.025, 0), EX, EZ, xs, zs_in, rng),
        rect_face((-0.04, 0, 0), EY, EZ, ys, zs_in, rng),
        rect_face(( 0.04, 0, 0), EY, EZ, ys, zs_in, rng),
        rect_face((0, 0, 0.040), EX, EY, xs_b, ys_b, rng),                  # 凸台顶面
        rect_face((0.015, 0, 0), EY, EZ, ys_b, zs_bs, rng),                 # 凸台四侧
        rect_face((0.035, 0, 0), EY, EZ, ys_b, zs_bs, rng),
        rect_face((0, 0.005, 0), EX, EZ, xs_b, zs_bs, rng),
        rect_face((0, 0.020, 0), EX, EZ, xs_b, zs_bs, rng),
    ]
    return with_noise(np.vstack(faces), rng)


def make_part_moved(template, rng):
    """part_template 施加 Rz=20°、平移 (0.03,-0.01,0.005)（同一组点，无额外噪声）。"""
    th = np.radians(20.0)
    c, s = np.cos(th), np.sin(th)
    R = np.array([[c, -s, 0.0],
                  [s,  c, 0.0],
                  [0.0, 0.0, 1.0]])
    t = np.array([0.03, -0.01, 0.005])
    return template @ R.T + t[None, :]


def make_ref_plate(rng):
    """0.08×0.06 m 平板（z=0.02）。"""
    xs = grid(-0.04, 0.04)
    ys = grid(-0.03, 0.03)
    P = rect_face((0, 0, 0.02), EX, EY, xs, ys, rng)
    return with_noise(P, rng, 5e-5)


def make_test_plate_ng(rng):
    """同参考平板，但 [0.005,0.025]×[-0.005,0.015] 区域局部抬高 0.004 m（带侧壁）。"""
    xs = grid(-0.04, 0.04)
    ys = grid(-0.03, 0.03)
    X, Y = np.meshgrid(xs, ys, indexing="ij")
    raised = ((X >= 0.005 - 1e-9) & (X <= 0.025 + 1e-9)
              & (Y >= -0.005 - 1e-9) & (Y <= 0.015 + 1e-9))
    Xj = X + rng.uniform(-JITTER * H, JITTER * H, X.shape)
    Yj = Y + rng.uniform(-JITTER * H, JITTER * H, Y.shape)
    Z = np.where(raised, 0.024, 0.020)
    plane = np.c_[Xj.ravel(), Yj.ravel(), Z.ravel()]

    xs_b = grid(0.005, 0.025)
    ys_b = grid(-0.005, 0.015)
    zs_b = 0.020 + H * np.arange(0, 4)      # 0.0200 .. 0.02375（顶边由凸起顶面提供）
    walls = [
        rect_face((0.005, 0, 0), EY, EZ, ys_b, zs_b, rng),
        rect_face((0.025, 0, 0), EY, EZ, ys_b, zs_b, rng),
        rect_face((0, -0.005, 0), EX, EZ, xs_b, zs_b, rng),
        rect_face((0,  0.015, 0), EX, EZ, xs_b, zs_b, rng),
    ]
    return with_noise(np.vstack([plane] + walls), rng, 5e-5)


def main():
    print(f"生成 3D 示例点云 -> {OUT_DIR}")
    box = make_plane_with_box(np.random.default_rng(101))
    save_xyz("plane_with_box.xyz", box)
    save_xyz("plane_tilted.xyz", make_plane_tilted(np.random.default_rng(102)))
    save_xyz("sphere.xyz", make_sphere(np.random.default_rng(103)))
    save_xyz("cylinder.xyz", make_cylinder(np.random.default_rng(104)))
    save_xyz("circle.xyz", make_circle(np.random.default_rng(105)))
    save_xyz("line.xyz", make_line(np.random.default_rng(106)))
    save_xyz("cluster_scene.xyz", make_cluster_scene(np.random.default_rng(107)))
    tpl = make_part_template(np.random.default_rng(108))
    save_xyz("part_template.xyz", tpl)
    moved = make_part_moved(tpl, np.random.default_rng(108))
    save_xyz("part_moved.xyz", moved)
    save_xyz("ref_plate.xyz", make_ref_plate(np.random.default_rng(109)))
    save_xyz("test_plate_ng.xyz", make_test_plate_ng(np.random.default_rng(110)))

    # ---- 14 示例：深度 PNG + 对齐彩图 ----
    # 台阶板：顶视可见面（每像素最大 Z）+ 1.25 mm 栅格，与 step_plate_visible.xyz 同源（支路 A 对照）
    # 零件：与 cvtB 转换器完全同口径（同像素取 z 最小 + 5e-5 细栅格），dsB 读 PNG 与点云路逐点同源（R4 方案①）
    print(f"生成深度图（zScale={Z_SCALE:g}, invalidRaw={INVALID_RAW}）-> {OUT_DIR}")
    scenes = (("step_plate", box, -0.1, H), ("part", moved, -0.06, 5e-5))
    for prefix, pts, x0, s in scenes:
        if prefix == "step_plate":
            z, valid = visible_surface(pts, x0, x0)
            # 16 位编码表示不了负 Z（基准面噪声下沿约 -0.4 mm）：深度图与可见面点云共用截断后的 Z
            z = np.maximum(z, Z_OFFSET)
            save_xyz("step_plate_visible.xyz", visible_xyz(z, valid, x0, x0))
        else:
            # 与工具真正同源（评审 P2①）：栅格化输入用落盘后的 %.6f 文本读回（save_xyz 的 µm 舍入
            # 也参与 MinZ 竞争），不用内存数组——工具栅格化的本来就是磁盘文本
            moved_disk = np.loadtxt(os.path.join(OUT_DIR, "part_moved.xyz"))
            z, valid = range_raster_minz(moved_disk, x0, x0, s)
        save_png(f"{prefix}_depth.png", depth_raw(z, valid))
        save_png(f"{prefix}_color.png", color_by_height(z, valid))
        print(f"    {prefix}: 栅格 {z.shape[1]}x{z.shape[0]} 有效像素 {int(valid.sum())}")


if __name__ == "__main__":
    main()
