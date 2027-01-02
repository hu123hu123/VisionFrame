# 示例工程

十四个可直接打开的示例，按用途分在四个文件夹里，**覆盖全部 55 个工具**：

| 文件夹 | 内容 |
|---|---|
| `01_2D图像处理/` | 二值化 / 斑点 / 滤波增强 / 算术与几何量测（4 个） |
| `02_2D定位与测量/` | 模板匹配、特征匹配、边缘/直线/圆查找（1 个） |
| `03_3D点云检测/` | 点云预处理、平面/高度/体积、几何体与截面、3D PatMax、深度图与点云变换、深度图驱动 3D 检测（6 个） |
| `04_流程与通信/` | ToolBlock 容器与 C# 脚本、条件分支、通信收发（3 个） |

双击 `.vfproj` 或用 `VisionFrame.exe <工程路径>` 打开，点「运行」看结果；无头模式用
`VisionFrame.exe --headless "Examples/<分类>/<示例>.vfproj"`（进程常驻，看输出后自行结束）。

## 01_2D图像处理

| 示例 | 图片 | 处理链路 | 结果（输出图在 `out/`） |
|---|---|---|---|
| `01_零件计数.vfproj` | `images/part_measure.png` | 灰度 → 二值化 → 斑点分析 → 格式化 → 保存 | `out/01_result.png`：框出零件并输出 `parts=1` |
| `02_表面缺陷.vfproj` | `images/defect_plate.png` | 灰度 → 二值化 → 斑点分析（找暗区）→ 格式化 → 保存 | `out/02_result.png`：框出 5 处缺陷并输出 `defects=5` |
| `03_图像滤波与增强.vfproj` | `images/part_measure.png` | 图像源 → 高斯滤波 → 形态学开运算 → 亮度/对比度/伽马 → CLAHE 直方图均衡 → 转灰度 → 水平镜像 → 缩放 75% → 保存 | `out/03_filter_enhance.png`（675×450，覆盖 ImageBlur / Morphology / ImageEnhance / Histogram / ColorConvert / Mirror / Resize） |
| `04_图像算术与几何量测.vfproj` | `images/part_measure.png` | 灰度 → 加法常数 20 → 仿射变换 → ROI 抓取 → 保存；另一路两点距离 + 三点角度 → 格式化 → 保存 | `out/04_geom.png`（360×240）、`out/04_measure.png`；`dist=261.0`、`angle=26.3°` |

## 02_2D定位与测量

| 示例 | 图片 | 处理链路 | 结果 |
|---|---|---|---|
| `05_模板匹配与特征定位.vfproj` | `images/align_target.png`、`images/blox.jpg`、`images/part_measure.png` | 形状模板匹配（内嵌 170×170 模板）；ORB 特征匹配（内嵌 180×180 模板）；边缘查找（直线卡尺图形）；直线查找；圆查找 | `out/05_template.png`：`score=1.00 @(393,245)`；`out/05_feature.png`：`matches=62 score=1.00`；`out/05_edgefind.png`：`edges=20 angle=0.00°`；`out/05_linefind.png`：`lines=5 angle=0.01°`；`out/05_circle.png`：`circles=1 r=46.4 @(320,300)` |

## 03_3D点云检测

