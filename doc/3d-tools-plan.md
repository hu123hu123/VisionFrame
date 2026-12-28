# 3D 点云工具规划与实现（PCL 1.14）

> 对标 Insnex InsWorks VDE 的 3D 工具集（官宣 65+ 3D 算子：点云 / Range / 拟合 / 配准 / 体积高度量测 / 比对检测 / 多相机拼接 / 振动修正，配套「实物视窗」「3D 点云视窗」「ColorMap 视窗」）。本工程基于 **PCL 1.14**，当前已实现 **21 个 3D 工具**（第一批数据底座 9 个 + 第二批分割拟合 6 个 + 第三批配准/量测/检测 6 个）与宿主 3D 点云视窗；第四批相机标定/跟踪类属专项，见文末。

## 1. 已实现工具（共 21 个，分类「3D」，长度单位米）

程序集：`FramePointTools`（PCL 算法，无 UI）+ `FramePointToolsUI`（统一参数面板，按 `typeId` 注册 21 个编辑器）。

### 第一批：数据底座与预处理

| 工具（typeId） | 输入 → 输出终端 | 参数 | 实现 |
|---|---|---|---|
| 点云读取 `PointCloudSourceTool` | → `Output`(PointCloud)、`PointCount`(Int) | `path` | `CloudIO`：PCD（ASCII/binary）、PLY（ASCII）、XYZ/TXT |
| 点云保存 `PointCloudSaveTool` | `Input` → `Success`(Bool)、`PointCount`(Int) | `path` | `CloudIO`：按扩展名写 .pcd/.ply/.xyz/.txt |
| 点云变换 `PointCloudTransformTool` | `Input` → `Output`、`PointCount` | `tx/ty/tz`(m)、`rx/ry/rz`(°)，R=Rz·Ry·Rx | 直接矩阵变换（保留颜色） |
| 点云合并 `PointCloudMergeTool` | `InputA`、`InputB` → `Output`、`PointCount` | 无 | 直接拼接（不配准、不去重） |
| 体素降采样 `PointCloudVoxelTool` | `Input` → `Output`、`PointCount`、`InputCount` | `leafSize` | `pcl::VoxelGrid` |
| 直通滤波 `PointCloudPassThroughTool` | `Input` → `Output`、`PointCount`、`RemovedCount` | `axis`(X/Y/Z)、`min`、`max`、`negative` | `pcl::PassThrough` |
| 离群点去除 `PointCloudOutlierTool` | `Input` → `Output`、`PointCount`、`RemovedCount` | `mode`(统计/半径)、`meanK`、`stddev`、`radius`、`minNeighbors` | `StatisticalOutlierRemoval` / `RadiusOutlierRemoval` |
| 深度图转点云 `DepthToCloudTool` | `DepthImage`(Image) → `Output`、`PointCount` | `fx/fy/cx/cy`、`depthScale`(mm/单位)、`minDepth/maxDepth`(mm)、`step` | 16U/32F/8U 单通道深度图反投影（x 右、y 下、z 前） |
| 点云转高度图 `CloudToHeightTool` | `Input` → `HeightImage`(CV_32F)、`ColorImage`(CV_8UC3)、`GridWidth`、`GridHeight`、`MinZ`、`MaxZ` | `resolution`(m/px)、`minZ/maxZ`（0/0=自动） | XY 栅格化取最高点 + Jet 伪彩 |

### 第二批：分割与几何拟合

