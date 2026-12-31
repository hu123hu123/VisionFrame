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
| 点云转高度图 `CloudToHeightTool` | `Input` → `HeightImage`(CV_32F)、`GridWidth`、`GridHeight`、`MinZ`、`MaxZ` | `resolution`(m/px) | XY 栅格化取最高点（不再输出伪彩图） |

### 第二批：分割与几何拟合

| 工具（typeId） | 输入 → 输出终端 | 参数 | 实现与约定 |
|---|---|---|---|
| 平面分割 `PointCloudPlaneSegmentTool` | `Input` → `Output`(平面内点)、`Remaining`、`PointCount`、`RemainingCount`、`NormalX/Y/Z`、`OffsetD` | `distanceThreshold`、`maxIterations` | RANSAC 主平面；系数归一化且法向 Z≥0；`Remaining` 为其余点 |
| 平面拟合 `PointCloudPlaneFitTool` | `Input` → `Plane`(Plane)、`ResidualsRMS`、`NumberOfPointsUsedInEstimation`；隐藏成员终端 `NormalX/Y/Z`、`PlaneOffset`、`Tilt`、`Rotation` | 采样：`fitMethod`(Points=0/Area=1，默认 Area)、`samplePoints`(Points 模式至少 3 点，[[x,y],...] m)、`zLookupMethod`(SinglePixel=0/NeighborhoodMedian=1/Neighborhood=2)、`neighborhoodSizeX/YInPixels`、`regionShape`(WholeImage=0/RectangleAffine=1)、`regionMode`(0/1，仅保存)、`regionCenterX/Y`、`regionSideXLength/YLength`、`regionRotation`(弧度，界面为度)；配件：`planeDirection`(PositivePixelSpaceZ=0/Negative=1)、`robustFitTechnique`(AllPoints=0/AdaptiveRANSAC=1)、`distanceThreshold`、`assurance`、`worstCaseProportionOutliers`(0~1)、`worstCaseProportionOutliersMode`(0/1，仅保存)、`residualsRMSThreshold`、`timeout`/`timeoutEnabled`；`inputImageMask`(+OffsetX/Y) 仅保存 | 对齐 VisionPro 9.5 `Cog3DRangeImagePlaneEstimator`：PCA 最小二乘 / AdaptiveRANSAC（按 `distanceThreshold` 取内点重拟合，`worstCaseProportionOutliers>0` 启用）；Area 按点云间距栅格化 XY 取 Z（`zLookupMethod` 决定取单点/邻域中值/邻域均值），Points 按采样点的 XY 在点云上查找 Z；拟合 RMS 超过 `residualsRMSThreshold` 报错（默认 1e300 不限）；`timeout` 到时报错。掩膜/`RegionMode` 未参与计算 |
| 欧氏聚类 `PointCloudClusterTool` | `Input` → `Output`(最大簇)、`Remaining`(其余簇)、`ClusterCount`、`PointCount` | `clusterTolerance`、`minClusterSize`、`maxClusterSize` | `EuclideanClusterExtraction`；颜色不保留 |
| 几何体拟合 `PointCloudShapeFitTool` | `Input` → `Output`(内点)、`CenterX/Y/Z`、`Radius`、`AxisX/Y/Z`、`InlierCount` | `mode`(球/圆柱/圆)、`distanceThreshold`、`maxIterations`、`minRadius/maxRadius`(0=不限) | 球：`SACMODEL_SPHERE`；圆柱：自动估法线半径 + `SACSegmentationFromNormals(SACMODEL_CYLINDER)`（`Center`=轴线上一点，`Axis`=轴向）；圆：自实现「平面投影 + RANSAC 三点定圆 + Kasa 最小二乘精修」（PCL 1.14 `SACMODEL_CIRCLE3D` 经 `SACSegmentation` 返回 0 内点，实测不可用） |
| 直线拟合 `PointCloudLineFitTool` | `Input` → `CentroidX/Y/Z`、`DirX/Y/Z`、`Rms`、`PointCount` | 无 | PCA 主轴方向 |
| 截面提取 `PointCloudSectionTool` | `Input`、`InputProfile`(可选隐藏) → `Output`(截面点云)、`Profile`(轮廓点云)、`CuttingPlane`(Plane)，以及每算子 `<名>`、`<名>.Y`(有次结果时)、`<名>.Status`(Int) | 个人资料：`profileRegionShape`(RectangleAffine=0/WholeImage=1)、`profileCenterX/Y`、`profileSideXLength/YLength`、`profileRotation`(弧度，界面为度)、`profileDefaultSpaceName`、`useInputProfile`；夹具：`profileSpaceSelection`(Default=0/Existing=1/New=2)、`profileExistingSpaceName`、`profileNewSpaceName`、`pinRegions`、`profileSpaceOffsetX/Y`、`profileSpaceRotationDeg`；运算符：`operators` 数组，每项 `type`(0..14)、`name`、区域 `regionCenterX/Y/regionSideX/Y/regionRotationDeg`、上游引用 `input1/input2`(按算子名)、类型相关参数（`pointType`、`directionMode/directionAngle/lineSegmentDirection`、`lineFitLength/lineFitSpacing/minCornerAngle/maxCornerAngle/cornerIndex/sortType/maxGapToFill/stopLineFitAtGap`、`distanceType`、`nearestType`、`lineSegmentPoint`、`supplementaryAngle`、`lineSegmentNames`、`areaReference/areaSide/areaHeightThreshold/areaMaxFillLength`）、公差 `tol0/tol1`(Enabled/Min/Max) 与显示开关 | 对齐 VisionPro 9.5 `Cog3DRangeImageCrossSectionTool`：2D 仿射矩形映射到点云 XY 平面，切面平行 Z 轴，区域内点作 `Output`，沿切割方向分箱取 Z 均值生成 `Profile`，`CuttingPlane` 由区域中心线派生；15 种算子按索引顺序执行、按算子名引用上游结果：`ExtractPoint(0)`、`ExtractLineSegment(1)`、`ExtractCornerV2(2)`、`ExtractCircleFit(3)`、`DistancePointPoint(4)`、`DistancePointLine(5)`、`AngleLineLine(6)`、`AreaLineSegments(7)`、`IntersectLineLine(8)`、`PointLineSegment(9)`、`LineSegmentPointPoint(10)`、`MidpointPointPoint(11)`、`NearestPoint(12)`、`PointCircle(13)`、`PointAreaResult(14)`；状态枚举 0=NotRun / 1=Passed / 2=FailedTolerance / 4=FeatureNotComputed / 5=FeatureNotExtracted / 6=FailedToMeasure / 7=InputFeatureMissing。主终端语义：点类=X、线拟合=RMSE(次=角度)、圆=半径(次=RMS)、面积=Area、数值类=Value；`ExtractCornerV2` 为近似实现（相邻线段交点）、`AreaLineSegments` 的 `areaMaxFillLength` 仅保存 |

