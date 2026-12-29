# 示例工程

十三个可直接打开的示例，按用途分在四个文件夹里，**覆盖全部 53 个工具**：

| 文件夹 | 内容 |
|---|---|
| `01_2D图像处理/` | 二值化 / 斑点 / 滤波增强 / 算术与几何量测（4 个） |
| `02_2D定位与测量/` | 模板匹配、特征匹配、边缘/直线/圆查找（1 个） |
| `03_3D点云检测/` | 点云预处理、平面/高度/体积、几何体与截面、3D PatMax、深度图与点云变换（5 个） |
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
| `07_平面高度体积量测.vfproj` | `data3d/plane_with_box.xyz`、`plane_tilted.xyz` | 平面分割（取基准面内点）→ 平面估计器（`fitMethod=Area` 整图拟合，`Plane` 终端接高度/体积的 `BasePlane`）→ 高度计算（全点云 / 剩余点云两路，`planeSide=1`）→ 体积计算（`minimumHeightThreshold=0.001`）→ 平面角度量测 → 点云距离量测 | 平面 `rms=0.00010`、法向 Z=1；全点云高度 `-0.0004~0.0304 m`（均值 0.0051）；台阶（剩余点云）高度 `0.0022~0.0304 m`（`used=8201` 点）；体积 `0.000196 m³`（`u=8201 c=34122`）；夹角 `20.00°`；台阶到基准面距离 `0.0021/0.0211/0.0303 m`；对应 `out/07_plane.png`、`07_height.png`、`07_top_height.png`、`07_volume.png`、`07_angle.png`、`07_distance.png` |
| `08_几何体与截面拟合.vfproj` | `data3d/sphere.xyz`、`cylinder.xyz`、`circle.xyz`、`line.xyz`、`cluster_scene.xyz` | 几何体拟合（球 / 圆柱 / 圆）→ 直线拟合 → 横截面（`profileRegionShape=0` 仿射矩形区域切倾斜直线点云，运算符 `ExtractLineSegment1` + `ExtractPoint1`）→ 欧氏聚类 → 最大簇保存 | 球 `r=0.0300`、圆柱 `r=0.0200`、圆 `cx=0.0500 r=0.0300`；直线 `d=(0.9172,0.3062,0.2550) rms=0.0001`；截面线拟合 `rmse=0.00007`、顶点 `u=0.0580`；最大簇 700 点（`out/08_largest_cluster.pcd`）；对应 `out/08_*.png` |
| `09_3D模板匹配与比对.vfproj` | `data3d/part_template.xyz`、`part_moved.xyz`、`ref_plate.xyz`、`test_plate_ng.xyz` | 点云读取 → 3D PatMax（`trainVisionDataPath` 训练模板 + `trained=true`；运行时 FPFH 粗配准 + ICP 精配准）→ 格式化位姿与 Score（`reg.Output` 点云接 `InputCloud` 渲染进结果图）→ 点云保存；另：参考平板 + 带凸点实测平板 → 点云比对 | `out/09_pose.png`：对齐点云渲染图（640×480）+ 位姿 ≈ `(0.0298, -0.0103, 0.0047)`、`Rz ≈ 20.07°`、`score ≈ 1.0`（真实施加 0.03, -0.01, 0.005 / 20°，FPFH 随机采样每次运行略有差异）；`out/09_compare.png`：`maxdev=0.0042`（真实凸点 0.004）、`meandev=0.0007`；`out/09_aligned.pcd` 8862 点 |
| `10_深度图与点云变换.vfproj` | `images/depth_scene.png`（8 位灰度深度，×4 mm）、`data3d/sphere.xyz` | 深度图 → 转灰度 → 深度图转点云 → 点云变换（平移 + 绕 Z 10°）→ 直通滤波 Z → 保存点云；另一路与球点云合并 | `depth=9600`、`pass=9600`、`merged=19600`；`out/10_pass.pcd`、`out/10_depth_pass.png`、`out/10_merge.png` |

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
- 3D 工具的参数面板是统一的 `PointCloudToolWidget`，5 个主工具按 VisionPro 9.5 编辑控件分页签显示：平面估计器=采样/配件/图形/结果；高度、体积=设置/区域/图形/结果；截面=个人资料/夹具/运算符/图形/结果；3D PatMax=训练参数/训练区域/原点/运行参数/搜索区域/图形/结果；其余 3D 工具仍用传统参数页。
- 3D 工具参数口径已对齐 VisionPro（2026-12-29 直接切换）：高度/体积的 `BasePlane` 必须连接平面估计器的 `Plane`（或截面 `CuttingPlane`）；截面参数为 `profile*` + `operators` 列表；3D PatMax 训练路径键为 `trainVisionDataPath`、运行时需 `trained=true`（或在面板里先点「训练」）；旧 `.vfproj` 参数键/旧输出终端不再兼容。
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