| 工具（typeId） | 输入 → 输出终端 | 参数 | 实现与约定 |
|---|---|---|---|
| 平面分割 `PointCloudPlaneSegmentTool` | `Input` → `Output`(平面内点)、`Remaining`、`PointCount`、`RemainingCount`、`NormalX/Y/Z`、`OffsetD` | `distanceThreshold`、`maxIterations` | RANSAC 主平面；系数归一化且法向 Z≥0；`Remaining` 为其余点 |
| 平面拟合 `PointCloudPlaneFitTool` | `Input` → `CenterX/Y/Z`、`NormalX/Y/Z`、`Flatness`(最大偏离)、`Rms`、`PointCount` | 无 | PCA 最小二乘（`cloudutil::fitPlaneLS`） |
| 欧氏聚类 `PointCloudClusterTool` | `Input` → `Output`(最大簇)、`Remaining`(其余簇)、`ClusterCount`、`PointCount` | `clusterTolerance`、`minClusterSize`、`maxClusterSize` | `EuclideanClusterExtraction`；颜色不保留 |
| 几何体拟合 `PointCloudShapeFitTool` | `Input` → `Output`(内点)、`CenterX/Y/Z`、`Radius`、`AxisX/Y/Z`、`InlierCount` | `mode`(球/圆柱/圆)、`distanceThreshold`、`maxIterations`、`minRadius/maxRadius`(0=不限) | 球：`SACMODEL_SPHERE`；圆柱：自动估法线半径 + `SACSegmentationFromNormals(SACMODEL_CYLINDER)`（`Center`=轴线上一点，`Axis`=轴向）；圆：自实现「平面投影 + RANSAC 三点定圆 + Kasa 最小二乘精修」（PCL 1.14 `SACMODEL_CIRCLE3D` 经 `SACSegmentation` 返回 0 内点，实测不可用） |
| 直线拟合 `PointCloudLineFitTool` | `Input` → `CentroidX/Y/Z`、`DirX/Y/Z`、`Rms`、`PointCount` | 无 | PCA 主轴方向 |
| 截面提取 `PointCloudSectionTool` | `Input` → `Output`(截面点)、`PointCount`、`Width`、`Height` | `axis`(X/Y/Z)、`position`、`thickness` | 取 \|坐标-位置\|≤厚度/2 的点；`Width/Height` 为截面内另外两轴的跨度 |

### 第三批：配准、量测与检测

| 工具（typeId） | 输入 → 输出终端 | 参数 | 实现与约定 |
|---|---|---|---|
| 3D 模板匹配 `PointCloudRegistrationTool` | `Input` → `Output`(已对齐到模板坐标系的点云)、`PoseX/Y/Z`(m)、`Roll/Pitch/Yaw`(°)、`FitnessScore`、`Converged` | `templatePath`、`leafSize`、`normalRadius`、`fpfhRadius`、`maxCorrespondenceDistance`、`maxIterations`、`icpMaxIterations` | 模板文件加载；实测/模板各自体素降采样、法线、FPFH → `SampleConsensusPrerejective` 粗配准 → `IterativeClosestPoint` 精配准。**位姿语义：模板→实测**（物体在实测坐标系中的位姿，即配准变换的逆）；`Output` 是实测→模板的对齐点云，用于叠合/比对 |
| 点云比对 `PointCloudCompareTool` | `Reference`、`Test` → `Output`(着色：合格绿 / NG 红)、`MaxDeviation`、`MeanDeviation`、`NgCount`、`Result`(Bool) | `threshold` | Test 每点到 Reference 最近距离（`KdTreeFLANN`）；`Result=true` 表示无 NG 点；`NgCount` 大于 0 不算执行失败 |
| 高度计算 `PointCloudHeightTool` | `Input`、`Reference`(可选) → `Output`(按高度 Jet 着色)、`MaxHeight`、`MinHeight`、`MeanHeight`、`Range`、`PointCount` | `distanceThreshold` | 基准面：连了 `Reference` 则对其 RANSAC 拟合，否则对 `Input` 自身拟合主平面；有符号高度（法向朝上） |
| 体积计算 `PointCloudVolumeTool` | `Input`、`Reference`(可选) → `Volume`(m³)、`BaseArea`(m²)、`MaxHeight`、`PointCount` | `gridResolution`、`distanceThreshold` | 基准面同上；按平面正交基栅格化，每格取最高点积分；**高度 ≤ `distanceThreshold` 的点视为基准面噪声死区，不计入** |
| 点云距离量测 `PointCloudDistanceTool` | `InputA`、`InputB` → `MinDistance`、`MeanDistance`、`MaxDistance`、`PointCount` | 无 | InputA 各点到 InputB 最近距离统计 |
| 平面角度量测 `PointCloudAngleTool` | `InputA`、`InputB` → `AngleDeg`(0~90°)、`CentroidDistance`、`Parallel`、`Perpendicular` | 无 | 两路各做最小二乘平面拟合；夹角为法向锐角；1° 容差判定平行/垂直 |

### 通用约定