### 第三批：配准、量测与检测

| 工具（typeId） | 输入 → 输出终端 | 参数 | 实现与约定 |
|---|---|---|---|
| 3D 模板匹配 `PointCloudRegistrationTool` | `Input`、`TrainVisionData`(可选隐藏) → `Output`(已对齐到模板坐标系的点云)、`Score`/`Coverage`/`Clutter`、`ID`、`PoseX/Y/Z`(m)、`Rx/Ry/Rz`(°)、`Accepted`(Bool) | 训练：`trainVisionDataPath`、`trainFromInput`、`trainRegionShape`(Box=0/WholeTrainImage=1)、`trainBox`、`originX/Y/Z`、`originRx/Ry/Rz`(度)、`granularity`、`granularityAutoSelect`、`granularityFineFraction`、`trainTimeoutMs`/`trainTimeoutEnabled`、`trained`；运行：`numberToFind`、`acceptThreshold`、`clutterMultiplier`、`timeoutMs`/`timeoutEnabled`、`locationConstraintMode`(Origin=0/BoundingBoxCorners=1/None=2)、`runMode`(SearchImage=0/RefineStartPose=1)、`scoreMode`(CoverageAndClutter=0/Coverage=1/ApproximateCoverage=2)、`saveTrainedVisionDataInResults`、`zoneAngleDecomposition`(EulerXYZ=0/EulerZYZMovingAxes=1)、`xyzOverlap`、`zoneAngleFirst/Second/Third`(Low/High/Overlap，JSON 存弧度、界面度)、`startPoseX/Y/Z/Rx/Ry/Rz`(度)、`searchRegionShape`(WholeInput=0/Box=1)、`searchBox`、`showPose/showBoundingBox/showTrainedModel` | 对齐 VisionPro 9.5 `Cog3DPatMaxTool` 数据契约：训练/清除训练（`TrainVisionData` 终端优先于 `trainVisionDataPath`，界面「训练」「清除训练」按钮），训练完成置 `trained=true`；可编辑图形 0=模板框、1=搜索区域框（`searchRegionShape=Box` 时出现）；只读结果图形 0/1/2=位姿坐标轴（可见性=`showPose`）、3=位姿标签、4=结果边界框（=`showBoundingBox`）。实测/模板体素降采样→法线/FPFH→`SampleConsensusPrerejective` 粗配准→`IterativeClosestPoint` 精配准，`RefineStartPose` 从 `startPose` 起步；**位姿语义：模板→实测**（`Output` 为实测→模板对齐点云）；Score 由覆盖率/杂波按 `scoreMode` 计算，角度区域/搜索区域约束不满足或分数低于 `acceptThreshold` 时 `Accepted=false`（原因见 `lastAcceptNote()`）；多实例（2026-12-31 批次 F）：`numberToFind>1` 时按「最佳位姿 → 剔除已匹配区（模板包围球半径×1.2）→ 复用 FPFH 缓存重跑」迭代，直到 N / 未达 `acceptThreshold` / `timeoutMs`，位姿去重（中心距 <0.5×球半径 且 姿态差 <5°）、上限 8；`ID/Score/Coverage/Clutter/PoseX..Rz/Accepted` 恒为最佳实例，`numberToFind>1` 追加 `Count`(Int) 与 `Result{i}.ID/Score/Coverage/Clutter/PoseX..Rz`（i=1..N，ID 从 0 递增且唯一），这些终端默认隐藏、`numberToFind==1` 时不声明（输出键不变）；`saveTrainedVisionDataInResults=false` 时 `Output` 输出空点云 |
| 点云比对 `PointCloudCompareTool` | `Reference`、`Test` → `Output`(着色：合格绿 / NG 红)、`MaxDeviation`、`MeanDeviation`、`NgCount`、`Result`(Bool) | `threshold` | Test 每点到 Reference 最近距离（`KdTreeFLANN`）；`Result=true` 表示无 NG 点；`NgCount` 大于 0 不算执行失败 |
| 高度计算 `PointCloudHeightTool` | `Input`、`BasePlane`(Plane，必填) → `Output`(按高度 Jet 着色的已用点)、`Minimum/Maximum/Mean/Median/LowTail/HighTail/MeanPlusStdDevMult/StdDevMult`、`Histogram`(JSON 数组字符串)、`HistogramHeightFromBinOffset`/`HistogramHeightFromBinScale`、`NumRegionBoundingBoxPixels/NumCarePixels/NumVisibleCarePixels/NumUsedPixels` | `planeSide`(IncreasingPlaneNormal=1/DecreasingPlaneNormal=2)、`heightRangeFilterEnabled`、`heightRangeFilterLow`、`heightRangeFilterHigh`、`heightRangeFilterMode`(IncludeValuesInRange=0/ExcludeValuesInRange=1)、`lowTailFrac`、`highTailFrac`、`stdDevMult`、`includeHistogramInResult`、`computePixelCountsDiagImage`、区域：`regionShape`(WholeImage=0/RectangleAffine=1)、`regionMode`、`regionCenterX/Y`、`regionSideXLength/YLength`、`regionRotation` | 对齐 VisionPro 9.5 `Cog3DRangeImageHeightCalculator`：`BasePlane` 必填（上游平面拟合的 `Plane` 或截面 `CuttingPlane`），未连接报错；按 `planeSide` 取沿法向有符号高度；高度范围过滤（含/不含区间）、LowTail/HighTail 分位数（`lowTailFrac/highTailFrac`）、`MeanPlusStdDevMult = Mean + stdDevMult×Std`、256 bin 直方图；`Num*Pixels` 按 XY 包围盒/间距估算，`computePixelCountsDiagImage` 仅保存（不输出诊断图），输入掩膜/`RegionMode` 未实现 |
| 体积计算 `PointCloudVolumeTool` | `Input`、`BasePlane`(Plane，必填) → `Output`(按高度着色的已用点)、`Volume`(m³)、`NumRegionBoundingBoxPixels/NumCarePixels/NumVisibleCarePixels/NumUsedPixels` | `planeSide`(IncreasingPlaneNormal=1/DecreasingPlaneNormal=2)、`minimumHeightThreshold`、`computePixelCountsDiagImage`、区域：`regionShape`、`regionMode`、`regionCenterX/Y`、`regionSideXLength/YLength`、`regionRotation` | 对齐 VisionPro 9.5 `Cog3DRangeImageVolumeCalculator`：`BasePlane` 必填；按基准面正交基栅格化，每格取最高点×格面积积分；**高度 ≤ `minimumHeightThreshold` 的点不计入**；`Num*Pixels` 同高度工具估算方式，`computePixelCountsDiagImage` 仅保存 |
| 点云距离量测 `PointCloudDistanceTool` | `InputA`、`InputB` → `MinDistance`、`MeanDistance`、`MaxDistance`、`PointCount` | 无 | InputA 各点到 InputB 最近距离统计 |
| 平面角度量测 `PointCloudAngleTool` | `InputA`、`InputB` → `AngleDeg`(0~90°)、`CentroidDistance`、`Parallel`、`Perpendicular` | 无 | 两路各做最小二乘平面拟合；夹角为法向锐角；1° 容差判定平行/垂直 |