| 示例 | 数据 | 处理链路 | 结果 |
|---|---|---|---|
| `06_点云预处理与高度图.vfproj` | `data3d/rabbit.pcd` | 点云读取 → 体素降采样（0.004）→ 离群点去除 → 点云转高度图 / 点云保存 | `out/06_cloud.pcd`：滤波后 3879 点（3D 工具不再输出伪彩图，表面直接在 3D 视窗查看） |
| `07_平面高度体积量测.vfproj` | `data3d/plane_with_box.xyz`、`plane_tilted.xyz` | 平面分割（取基准面内点）→ 平面估计器（`fitMethod=Area` 整图拟合，`Plane` 终端接高度/体积的 `BasePlane`）→ 高度计算（全点云 / 剩余点云两路，`planeSide=1`，点云走 `InputCloud`）→ 体积计算（`minimumHeightThreshold=0.001`）→ 平面角度量测 → 点云距离量测 | 平面 `rms=0.00010`、法向 Z=1；全点云高度 `-0.0004~0.0304 m`（均值 0.0051）；台阶（剩余点云）高度 `0.0022~0.0304 m`（`UsedPixels=8201` 点）；体积 `0.000196 m³`（`u=8201 c=34122`）；夹角 `20.00°`；台阶到基准面距离 `0.0021/0.0211/0.0303 m`；对应 `out/07_plane.png`、`07_height.png`、`07_top_height.png`、`07_volume.png`、`07_angle.png`、`07_distance.png` |
| `08_几何体与截面拟合.vfproj` | `data3d/sphere.xyz`、`cylinder.xyz`、`circle.xyz`、`line.xyz`、`cluster_scene.xyz` | 几何体拟合（球 / 圆柱 / 圆）→ 直线拟合 → 横截面（`profileRegionShape=0` 仿射矩形区域切倾斜直线点云，点云走 `InputCloud`，运算符 `ExtractLineSegment1` + `ExtractPoint1`）→ 欧氏聚类 → 最大簇保存 | 球 `r=0.0300`、圆柱 `r=0.0200`、圆 `cx=0.0500 r=0.0300`；直线 `d=(0.9172,0.3062,0.2550) rms=0.0001`；截面线拟合 `rmse=0.00007`、顶点 `u=0.0580`；最大簇 700 点（`out/08_largest_cluster.pcd`）；对应 `out/08_*.png` |
| `09_3D模板匹配与比对.vfproj` | `data3d/part_template.xyz`、`part_moved.xyz`、`ref_plate.xyz`、`test_plate_ng.xyz` | 点云读取 → 3D PatMax（`trainVisionDataPath` 训练模板 + `trained=true`，点云走 `InputCloud`；运行时 FPFH 粗配准 + ICP 精配准）→ 格式化位姿与 Score（`reg.Output` 点云接 `InputCloud` 渲染进结果图）→ 点云保存；另：参考平板 + 带凸点实测平板 → 点云比对 | `out/09_pose.png`：对齐点云渲染图（640×480）+ 位姿 ≈ `(0.0298, -0.0103, 0.0047)`、`Rz ≈ 20.07°`、`score ≈ 1.0`（真实施加 0.03, -0.01, 0.005 / 20°，FPFH 随机采样每次运行略有差异）；`out/09_compare.png`：`maxdev=0.0042`（真实凸点 0.004）、`meandev=0.0007`；`out/09_aligned.pcd` 8862 点 |
| `10_深度图与点云变换.vfproj` | `images/depth_scene.png`（8 位灰度深度，×4 mm）、`data3d/sphere.xyz` | 深度图 → 转灰度 → 深度图转点云 → 点云变换（平移 + 绕 Z 10°）→ 直通滤波 Z → 保存点云；另一路与球点云合并 | `depth=9600`、`pass=9600`、`merged=19600`；`out/10_pass.pcd`、`out/10_depth_pass.png`、`out/10_merge.png` |
| `14_深度图驱动3D检测.vfproj` | `data3d/step_plate_depth.png`（16 位深度）+ `step_plate_color.png`、`step_plate_visible.xyz`、`part_depth.png` + `part_color.png`、`part_moved.xyz`、`part_template.xyz` | **双支路对照**（台阶板 1.25 mm / `xOffset=yOffset=-0.1`；零件 5e-5 细栅格 / `-0.06`，两路同口径同源）。支路 A 台阶板：深度图读取 → 平面估计器（`fitMethod=1,regionShape=0`）→ 高度（`planeSide=1`）/ 体积（`minimumHeightThreshold=0.001`）/ 横截面（`profileSideXLength=0.2, profileSideYLength=0.01`，`ExtractLineSegment1`+`ExtractPoint1`）；对照路 = 点云读取（`step_plate_visible.xyz`）→ **点云转深度图**（同栅格）→ 同样 4 个工具。支路 B 零件：深度图读取 → 3D PatMax（训练模板 `part_template.xyz`，参数同 09）；对照路 = 点云读取（`part_moved.xyz` 完整点云）→ **点云转深度图**（细栅格 `xScale=yScale=5e-5`，R4 裁定：PatMax 在可见面数据上命中 0%，弃用可见面改完整点云）→ 3D PatMax；PatMax 输出点云存盘 | 两支路都进 5 主工具的 `InputImage`（深度图输入）；`out/14_depth_A_{plane,height,volume,section}.png`、`out/14_cloud_A_{plane,height,volume,section}.png`、`out/14_depth_B_patmax.png`、`out/14_cloud_B_patmax.png`、`out/14_patmax_cloud.pcd`。支路 A 阈值：法向夹角 ≤0.1°、rms 差 ≤5e-5 m、**偏移差 ≤0.2 mm**、高度 min/max/mean 差 ≤0.2 mm、`UsedPixels` 相对差 ≤1%、体积相对差 ≤2%、截面 rmse 差 ≤5e-5 m 且**顶点差 ≤1 mm**。支路 B（PatMax）受 FPFH 随机采样影响，判据按**连跑 3 次区间比区间**：**硬门禁 = 两路 score 全 1.000 + 平移差 ≤1.5 mm**；09 与 14 的 Rz 均判 **∈ [17°,23°]**（Rz 点值判据已证伪：FPFH 随机采样 + RANSAC 多盆地散布 ±3° 属 PatMax 固有特性，实测 09 三遍 17.51/18.27/20.90、14B Bd 21.06 / Bc 21.97 均落区间内）。图像文字里 `rms/nz/off` 的 `off` 就是平面偏移（`PlaneOffset`）、`x` 是截面顶点。**具体数值待 U-011 实测回填**；`FormatTool` 的 `decimals` 只有 4~6 位（比判据粗），复核时请临时提到 ≥7 位或直接读终端数值，**不得**以 `out/*.png` 逐字节相同当通过依据；支路 A 的 `out/14_*` 在显示精度内一致仅作辅证 |