- **伪彩图输出**：21 个 3D 工具都额外输出 `ColorImage`(Image) —— 固定 640×480 俯视（XY）伪彩图，有点云 `rgb` 用原色（高度/比对），否则按 Z 高度 Jet 色带；深色背景、16px 边距居中。可直接接「格式化」工具作为 `InputImage`，把字符结果叠在伪彩图上（示例 05/07）。
- **3D 图形类与显示窗口**：`PointCloudView` / `PointCloudCanvas` / `CloudGraphics` 已迁入 `FrameImageView` 公共显示库，宿主显示区与 `FramePointToolsUI` 共用；`CloudGraphics` 为 3D 图形叠加层（`Marker` 点标记、`Segment` 线段，关深度测试始终可见；几何体拟合会在面板视窗叠加中心点与轴线）。
  `PointCloudToolWidget.ui` 为左右分栏：左侧参数页与输出摘要、右侧 `m_displayStack` 显示窗口（`PointCloudView` ↔ `ImageViewWidget`），窗口顶部「记录」下拉列出全部输入/输出的点云与图像终端记录（`输出 · Output` / `输出 · ColorImage` / `输入 · Input`），切换记录直接回看对应载荷而不重新执行；未手动选择时执行后自动刷新默认记录：优先输出点云 → 输入点云 → 输出图像（优先 `ColorImage`）→ 输入图像；点云转高度图优先显示伪彩图。全部 3D 工具都带这个显示窗口。
- 点云终端载荷为 `FPointCloudPtr`（`std::shared_ptr<const FPointCloud>`），见 `FarmeToolBase/PointCloud.h`：`xyz` 每点 3 float + 可选 `rgb`。`PinType::PointCloud` 追加在枚举末尾，已有类型取值不变（契约 v6）。
- 读/写/变换/合并/截面/比对/高度保留或生成颜色（`rgb`）；其余滤波与 PCL 转换类工具会清空颜色（内部走 `pcl::PointCloud<pcl::PointXYZ>`）。
- 所有工具继承 `PointCloudToolBase`，失败原因通过 `LastError()`（基类 `FrameToolBase` 新增虚函数，默认空）暴露：宿主任务失败日志会附带原因，参数面板状态栏也会显示。
- 点云不随 `.vfproj` 保存（工程只存参数/文件路径），与图像工具一致。

## 2. 尚未实现的专项（第四批）

| 方向 | 说明 / 依赖 |
|---|---|
| 多相机标定与点云拼接 | 复现 VDE `MultiCameraCalibration` / `PointcloudStitching`：需要相机内外参与手眼/多相机标定结果，属标定子系统范围；当前可用「点云变换 + 点云合并」手工拼接 |
| 振动修正 | 连续帧配准（如 `VibrationCorrector`）：需要帧缓存/时序执行支持，可基于现成 3D 模板匹配串接 |
| 机器人引导输出 | 位姿转 XYZ+RPY/四元数：3D 模板匹配已输出 Pose/Roll/Pitch/Yaw，可直接经脚本/格式化下游使用 |
| 3D 形位公差 | 平面度、共面度、位置度：平面/高度/角度工具已提供基础量，成套 GD&T 定义待按项目规范补 |

## 3. 架构与依赖

```
FarmeToolBase/PointCloud.h        FPointCloud / FPointCloudPtr（无 PCL 依赖的公开 ABI）
        │
        ├── FramePointTools.dll（App/Bin/plugins）   21 个工具算法 + 参数；Qt Core + PCL + OpenCV，无 UI
        │       CloudIO（轻量读写，不依赖 pcl_io）  CloudUtil（PCL 互转、LS/RANSAC 平面、色带）
        │
        ├── FramePointToolsUI.dll（App/Bin/plugins） 统一参数面板 PointCloudToolWidget.{ui}
        │       一个 .ui + 顶部工具条 + 内置显示窗口（PointCloudView / ImageViewWidget）+ 参数页 QStackedWidget + 说明条；
        │       21 个编辑器注册；VisionPro 风格皮肤（FrameImageToolsUI/VisionProSkin.h，两个界面程序集共用）
        │
        ├── FrameImageView.dll（公共显示库）
        │       ImageViewWidget / RoiImageViewWidget（2D 图像，ROI）
        │       PointCloudView + PointCloudCanvas（3D 点云，Z 朝上轨道相机 OpenGL）+ CloudGraphics（3D 图形叠加层）
        │
        └── 宿主 VisionFrame.exe
                终端/蓝图：PinType::PointCloud（紫色引脚）、分类「3D」（青绿）
                显示：ImageDisplayWidget 内 QStackedWidget 按输出终端载荷类型自动切换
                      2D 图像 (RoiImageViewWidget) ↔ 3D 点云 (PointCloudView，与工具面板共用同一套 3D 类)
```