### 通用约定

- **伪彩图输出（已移除，2026-12-29）**：原先 21 个 3D 工具都额外输出 `ColorImage`(Image) 伪彩图并接「格式化」叠字；现全部去掉（3D 结果直接看 3D 视窗）。`FormatTool` 支持 3D 图像汇入：`InputCloud`(PointCloud,opt) 接点云时把点云正交渲染为 640×480 图（Jet 高度着色/原始颜色，深度缓冲遮挡）再叠文字条，优先于 `InputImage`；未接点云时输出纯文字或输入图叠字结果。渲染视角由 `cloudAzimuthDeg`(默认 45°)/`cloudElevationDeg`(默认 30°)/`cloudPointSize`(默认 2 px) 控制，与点云视窗默认相机约定一致。
- **3D 图形类与显示窗口**：`PointCloudView` / `PointCloudCanvas` / `CloudGraphics` 已迁入 `FrameImageView` 公共显示库，宿主显示区与 `FramePointToolsUI` 共用；`CloudGraphics` 为 3D 图形叠加层（`Marker` 点标记、`Segment` 线段，关深度测试始终可见；几何体拟合会在面板视窗叠加中心点与轴线）。
  `PointCloudToolWidget.ui` 为左右分栏：左侧参数页与输出摘要、右侧 `m_displayStack` 显示窗口（`PointCloudView` ↔ `ImageViewWidget`），窗口顶部「记录」下拉列出全部输入/输出的点云与图像终端记录（`输出 · Output` / `输入 · Input`），切换记录直接回看对应载荷而不重新执行；未手动选择时执行后自动刷新默认记录：优先输出点云 → 输入点云 → 输出图像 → 输入图像。全部 3D 工具都带这个显示窗口。