## 04_流程与通信

| 示例 | 图片 | 处理链路 | 结果 |
|---|---|---|---|
| `11_容器与脚本.vfproj` | `images/part_measure.png` | 图像源 → **ToolBlock 容器**（边缘检测 + 像素统计）→ **C# 脚本**判级 → 格式化 → 保存 | `out/11_result.png`：`edge_density=3.51 level=1 ok=0` |
| `12_条件分支与延时.vfproj` | `images/part_measure.png` | 灰度 → 像素统计 → **条件判断**（Mean ≥ 100）→ **分支选择**（真：高斯滤波 / 假：亮度增强）→ 延时 20 ms → 格式化 | `out/12_logic.png`：`mean=76.9`、走真分支、`branch index=1` |
| `13_通信收发.vfproj` | 无（本机 TCP 19131 自环：服务端 `ch_a_srv` + 客户端 `ch_b_cli`） | **通信发送**（HELLO_VISION，12 字节，同步）→ **通信接收**（服务端通道） | 日志 `send first frame on ch_b_cli, bytes=12` / `receive first frame on ch_a_srv, bytes=12`（无头/GUI 均可运行，需 19131 端口未被占用） |

`04_流程与通信/judge.csx` 是 11 示例的独立脚本范例（工程里已内嵌 `code`，脚本内容随工程保存）：

```csharp
new
{
    level = Inputs["value"] > 40 ? 3.0 : (Inputs["value"] > 20 ? 2.0 : 1.0),
    ok = Inputs["value"] > 10 ? 1.0 : 0.0
}
```

脚本跑在独立 .NET 进程里（`ScriptHost`），详见 `doc/script-tool.md`；需要本机有 .NET 运行时（宿主已设置 `RollForward=Major`，.NET 9/10 均可跑）。

## 输出与路径

- 运行结果图/点云统一输出到 `Examples/out/`（每次运行覆盖，`out/` 被 `.gitignore` 忽略，不存在时由写文件工具自动创建）。整个 `Examples/` 拷到别的设备/路径下可直接运行。
- 工程里的输入/输出路径都写成**相对软件目录（VisionFrame.exe 所在目录）**的相对路径（如 `Examples/images/part_measure.png`、`Examples/data3d/plane_with_box.xyz`、`Examples/out/07_height.png`）；加载/保存工程时由界面层按软件目录与相对路径互转，工具本体只接收绝对路径，填绝对路径的写法同样兼容。因此工程放在分类文件夹里不影响路径解析。

## 关于 3D 示例数据（`data3d/`）