### PCL 构建配置（顶层 `CMakeLists.txt`）

```cmake
option(VF_WITH_PCL "集成 PCL 点云库（3D 工具）" ON)
set(VF_PCL_ROOT "D:/PCL 1.14.0" CACHE PATH "PCL 安装根目录（含 cmake/ include/ lib/ bin/）")
```

- Windows：默认 `D:/PCL 1.14.0`（PCL 1.14.0 AllInOne 安装版），`PCL_DIR=${VF_PCL_ROOT}/cmake`；换安装位置用 `-DVF_PCL_ROOT=...`。
- Linux / 边缘：`find_package(PCL QUIET COMPONENTS ...)` 自动命中系统安装（如 `libpcl-dev`）。
- 找不到 PCL 时整体跳过两个 3D 程序集，其余功能照常构建。
- 组件：`common filters kdtree search octree sample_consensus features segmentation registration`；
  链接列表显式过滤 `VTK::*`，运行期只拷贝对应 `pcl_*.dll`（含 `pcl_ml` / `pcl_segmentation` / `pcl_registration`）到 `App/`。
- **有意不链接 `pcl_io`**：`pcl_io.dll` 依赖 VTK + OpenNI2 整套运行库；文件读写由 `CloudIO` 完成。

### 添加新 3D 工具

1. `FramePointTools/` 新建 `XxxTool.h/.cpp`，继承 `PointCloudToolBase`；`.cpp` 末尾 `VF_REGISTER_TOOL_ICON(XxxTool, "XxxTool", "中文名", "3D", "图标名")`。
2. 加入 `FramePointTools/CMakeLists.txt` 的源列表与 `FPT_PUBLIC_HEADERS`。
3. `FramePointToolsUI`：`PointCloudToolWidget.h` 的 `Kind`、`.cpp` 的 `kindOf/setupPages/setupRanges/loadFromTool/applyFromWidgets/bindSignals`、`.ui` 加参数页、末尾 `addToolEditor`。
4. 新图标放 `VisionFrame/icons/` 并登记 `icons.qrc`；若引入新 PCL 组件，补 `VisionFrame/CMakeLists.txt` 的 DLL 拷贝列表。

## 4. 示例与验证

- 示例（`App/Examples/`，说明见 `App/Examples/README.md`）：
  - `04_点云预处理与高度图`：rabbit.pcd → 体素 4mm → 统计离群点 → 高度图/保存（3879 点）
  - `05_平面高度体积量测`：台阶板 → 平面分割/拟合/高度/体积/角度/距离（平面度 0.00044、台阶高 0.0304、体积 0.000153 m³、斜面夹角 20.00°、台阶到基准面距离 0.0021~0.0303）；高度结果的伪彩图接「格式化」叠字保存
  - `06_几何体与截面拟合`：球 r=0.0300、圆柱 r=0.0200（轴 Z）、圆 cx=0.0500 r=0.0300、直线方向 (0.9172,0.3062,0.2550)、截面 0.0402×0.0404、最大簇 700 点
  - `07_3D模板匹配与比对`：配准位姿 (0.0304,-0.0102,0.0047)、yaw 20.78°（真值 0.03/-0.01/0.005、20°）；平板比对 maxdev=0.0042、meandev=0.0007，红绿伪彩图由「格式化」叠字
- `deploy/cloud-smoke.vfproj` 保留为早期第一批工具的最小自环冒烟（rabbit.pcd 自 35947 点降到 3876 点）。
- 验证方式：`App/VisionFrame.exe --headless App/Examples/<示例>.vfproj`，检查 `App/Examples/out/` 下 PNG 卡片与 pcd，日志应无 WARN/ERROR；GUI 下选择 PointCloud 输出终端即可看 3D 视窗（左键旋转、右键平移、滚轮缩放、双击复位；比对/高度着色点云切「原始颜色」）。
