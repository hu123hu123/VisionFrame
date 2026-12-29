# 示例工程

十三个可直接打开的示例，**覆盖全部 52 个工具**：01~03 是 2D 常规链路，04~07 是 3D 点云工具（PCL），
08~13 补齐其余 2D 图像处理 / 定位 / 逻辑 / 通信与深度图/点云变换工具。
双击 `.vfproj` 或用 `VisionFrame.exe <工程路径>` 打开，点「运行」看结果。

| 示例 | 图片 | 处理链路 | 结果 |
|---|---|---|---|
| `01_零件计数.vfproj` | `part_measure.png` | 灰度 → 二值化 → 斑点分析 → 格式化 | 框出零件并输出 `parts=1` |
| `02_表面缺陷.vfproj` | `defect_plate.png` | 灰度 → 二值化 → 斑点分析（找暗区）→ 格式化 | 框出 4 处缺陷并输出 `defects=4` |
| `03_容器与脚本.vfproj` | `part_measure.png` | 图像源 → **ToolBlock 容器**（边缘检测 + 像素统计）→ **C# 脚本**判级 → 格式化 → 保存 | 输出边缘密度、等级、判定 |
| `04_点云预处理与高度图.vfproj` | `Examples/data3d/rabbit.pcd` | 点云读取 → 体素降采样 → 离群点去除 → 点云转高度图 / 点云保存 | 滤波后点云降到 3879 点；输出 `Examples/out/04_cloud.pcd`（3D 工具不再输出伪彩图，表面直接在 3D 视窗查看） |
| `05_平面高度体积量测.vfproj` | `data3d/plane_with_box.xyz`、`plane_tilted.xyz` | 平面分割（基准面）→ 平面拟合 → 高度计算（整体 / 以基准面为参考）→ 体积计算 → 平面角度量测 → 点云距离量测 | 基准面平面度 0.00044；台阶高 0.0304 m；体积 0.000153 m³；斜面夹角 20.00°；台阶（含侧壁）到基准面距离 0.0021~0.0303 m |
| `06_几何体与截面拟合.vfproj` | `data3d/sphere.xyz`、`cylinder.xyz`、`circle.xyz`、`line.xyz`、`cluster_scene.xyz` | 几何体拟合（球 / 圆柱 / 圆）→ 直线拟合 → 截面提取 → 欧氏聚类 → 最大簇保存 | 球 r=0.0300、圆柱 r=0.0200、圆 cx=0.0500 r=0.0300；直线方向 (0.9172,0.3062,0.2550)；截面 0.0402×0.0404；最大簇 700 点 |
| `07_3D模板匹配与比对.vfproj` | `data3d/part_template.xyz`、`part_moved.xyz`、`ref_plate.xyz`、`test_plate_ng.xyz` | 点云读取 → 3D 模板匹配（FPFH 粗配准 + ICP 精配准）→ 格式化位姿 → 点云保存；另：参考平板 + 带凸点实测平板 → 点云比对 | 位姿 (0.0304, -0.0102, 0.0047) / yaw 20.78°（真实施加 0.03, -0.01, 0.005 / 20°）；比对 maxdev=0.0042（真实凸点 0.004），mean=0.0007 |
| `08_图像滤波与增强.vfproj` | `part_measure.png` | 图像源 → **高斯滤波 → 形态学开运算 → 亮度/对比度/伽马 → CLAHE 直方图均衡 → 转灰度 → 水平镜像 → 缩放** → 保存 | 链式处理结果 `out/08_filter_enhance.png`（覆盖 ImageBlur / Morphology / ImageEnhance / Histogram / ColorConvert / Mirror / Resize） |
| `09_图像算术与几何量测.vfproj` | `part_measure.png` | 灰度 → **加法常数 20 → 仿射变换 → ROI 抓取** → 保存；另一路 **两点距离量测 + 三点角度量测** → 格式化 → 保存 | `dist=261.0`、`angle=26.3°`；`out/09_geom.png` 为 360×240 仿射裁剪图（覆盖 ImageArithmetic / AffineTransform / ImageShot / DistanceMeasure / AngleMeasure） |
| `10_模板匹配与特征定位.vfproj` | `align_target.png`、`blox.jpg`、`part_measure.png` | 形状模板匹配（内置 170×170 模板）→ 格式化；ORB 特征匹配（内置 180×180 模板）→ 格式化；**边缘查找 / 直线查找 / 圆查找** → 格式化 | 模板 score=1.00 @(393,245)；特征 inliers=62 score=1.00；边缘 382 点；直线 20 条；圆 2 个 r=42.3（覆盖 TemplateMatch / FeatureMatch / EdgeFind / LineFind / CircleFind） |
| `11_条件分支与延时.vfproj` | `part_measure.png` | 灰度 → 像素统计 → **条件判断（Mean ≥ 100 为假值链路可切换）→ 分支选择（真：高斯滤波 / 假：亮度增强）→ 延时 20ms** → 格式化 | mean=76.9、branch=76.9（走真分支滤波）、branch index=1（覆盖 Condition / Branch / Delay） |
| `12_通信收发.vfproj` | 无（本机 TCP 19131 自环：服务端 ch_a_srv + 客户端 ch_b_cli） | **通信发送**（HELLO_VISION，12 字节，同步）→ **通信接收**（服务端通道） | 日志 `send first frame ... bytes=12` / `receive first frame ... bytes=12`（覆盖 CommSend / CommReceive；无头/GUI 均可运行，需未被占用的 19131 端口） |
| `13_深度图与点云变换.vfproj` | `Examples/images/depth_scene.png`（8 位灰度深度，×4mm）、`data3d/sphere.xyz` | 深度图 → 转灰度 → **深度图转点云 → 点云变换（平移+绕 Z 10°）→ 直通滤波 Z** → 保存点云/结果文字图；另一路与球点云 **合并** → 结果文字图 | depth=9600、pass=9600、merged=19600 点；`Examples/out/13_pass.pcd`、`Examples/out/13_depth_pass.png`、`Examples/out/13_merge.png`（后两张为格式化文字结果图；覆盖 DepthToCloud / PointCloudTransform / PointCloudPassThrough / PointCloudMerge） |