- 点云终端载荷为 `FPointCloudPtr`（`std::shared_ptr<const FPointCloud>`），见 `FarmeToolBase/PointCloud.h`：`xyz` 每点 3 float + 可选 `rgb`；平面终端载荷为 `FPlane3DPtr`（`std::shared_ptr<const FPlane3D>`），见 `FarmeToolBase/Plane3D.h`（`n·p + offset = 0`，法向侧为正）。`PinType::PointCloud` 追加在枚举末尾（契约 v6）、`PinType::Plane` 追加在末尾（契约 v8），已有类型取值不变。
- 5 个量测/匹配工具（平面拟合 / 高度 / 体积 / 截面 / 3D 模板匹配）的参数页由 `PointCloudToolWidget` 的**动态页签页**（`buildDynamicPages` 按工具生成 `QTabWidget`：平面估计器=采样/配件/图形/结果，高度与体积=设置/区域/图形/结果，截面=个人资料/夹具/运算符/图形/结果，3D PatMax=训练参数/训练区域/原点/运行参数/搜索区域/图形/结果；字段访问器 `dynD/dynI/dynB/dynC/dynS`）承载，方法级语义对齐 VisionPro 9.5 编辑控件与 RunParams/Result 属性；`ui->m_stack` 中的旧 `.ui` 页不再使用。图形属性页置于「图形」页签内，结果页列出结果属性表（`m_vpResultTable`）与 VP 显示选项。其余 3D 扩展工具（2026-12-31 批次 F 统一）为「设置 / 图形 / 结果 / 终端」四个顶层页签（原先把图形属性塞在设置页），5 主工具保持各自 VP 页签结构 + 图形子页签；顶部「显示结果」开关写工程级 `cloudDefaults.showResult3D`，记录下拉与终端页值列来自 `RecordStore`，内嵌显示用 `VtkCloudView`（无自绘画布）。**旧 `.vfproj` 参数键/输出终端不再兼容**（2026-12-29 直接切换 VP 口径）。
- 读/写/变换/合并/截面/比对/高度保留或生成颜色（`rgb`）；其余滤波与 PCL 转换类工具会清空颜色（内部走 `pcl::PointCloud<pcl::PointXYZ>`）。
- 所有工具继承 `PointCloudToolBase`，失败原因通过 `LastError()`（基类 `FrameToolBase` 新增虚函数，默认空）暴露：宿主任务失败日志会附带原因，参数面板状态栏也会显示。
- 点云不随 `.vfproj` 保存（工程只存参数/文件路径），与图像工具一致。