由脚本 `data3d/generate_examples.py` 合成的 ASCII 点云（单位米，坐标系与工具约定一致），
1.25 mm 点距的均匀抖动网格 + 约 0.1 mm 高斯噪声；台阶 / 凸台 / 平板均补齐竖直侧壁。
固定随机种子可重复生成：`python data3d/generate_examples.py`（仅依赖 numpy，PNG 用标准库 zlib 手写、不引入 PIL）。

| 文件 | 内容 | 点数 |
|---|---|---|
| `rabbit.pcd` | 经典 Stanford 兔子（PCL 示例自带，不由脚本生成） | 35947 |
| `plane_with_box.xyz` | 0.2×0.2 m 基准面（z=0，整块底板）+ 0.08×0.06 m 台阶（z=0.03，带四壁），带约 0.1 mm 噪声 | 34122 |
| `plane_tilted.xyz` | 绕 Y 倾斜 20° 的平面，用于角度量测 | 9409 |
| `sphere.xyz` / `cylinder.xyz` / `circle.xyz` / `line.xyz` | 半径 0.03 球 / 半径 0.02 高 0.08 圆柱（Z 轴，侧面）/ 半径 0.03 圆 / 倾斜直线（均带噪声） | 10000 / 6500 / 720 / 800 |
| `cluster_scene.xyz` | 三个分离点团（200 / **700** / 350 点），验证最大簇选择 | 1250 |
| `part_template.xyz` / `part_moved.xyz` | 不对称台阶零件（0.08×0.05×0.015 平板 + 顶部偏置凸台），及施加 Rz=20°、平移 (0.03,-0.01,0.005) 后的点云 | 各 8862 |
| `ref_plate.xyz` / `test_plate_ng.xyz` | 0.08×0.06 m 平板（z=0.02），后者局部抬高 0.004 m（带侧壁）模拟缺陷 | 3185 / 3457 |
| `step_plate_depth.png` / `step_plate_color.png` | 台阶板的**顶视深度图**（16 位单通道，161×161，1.25 mm 栅格、原点 -0.1）+ 同尺寸 8 位对齐彩图（按高度伪彩，只为验证对齐彩色能读入） | — |
| `step_plate_visible.xyz` | 同上一张深度图的**可见面点云**（逐像素取最大 Z，相机在 +Z 侧看到的表面） | 25921 |
| `part_depth.png` / `part_color.png` | 零件深度图（2728×1748，5e-5 细栅格，有效像素 **8459**）+ 对齐彩图；与「点云转深度图」转换器**逐点同源**（同像素取 z 最小，栅格化输入用落盘 %.6f 文本读回，PNG 有效像素与工具 cvtB 实测完全相等） | — |

（零件的可见面点云 `part_visible.xyz`/`part_template_visible.xyz` 已随 R4 裁定删除：14 支路 B 改用完整点云
`part_moved.xyz` 经细栅格转换 + 模板 `part_template.xyz`，见 14 行说明。）

深度图口径（与 14 示例的「深度图读取」参数一致）：`z = raw × 2e-5 + 0`（20 µm/LSB）、无点像素写 `invalidRaw=65535`、
原点为像素 (0,0)。**台阶板**：`xScale=yScale=1.25e-3` 的顶视可见面（每像素最大 Z）。
**零件**：`xScale=yScale=5e-5` 细栅格，与「点云转深度图」转换器逐点同口径（同像素取 z 最小，
脚本按工具的 float32 坐标 + lround 语义复刻）——14 支路 B 两路因此同源，只差 16 位 z 量化（≤10 µm）。
**PatMax Rz 固有散布（精度口径）**：FPFH 随机采样 + RANSAC 多盆地使 Rz 有 **±3° 固有散布**（09 与 14 同样存在，实测 09 三遍 Rz 17.51/18.27/20.90、14B 多轮 Bd 21.06~21.14 / Bc 19.39~21.97，均落 [17°,23°]），score 与平移差稳定，故 Rz 判据用区间而非点值；16 位 z 量化（20 µm/LSB）只是次要因素。
**负 Z 处理**（台阶板）：16 位无符号装不下负值，而基准面噪声下沿到 -0.41 mm，
所以生成时把可见面 Z 下限截到 0，深度图与 `step_plate_visible.xyz` **共用同一份截断值**——支路 A 的两路因此只差
20 µm 量化（逐像素 Z 差 ≤10 µm），对照不会被数据本身的差异干扰。