运行结果图/点云在 `out/`（每次运行覆盖，目录不存在时自动创建；整个 `Examples/` 拷到别的设备/路径下可直接运行）。3D 示例的数值由 Format 工具生成文字卡片并保存为 PNG，汇总在 `out/0x_*.png`；点云结果另存 `.pcd`。

> 工程里的输入/输出路径都写成**相对软件目录（VisionFrame.exe 所在目录）**的相对路径（如 `Examples/images/part_measure.png`、`Examples/data3d/plane_with_box.xyz`、`Examples/out/05_height.png`）；加载/保存工程时由界面层按软件目录与相对路径互转，工具本体只接收绝对路径，填绝对路径的写法同样兼容。

## 关于 3D 示例数据（`data3d/`）

由脚本 `data3d/generate_examples.py` 合成的 ASCII 点云（单位米，坐标系与工具约定一致），
1.25 mm 点距的均匀抖动网格 + 约 0.1 mm 高斯噪声；台阶 / 凸台 / 平板均补齐竖直侧壁。
固定随机种子可重复生成：`python data3d/generate_examples.py`（仅依赖 numpy）。

| 文件 | 内容 | 点数 |
|---|---|---|
| `rabbit.pcd` | 经典 Stanford 兔子（PCL 示例自带，不由脚本生成） | 35947 |
| `plane_with_box.xyz` | 0.2×0.2 m 基准面（z=0，整块底板）+ 0.08×0.06 m 台阶（z=0.03，带四壁），带约 0.1 mm 噪声 | 34122 |
| `plane_tilted.xyz` | 绕 Y 倾斜 20° 的平面，用于角度量测 | 9409 |
| `sphere.xyz` / `cylinder.xyz` / `circle.xyz` / `line.xyz` | 半径 0.03 球 / 半径 0.02 高 0.08 圆柱（Z 轴，侧面）/ 半径 0.03 圆 / 倾斜直线（均带噪声） | 10000 / 6500 / 720 / 800 |
| `cluster_scene.xyz` | 三个分离点团（200 / **700** / 350 点），验证最大簇选择 | 1250 |
| `part_template.xyz` / `part_moved.xyz` | 不对称台阶零件（0.08×0.05×0.015 平板 + 顶部偏置凸台），及施加 Rz=20°、平移 (0.03,-0.01,0.005) 后的点云 | 各 8862 |
| `ref_plate.xyz` / `test_plate_ng.xyz` | 0.08×0.06 m 平板（z=0.02），后者局部抬高 0.004 m（带侧壁）模拟缺陷 | 3185 / 3457 |

3D 示例运行注意：

- 形位结果以 `out/*.png` 里的 ASCII 文字为准（文本框里的中文限制同 2D 示例）；完整数值也可在软件里双击节点看「终端」页。
- 3D 工具的参数面板是统一的 `PointCloudToolWidget`，按工具类型显示对应的参数页。
- 显示区选择输出终端为 `PointCloud` 类型时会自动切到 3D 点云视窗；比对/高度的着色点云请把「着色」切到「原始颜色」。

## 关于图片

- `blox.jpg`、`digits.png`：OpenCV 官方示例图（角点检测 / 字符分割的经典素材）
- `part_measure.png`、`defect_plate.png`、`align_target.png`：脚本合成的工业场景图
  （金属零件带孔 / 带划痕与污点的表面 / 带十字靶标的定位板），方便反复调试而不依赖外部素材
- `depth_scene.png`：合成 8 位灰度深度图（320×240；像素值 ×4 mm = 深度，0 为无效），
  平台 + 凸起台阶；供 13 示例做「深度图转点云」（ImageSource 统一按彩色读入，故链路里先转灰度）
- 10 示例的两个模板（170×170 靶标区域、180×180 方块区域）以 base64 PNG 内嵌在 `.vfproj` 的 `template` 参数中（与软件面板保存格式一致）

## 两个容易踩的点（写示例时踩过）

1. **工具里的文字叠加只支持 ASCII**（`cv::putText` 限制），中文会变成 `?????`。
   中文结果请看参数面板的「终端」页或底部「块终端」。
2. **布尔参数要写 JSON 的 `true`/`false`**，写成 `1`/`0` 时 `QJsonValue::toBool()` 会返回 false
   （比如「斑点分析」的 inverse）。

## 03 的脚本

`judge.csx` 是一个普通 C# 脚本，最后表达式的值就是输出：

```csharp
new
{
    level = Inputs["value"] > 40 ? 3.0 : (Inputs["value"] > 20 ? 2.0 : 1.0),
    ok = Inputs["value"] > 10 ? 1.0 : 0.0
}
```

脚本跑在独立 .NET 进程里，详见 `doc/script-tool.md`。