## 2. 尚未实现的专项（第四批）

| 方向 | 说明 / 依赖 |
|---|---|
| 多相机标定与点云拼接 | 复现 VDE `MultiCameraCalibration` / `PointcloudStitching`：需要相机内外参与手眼/多相机标定结果，属标定子系统范围；当前可用「点云变换 + 点云合并」手工拼接 |
| 振动修正 | 连续帧配准（如 `VibrationCorrector`）：需要帧缓存/时序执行支持，可基于现成 3D 模板匹配串接 |
| 机器人引导输出 | 位姿转 XYZ+RPY/四元数：3D 模板匹配已输出 `PoseX/Y/Z` + `Rx/Ry/Rz`，可直接经脚本/格式化下游使用 |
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

- 示例（`App/Examples/03_3D点云检测/`，说明见 `App/Examples/README.md`）：
  - `06_点云预处理与高度图`：rabbit.pcd → 体素 4mm → 统计离群点 → 高度图/保存（3879 点）
  - `07_平面高度体积量测`：台阶板 → 平面分割/估计（`Plane` 接 `BasePlane`）/高度/体积/角度/距离（平面 rms 0.00010、台阶高 0.0304、体积 0.000196 m³、斜面夹角 20.00°、台阶到基准面距离 0.0021~0.0303）；高度数值接「格式化」输出文字结果图
  - `08_几何体与截面拟合`：球 r=0.0300、圆柱 r=0.0200（轴 Z）、圆 cx=0.0500 r=0.0300、直线方向 (0.9172,0.3062,0.2550)、截面线拟合 rmse=0.00007/顶点 u=0.0580、最大簇 700 点
  - `09_3D模板匹配与比对`：配准位姿 ≈(0.0298,-0.0103,0.0047)、Rz ≈20.07°（真值 0.03/-0.01/0.005、20°，FPFH 随机采样略有波动）；平板比对 maxdev=0.0042、meandev=0.0007，偏差统计由「格式化」输出文字结果图
  - `10_深度图与点云变换`：深度图转点云 9600 点 → 变换/直通滤波 → 与球点云合并 19600 点
- `deploy/cloud-smoke.vfproj` 保留为早期第一批工具的最小自环冒烟（rabbit.pcd 自 35947 点降到 3876 点）。
- 验证方式：`cd App && VisionFrame.exe --headless "Examples/03_3D点云检测/<示例>.vfproj"`（相对软件目录解析路径），检查 `App/Examples/out/` 下 PNG 卡片与 pcd，日志应无 WARN/ERROR；GUI 下选择 PointCloud 输出终端即可看 3D 视窗（左键旋转、右键平移、滚轮缩放、双击复位；比对/高度着色点云切「原始颜色」）。