3D 示例运行注意：

- 形位结果以 `out/*.png` 里的 ASCII 文字为准（文本框里的中文限制同 2D 示例）；完整数值也可在软件里双击节点看「终端」页。
- 3D 工具的参数面板是统一的 `PointCloudToolWidget`，5 个主工具按 VisionPro 9.5 编辑控件分页签显示：平面估计器=采样/配件/图形/结果；高度、体积=设置/区域/图形/结果；截面=个人资料/夹具/运算符/图形/结果；3D PatMax=训练参数/训练区域/原点/运行参数/搜索区域/图形/结果；其余 3D 工具仍用传统参数页。
- 3D 工具参数口径已对齐 VisionPro（2026-12-29 直接切换）：高度/体积的 `BasePlane` 必须连接平面估计器的 `Plane`（或截面 `CuttingPlane`）；截面参数为 `profile*` + `operators` 列表；3D PatMax 训练路径键为 `trainVisionDataPath`、运行时需 `trained=true`（或在面板里先点「训练」）；旧 `.vfproj` 参数键/旧输出终端不再兼容。
- **终端口径（P1-03 起）**：5 个主工具（平面估计 / 高度 / 体积 / 截面 / 3D PatMax）的主输入是 `InputImage`（`RangeImage` 深度图），**点云走可选输入 `InputCloud`**（两者至少连一个），`ColorImage` 是可选对齐彩图（默认隐藏，本批只做尺寸校验、不参与计算）。示例 07/08/09 用 `InputCloud` 直连点云源（基线数值不变）；`14` 两支路都走 `InputImage`（支路 A 一路直接读 16 位深度 PNG、一路用「点云转深度图」把同一份可见面点云栅格化成深度图；支路 B 一路读零件深度 PNG、一路把 `part_moved.xyz` 完整点云按 5e-5 细栅格栅格化，两路同口径同源（同像素取 z 最小，方案①））。
  新增两个 3D 工具：**「点云转深度图」**（`PointCloudToRangeTool`，点云 → 深度图，尺度全显式、同像素取最小 Z）、**「深度图读取」**（`DepthImageSourceTool`，16U/32F 单通道深度 PNG → 深度图，`colorPath` 非空才带出 `ColorImage`）。
  输出键：`UsedPixels`（原 `NumUsedPixels`）、`OutputProfile`（原 `Profile`）；高度/体积另有 `Result`（全部结果键的 JSON，默认隐藏），3D PatMax 另有 `TrainImage`/`TrainRegion`（默认隐藏）。旧名不再写映射，旧工程需重建连线。
- 显示区选择输出终端为 `PointCloud` 类型时会自动切到 3D 点云视窗；比对/高度的着色点云请把「着色」切到「原始颜色」。

## 关于图片（`images/`）

- `blox.jpg`、`digits.png`：OpenCV 官方示例图（角点检测 / 字符分割的经典素材）
- `part_measure.png`、`defect_plate.png`、`align_target.png`：脚本合成的工业场景图
  （金属零件带孔 / 带划痕与污点的表面 / 带十字靶标的定位板），方便反复调试而不依赖外部素材
- `depth_scene.png`：合成 8 位灰度深度图（320×240；像素值 ×4 mm = 深度，0 为无效），
  平台 + 凸起台阶；供 10 示例做「深度图转点云」（ImageSource 统一按彩色读入，故链路里先转灰度）
- 05 示例的两个模板（170×170 靶标区域、180×180 方块区域）以 base64 PNG 内嵌在 `.vfproj` 的 `template` 参数中（与软件面板保存格式一致）

## 两个容易踩的点（写示例时踩过）

1. **工具里的文字叠加只支持 ASCII**（`cv::putText` 限制），中文会变成 `?????`。
   中文结果请看参数面板的「终端」页或底部「块终端」。
2. **布尔参数要写 JSON 的 `true`/`false`**，写成 `1`/`0` 时 `QJsonValue::toBool()` 会返回 false
   （比如「斑点分析」的 inverse）。
