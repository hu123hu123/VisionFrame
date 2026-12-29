# VisionPro 9.5 3D API 数据结构速查（阶段 5 对齐依据）

> 用途：补充 `doc/update-plan-vtk-record.md` 阶段 5「3D 工具对齐 VisionPro」所需的准确数据结构。
> 本机**没有安装 VisionPro**，只有桌面上的用户帮助 CHM（`C:\Users\30423\Desktop\VisionPro9.5 中文版.Documentation.chm`，仅含 Users Guide / 工具说明，不含 API 手册）；下方 API 成员全部取自 Cognex 官方在线 API 文档（VisionPro 9.5 分支）。
>
> **在线 API 文档**：`https://docs.cognex.com/vpro_950/web/EN/help/html/`
> URL 规则：类页 `T_Cognex_VisionPro3D_<类名>.htm`，属性页 `P_Cognex_VisionPro3D_<类名>_<属性>.htm`，命名空间页 `N_Cognex_VisionPro3D.htm`。
> 9.5 程序集版本 `Cognex.VisionPro3D.dll 69.0.0.0`，文档生成日期 2019-01-24。
>
> 本地 CHM 仅用于补充 UI 页签 / 控件行为 / 记录缓冲区命名（`Current.InputImage`、`LastRun.CombinedGraphics` 等），已与 API 成员交叉核对。

---

## 0. 总体结构规律

- 每个 3D 工具都是 `XxxTool : CogToolBase`，标准成员模式：
  - `InputImage`（`ICogImage`，运行期要求 `CogImage16Range`）或 `InputVisionData`（`ICogVisionData`）；
  - `Region`（`ICogRegion`，二维区域）；PatMax 为 `SearchRegion`（`ICog3DShape`）；
  - `RunParams`（独立算子类，承载全部算法参数）；
  - `Result`（平面/高度/体积/拼接/重渲染）或 `Results`（PatMax）；截面工具**没有** `Result` 属性；
  - 三组记录开关：`CurrentRecordEnable` / `LastRunRecordEnable` / `LastRunRecordDiagEnable`，类型分别为
    `<ToolName>CurrentRecordConstants`、`<ToolName>LastRunRecordConstants`、`<ToolName>LastRunRecordDiagConstants`（均 `[Flags]`）；
  - `Run()`、`CreateCurrentRecord()`、`CreateLastRunRecord()`、`RunStatus`。
- `RunParams` 类命名 = 去掉 `Tool` 后缀的工具名（如 `Cog3DRangeImagePlaneEstimator`），结果类 = `<RunParams 类名>Result`。
- 记录键：帮助文档「关于记录键」说明，工具记录键通常取记录枚举值名的有效部分；编辑控件把缓冲区显示为 `Current.<键>` / `LastRun.<键>`，如 `Current.InputImage`、`Current.TrainImage`、`LastRun.InputImage`、`LastRun.CombinedGraphics`、`Current.Profile`。
- 3D 工具编辑控件通用按钮：`Run`、`电动模式`（改动参数自动重跑）、本地/浮动图像显示、打开/保存/另存为（`.vpp`）、重置、显示浮动结果。

---

## 1. 3D Plane Estimator（平面估计）

类：`Cog3DRangeImagePlaneEstimatorTool` / `Cog3DRangeImagePlaneEstimator` / `Cog3DRangeImagePlaneEstimatorResult`
编辑控件页签（CHM）：控制按钮、采样、图形、结果。

### 工具属性

| 属性 | 类型 | 说明 |
|---|---|---|
| `InputImage` | `ICogImage` | 输入范围图像 |
| `Region` | `ICogRegion` | 二维区域（`FitMethod=Area` 时使用；无区域=全图） |
| `RunParams` | `Cog3DRangeImagePlaneEstimator` | 算法参数 |
| `Result` | `Cog3DRangeImagePlaneEstimatorResult` | 每次 `Run` 新建 |
| `CurrentRecordEnable` | `Cog3DRangeImagePlaneEstimatorCurrentRecordConstants` | Current 记录开关 |
| `LastRunRecordEnable` / `LastRunRecordDiagEnable` | `...LastRunRecordConstants` / `...LastRunRecordDiagConstants` | LastRun 记录开关 |

### RunParams（`Cog3DRangeImagePlaneEstimator`）

| 成员 | 类型/取值 | 说明 |
|---|---|---|
| `FitMethod` | `Cog3DRangeImagePlaneEstimatorFitMethodConstants`：`Points=0`、`Area=1` | 离散点拟合 / 区域+掩膜拟合 |
| `ZLookupMethod` | `Cog3DRangeImagePlaneEstimatorZLookupMethodConstants`：`SinglePixel=0`、`NeighborhoodMedian=1`、`Neighborhood=2` | 点模式下 Z 取值方式；仅 `Points` 有效（帮助文档说明默认 `Neighborhood`） |
| `NeighborhoodSizeXInPixels` / `Y` | `int` | 邻域尺寸（`NeighborhoodMedian`/`Neighborhood`） |
| `NumPoints` | `int` | 点的数量；方法 `AddPoint`/`DeletePoint`/`SetPoint`/`GetPoint`/`SetPointX`/`SetPointY`/`GetPointX`/`GetPointY`（坐标为二维 selected space，至少 3 点） |
| `PlaneDirection` | `Cog3DRangeImagePlaneEstimatorPlaneDirectionConstants`：`PositivePixelSpaceZ=0`、`NegativePixelSpaceZ=1` | 法向朝 +Z / -Z |
| `RegionMode` | `CogRegionModeConstants` | 区域如何作用于输入图像 |
| `InputImageMask` / `InputImageMaskOffsetX` / `Y` | `CogImage8Grey` / `int` / `int` | 掩膜及其像素偏移，只保留 Care 像素 |
| `ResidualsRMSThreshold` | `double` | RMS 阈值 |
| `RobustFitParameters` | `Cog3DRobustFitParameters` | 见下 |
| `Timeout` / `TimeoutEnabled` | `double`(ms) / `bool` | 超时 |

`Cog3DRobustFitParameters`：`RobustFitTechnique`（`Cog3DRobustFitTechniqueConstants`：`AllPoints=0`、`AdaptiveRANSAC=1`）、`DistanceThreshold`（默认 1.0，内点距离阈值）、`Assurance`（默认 1.0，0~1）、`WorstCaseProportionOutliers`（默认 0.0）、`WorstCaseProportionOutliersMode`（`Standard=0`、`Legacy=1`）。

### Result（`Cog3DRangeImagePlaneEstimatorResult`）

| 属性 | 类型 | 说明 |
|---|---|---|
| `Plane` | `Cog3DPlane` | 拟合平面：`Normal`(`Cog3DVect3` 单位向量)、`Offset`(`double`)、`GetTilt()`、`GetRotation()`、`SelectedSpaceName3D` |
| `ResidualsRMS` | `double` | 拟合残差 RMS（帮助文档称 <0.1 表示拟合良好） |
| `NumberOfPointsUsedInEstimation` | `int` | 实际参与拟合的像素数 |

### 记录键常量

- `Current`：`None=0`、`InputImage=1`、`Region=2`、`InputImageMask=4`、`Points=8`、`All=-1`
- `LastRun`：`None=0`、`All=-1`
- `LastRunDiag`：`InputImageByReference=1`、`InputImageDeepCopy=2`、`Region=4`、`InputImageMask=8`、`Points=16`、`All=-1`

`Cog3DPlanePlaneAngleScript`（预置 ToolBlock 脚本）：输入两个 `Cog3DPlane`，同时输出弧度与度的法向夹角。

---

## 2. 3D Height Calculator（高度计算）

类：`Cog3DRangeImageHeightCalculatorTool` / `Cog3DRangeImageHeightCalculator` / `Cog3DRangeImageHeightCalculatorResult`

### 工具属性

| 属性 | 类型 | 说明 |
|---|---|---|
| `InputImage` | `ICogImage` | 输入范围图像 |
| `Region` | `ICogRegion` | 测量区域（默认整图） |
| `BasePlane` | `Cog3DPlane` | **基准平面由外部提供**（典型为 Plane Estimator 的 `Result.Plane`；工具内没有“自动拟合/固定 Z”模式） |
| `RunParams` | `Cog3DRangeImageHeightCalculator` | 运行参数 |
| `Result` | `Cog3DRangeImageHeightCalculatorResult` | 结果 |

### RunParams（`Cog3DRangeImageHeightCalculator`）

`RegionMode`（`CogRegionModeConstants`）、`InputImageMask`（`CogImage8Grey`）、`InputImageMaskOffsetX/Y`（`int`）、`PlaneSide`（`Cog3DPlaneSideConstants`：`IncreasingPlaneNormal=1`、`DecreasingPlaneNormal=2`，决定哪一侧为正高度）、`HeightRangeFilterEnabled`（`bool`）、`HeightRangeFilterLow/High`（`double`）、`HeightRangeFilterMode`（`Cog3DHeightRangeFilterModeConstants`：`IncludeValuesInRange=0`、`ExcludeValuesInRange=1`）、`LowTailFrac/HighTailFrac`（`double`，两端裁剪比例）、`StdDevMult`（`double`，计算 MeanPlusStdDevMult）、`IncludeHistogramInResult`（`bool`）、`ComputePixelCountsDiagImage`（`bool`）。
方法：`Execute(CogImage16Range, ICogRegion, Cog3DPlane)`、`Execute(CogImage16Range, ICogRegion, double z)`（水平基准面 Z=const）。

### Result（`Cog3DRangeImageHeightCalculatorResult`）

`Minimum`、`Maximum`、`Mean`、`Median`、`LowTail`、`HighTail`、`MeanPlusStdDevMult`、`StdDevMult`（`double`）；`Histogram`（`int[]`）、`HistogramHeightFromBinOffset`、`HistogramHeightFromBinScale`（`double`，`binHeight = binIndex*Scale+Offset`）；`PixelCounts`（`Cog3DRangeImagePixelCounts`：`NumRegionBoundingBoxPixels`、`NumCarePixels`、`NumVisibleCarePixels`、`NumUsedPixels`）；`PixelCountsDiagImage`（`CogImage8Grey`）+ `OffsetX/Y`。
**没有 `Range` 属性**（Range = Maximum - Minimum）；没有“点数”属性（用 `PixelCounts.NumUsedPixels`）。
高度语义：像素中心到基准平面的带符号距离（选中空间 3D 单位），符号由 `PlaneSide` 决定；“used”像素 = 区域内 ∧ 掩膜 Care ∧ 可见 ∧ 通过高度范围过滤。

### 记录键常量

- `Current`：`None=0`、`InputImage=1`、`Region=2`、`InputImageMask=4`、`All=-1`
- `LastRun`：`None=0`、`All=-1`
- `LastRunDiag`：`InputImageByReference=1`、`InputImageDeepCopy=2`、`Region=4`、`InputImageMask=8`、`UsedPixels=16`、`Histogram=32`、`All=-1`

---

## 3. 3D Volume Calculator（体积计算）

类：`Cog3DRangeImageVolumeCalculatorTool` / `Cog3DRangeImageVolumeCalculator` / `Cog3DRangeImageVolumeCalculatorResult`

| 工具属性 | 类型 | 说明 |
|---|---|---|
| `InputImage` | `ICogImage` | 输入范围图像 |
| `Region` | `ICogRegion` | 计算区域 |
| `BasePlane` | `Cog3DPlane` | 基准平面（同样由外部提供，通常来自 Plane Estimator） |
| `RunParams` | `Cog3DRangeImageVolumeCalculator` | 运行参数 |
| `Result` | `Cog3DRangeImageVolumeCalculatorResult` | 结果 |

RunParams：`RegionMode`、`InputImageMask`、`InputImageMaskOffsetX/Y`、`PlaneSide`（`IncreasingPlaneNormal=1`/`DecreasingPlaneNormal=2`，默认上侧）、`MinimumHeightThreshold`（`double`，最小高度阈值，过滤贴近基准面的像素）、`ComputePixelCountsDiagImage`（`bool`）。方法 `Execute(CogImage16Range, ICogRegion, Cog3DPlane)`、`Execute(CogImage16Range, ICogRegion, double z)`。

Result：`Volume`（`double`，选中空间 3D 单位的立方，如 mm³）、`PixelCounts`（`Cog3DRangeImagePixelCounts`）、`PixelCountsDiagImage`（`CogImage8Grey`）+ `PixelCountsDiagImageOffsetX/Y`。
**没有**“基准面积”“最大高度”“网格分辨率”属性。

记录键常量：

- `Current`：`None=0`、`InputImage=1`、`Region=2`、`InputImageMask=4`、`All=-1`
- `LastRun`：`None=0`、`All=-1`
- `LastRunDiag`：`InputImageByReference=1`、`InputImageDeepCopy=2`、`Region=4`、`InputImageMask=8`、`UsedPixels=16`、`All=-1`

---

## 4. 3D Cross Section（截面分析）

类：`Cog3DRangeImageCrossSectionTool` / `Cog3DRangeImageCrossSectionRunParams`
编辑控件页签（CHM）：控制按钮、图像显示、Profile、夹具、Operators、图形。

### 工具与 RunParams

`Cog3DRangeImageCrossSectionTool` 仅声明：`InputImage`、`RunParams`、三组 `*RecordEnable`；**没有 `Region`/`Result` 属性**，区域在 `RunParams.ProfileParams.Region`，结果在记录与 `RunParams.OutputProfile`。

`Cog3DRangeImageCrossSectionRunParams`：
- `ProfileParams`（`Cog3DRangeImageCrossSectionProfileParams`：`Region` 为 **`CogRectangleAffine` 二维仿射矩形**、`ProfileDefaultSpaceName`）
- `InputProfile`（`Cog3DRangeImageCrossSectionProfile`）+ `UseInputProfile`（`bool`）
- `OperatorsParams`（`Cog3DRangeImageCrossSectionOperatorsParams`，继承 `CogSerializableCollectionBase<Cog3DRangeImageCrossSectionOperatorBase>`）
- `OutputProfile`（只读）
- 方法 `Execute()`

`OperatorsParams` 属性：`ProfileSpaceSelection`（`Cog3DRangeImageCrossSectionProfileSpaceSelectionConstants`：`Default=0`、`Existing=1`、`New=2`）、`ProfileExistingSpaceName`、`ProfileNewSpaceName`、`PinRegions`（`bool`）、`SelectedOperatorIndex`、`Status`。

`Cog3DRangeImageCrossSectionProfile`：`CuttingPlane`（`Cog3DPlane`，由区域中心线生成、平行于图像 Z 轴）、`ProfileRoot`（轮廓高度与权重数据）、`ProfileSelectedSpaceName`、`SelectedSpaceName`、`SelectedSpaceName3D`、`PixelFromRootTransform`/`PixelFromRootTransform3D`、`ProjectionHeight`、`CoordinateSpaceTree`/`CoordinateSpaceTree3D`、`ProfileSpaceTree`。

### 算子（`Cog3DRangeImageCrossSectionOperatorBase` 派生）

基类公共成员：`Name`、`Regions`（`ICogRegion` 集合）、`OutputType`（`Cog3DRangeImageCrossSectionOutputTypeConstants`：`Point=1`、`LineSegment=2`、`Angle=8`、`Value=16`、`AreaResult=32`、`Circle=64`）、`ResultObject`、`FeatureInImage`、`FeatureInImage3D`、`Status`（`Cog3DRangeImageCrossSectionOperatorResultConstants`：`NotRun=0`、`Passed=1`、`FailedTolerance=2`、`FeatureNotComputed=4`、`FeatureNotExtracted=5`、`FailedToMeasure=6`、`InputFeatureMissing=7`）、`ToleranceCollection`、`Tolerances[name]`、`CombineGraphicsEnabled`、`InputGraphicsEnabled`、`OutputGraphicsEnabled`。
多输入算子通过**算子名（`Name` 字符串）**引用上游算子输出（如 `DistancePointPoint.Point1 = "ExtractPoint1"`）。

| 算子类 | 关键属性 |
|---|---|
| `...ExtractPoint` | `PointType`、`DirectionSelectionMode`、`DirectionRelativeToLineSegment`、`Angle`、`AngleSelectedSpace`、`LineSegment`、`Point`/`PointInImage`/`PointInImage3D`、`XTolerance`/`YTolerance` |
| `...ExtractLineSegment` | `LineSegment`/`LineSegmentInImage`/`LineSegmentInImage3D`、`RMSError`、起止点 XY 与角度/RMS 容差 |
| `...ExtractCornerV2` | `Corner`/`CornerInImage`/`CornerInImage3D`、`CornerIndex`、`CornerSelection`、`CornerType`、`LineFitLength`/`Spacing`/`ValidPointFraction`、`MinCornerAngle`/`MaxCornerAngle`、`MaxGapToFill`、`SortType`、`StopLineFitAtGap`、`ShowSharpnessGraph` 等 |
| `...ExtractCircleFit` | `Circle`/`CircleInImage`/`CircleInImage3D`、`RMSError`、中心/半径/RMS 容差 |
| `...DistancePointPoint` | `Point1`、`Point2`、`Distance`、`DistanceType`、`DistanceTolerance` |
| `...DistancePointLine` | `Point`、`LineSegment`、`Distance`、`NearestType`、`DistanceTolerance` |
| `...AngleLineLine` | `LineSegment1`、`LineSegment2`、`Angle`、`SupplementaryAngle`、`AngleTolerance` |
| `...AreaLineSegments` | `LineSegmentNames`（`string[]`）、`ReferenceProfile`；结果 `Cog3DRangeImageCrossSectionAreaResult`（`Area`、上下参考轮廓最近/最远点、左右端点） |
| `...IntersectLineLine` | `LineSegment1/2`、`IntersectPoint`/`InImage`/`InImage3D`、`XTolerance`/`YTolerance` |
| `...PointLineSegment` / `...LineSegmentPointPoint` / `...MidpointPointPoint` / `...NearestPoint` / `...PointCircle` | 按名称引用的点/线输入 + 输出点（`Point`/`Midpoint`/`NearestPoint` + InImage/InImage3D）或线段；`Cog3DRangeImageCrossSectionTolerance`：`Enabled`、`Min`、`Max`、`Name` |
| `...PointAreaResult` | 面积点结果：`Area`、`Point`/`PointInImage`/`PointInImage3D`、`PointType`、`XTolerance`/`YTolerance` |

### 记录键常量

- `Current`：`None=0`、`InputImage=1`、`Region=2`、`FixturedCoordinateAxes=4`、`All=-1`
- `LastRun`：`None=0`、`Features=1`、`Measurements=2`、`All=-1`（对应 `LastRun.CombinedGraphics` 的特征/量测图形）
- `LastRunDiag`：`InputImageByReference=1`、`InputImageDeepCopy=2`、`Region=4`、`All=-1`

---

## 5. 3D PatMax（3D 模板匹配）

类：`Cog3DPatMaxTool` / `Cog3DPatMaxPattern` / `Cog3DPatMaxRunParams` / `Cog3DPatMaxResult` / `Cog3DPatMaxResults` / `Cog3DPatMaxZoneAngle`
编辑控件页签（CHM）：训练参数、训练区域、原点、运行参数、搜索区域、图形、结果。

### 工具属性（`Cog3DPatMaxTool`）

| 属性 | 类型 | 说明 |
|---|---|---|
| `InputVisionData` | `ICogVisionData` | 运行时 3D 数据（通常 `CogImage16Range` 或 Range/Grey 对） |
| `Pattern` | `Cog3DPatMaxPattern` | 训练模式 |
| `RunParams` | `Cog3DPatMaxRunParams` | 运行参数 |
| `SearchRegion` | `ICog3DShape` | 搜索区域（`null`=全部输入数据） |
| `Results` | `Cog3DPatMaxResults` | 结果集合（只读集合 + `RuntimeZoneAngleDecomposition`） |

### 训练（`Cog3DPatMaxPattern`）

| 属性/方法 | 类型 | 说明 |
|---|---|---|
| `TrainVisionData` | `ICogVisionData` | 训练数据（编辑控件“抓取训练视觉数据”= 引用 `InputVisionData`） |
| `TrainRegion` | `ICog3DShape` | 训练区域，默认 `Cog3DBox`，中心 (0,0,75)、尺寸 (100,100,150)（帮助文档） |
| `Origin` | `Cog3DTransformRigid` | 模型原点：Pattern Space → 训练数据 3D 选中空间 |
| `Granularity` / `GranularityAutoSelect` / `GranularityFineFraction` | `double` / `bool` / `double` | 粗/细子采样立方体边长 |
| `TrainTimeout` / `TrainTimeoutEnabled` | `double`(ms) / `bool` | 训练超时（帮助文档称默认 6 s） |
| `Trained` | `bool`（只读） | 是否已训练 |
| `Train()` / `Untrain()` / `Execute()` | 方法 | 训练 / 取消训练 / 用给定数据与 RunParams 直接搜索 |

### 运行参数（`Cog3DPatMaxRunParams`）

| 属性 | 类型/取值 | 说明 |
|---|---|---|
| `NumberToFind` | `int` | 最大结果数 |
| `AcceptThreshold` | `double`（0~1） | 接受阈值 |
| `ClutterMultiplier` | `double` | 杂波惩罚系数 |
| `Timeout` / `TimeoutEnabled` | `double`(ms) / `bool` | 超时 |
| `LocationConstraintMode` | `Cog3DPatMaxLocationConstraintModeConstants`：`Origin=0`、`BoundingBoxCorners=1`、`None=2` | 结果原点/边界框 8 角约束在 `SearchRegion` 内 |
| `SaveTrainedVisionDataInResults` | `bool` | 结果中保留训练数据引用 |
| `ZoneAngleDecomposition` | `Cog3DPatMaxZoneAngleDecompositionConstants`：`EulerXYZ=0`、`EulerZYZMovingAxes=1` | 角度区域分解方式 |
| `ZoneAngleFirst` / `ZoneAngleSecond` / `ZoneAngleThird` | `Cog3DPatMaxZoneAngle`（只读属性，对象可改）：`Low`、`High`、`Overlap`（弧度） | 三个欧拉角区间及重叠 |
| `XYZOverlap` | `double` | 体积重叠阈值 |
| `RunMode` | `Cog3DPatMaxRunModeConstants`：`SearchImage=0`、`RefineStartPose=1` | 全图搜索 / 从起始位姿细化 |
| `ScoreMode` | `Cog3DPatMaxScoreModeConstants`：`CoverageAndClutter=0`、`Coverage=1`、`ApproximateCoverage=2` | 评分方式 |
| `StartPose` | `Cog3DTransformRigid` | 起始模型位姿（Pattern Space → 运行时 3D 选中空间） |

### 结果（`Cog3DPatMaxResult`）

| 成员 | 类型 | 说明 |
|---|---|---|
| `ID` | `int` | 结果序号（即集合下标） |
| `Score` | `double` | 0~1，越高越匹配 |
| `Coverage` | `double` | 覆盖率 |
| `Clutter` | `double` | 杂波值 |
| `GetPose()` | `Cog3DTransformRigid` | 位姿（Pattern Space → 选中空间 3D）；平移 `Translation`、旋转 `Rotation`/`Linear` |
| `GetBoundingBox()` | `Cog3DBox` | 匹配结果边界框 |
| `GetVisionData()` | `ICogVisionData` | 训练模式点集（可带坐标系变换用于显示） |

结果表里的 X/Y/Z、Rx/Ry/Rz 不是 `Result` 的独立属性，而是 `GetPose()` 的平移与旋转分解；编辑控件“结果”页还提供 `显示位姿`、`显示边界框`、`显示训练模型` 及曲面/顶点显示模式切换。

### 记录键常量

- `Current`：`None=0`、`InputVisionData=1`、`TrainVisionData=2`、`All=-1`（对应 `Current.InputImage`、`Current.TrainImage` 缓冲区）
- `LastRun`：`None=0`、`All=-1`（默认含 3D 输入引用）
- `LastRunDiag`：`InputVisionDataByReference=1`、`InputVisionDataDeepCopy=2`、`All=-1`

---

## 6. Stitch / Rerender（拼接 / 重渲染）

| 类 | 角色 | 关键成员 |
|---|---|---|
| `Cog3DVisionDataStitchTool` | 拼接工具 | `InputVisionData`（`CogVisionDataContainer`）、`RunParams`（`Cog3DVisionDataStitch`）、`Result`（`Cog3DVisionDataStitchResult`：`RangeImage`、`GreyImage`、`VisionData`）、`SetupImage`、`ComputeSetupImage()`、`ClearSetupImage()` |
| `Cog3DVisionDataRerenderTool` | 重渲染工具 | `InputVisionData`（`ICogVisionData`）、`RunParams`（`Cog3DVisionDataRerender`）、`Result`（`Cog3DVisionDataRerenderResult`：同上三属性）、`SetupImage`、`ComputeSetupImage()` |
| `Cog3DVisionDataStitch`（Rerender 共用大部分属性） | 参数 | `OutputEnable`（`Cog3DVisionDataStitchOutputConstants`：`Range=1`、`Grey=2`）、`OutputImageScaleMode`（`UseXYZScales=1`、`UseInputImageScales=2`、`UseFirstInputImageScales=3`）、`OutputImageXYMode`（`Limit=1`、`Auto=2`）、`OutputImageZMode`（`UseZMin=1`、`Auto=2`）、`OutputImageXMin/XMax/YMin/YMax/ZMin/XScale/YScale/ZScale`、`OutputSpaceName3D`、`OutputSpaceSource`、`SharedSpaceName3D`、`OutputImageZContinuityThreshold(+Enabled)`、`OutputImageZConsistencyDistance`、`OutputImageOverlapMode`（`MaxZ=1`、`MinZ=2`、`NearestImageCenter=3`、`Priority=4`）、`OutputImageOverlapPriorities`（`CogDictionary`） |

Stitch 记录常量：`Current`：`InputRangeImages=1`、`InputGreyImages=2`、`SetupImage=4`、`DestinationRectangle=8`；`LastRun`：`OutputRangeImage=1`、`OutputGreyImage=2`；`LastRunDiag`：`InputRangeImages=1`、`InputGreyImages=2`、`DestinationRectangle=4`。
Rerender 记录常量：`Current`：`InputRangeImage=1`、`InputGreyImage=2`、`SetupImage=4`、`DestinationRectangle=8`；`LastRun`/`Diag` 同 Stitch。

---

## 7. 3D 形状、图形与显示控件

### 形状（`Cog3DShapeBase`，命名空间 `Cognex.VisionPro3D`）

| 类 | 关键属性/构造 |
|---|---|
| `Cog3DPlane` | `Normal`（单位 `Cog3DVect3`）、`Offset`、`SelectedSpaceName3D`、`ShapeState`、`GetTilt()`、`GetRotation()`；`SetPointAndNormal`/`SetNormalAndOffset`/`SetPoints` |
| `Cog3DBox` | `Center`、`Size`（`Cog3DVect3`）、`ShapeFromScaledUnitBox`（`Cog3DTransformRigid`，建议用 `Get/SetShapeFromScaledUnitBox`）、`ShapeState`；构造 `(size, rigid, state)` |
| `Cog3DSphere` | `Center`、`Radius` |
| `Cog3DCylinder` | `StartCircle`（`Cog3DCircle`）、`Radius`、`Height`、`AxisDirection` |
| `Cog3DLineSeg` | `P1`、`P2`、`Length` |
| `Cog3DPoint` | `X`、`Y`、`Z`、`Vect3` |
| 其他 | `Cog3DCircle`、`Cog3DRectangle`、`Cog3DAlignedBox` |

`Cog3DTransformRigid`：`Translation`、`Rotation`、`Linear`（是否线性）、`IsIdentity`。

### 图形（`Cog3DGraphicBase`）

公共：`Color`（`CogColorConstants`）、`DisplayState`（`Cog3DGraphicDisplayStateConstants`）、`LineWidth`、`MarkerSize`、`Opacity`（0~1）、`Visible`；`Cog3DGeometryGraphicBase` 增加 `Interactive`、`SelectedSpaceName3D`；`Cog3DShapeGraphicBase` 增加 `ShapeBase`。
9.5 实际提供的图形类（帮助文档「Adding a 3D Viewer to Your Application」列出的图形类型）：
`Cog3DBoxGraphic`（`Shape: Cog3DBox`）、`Cog3DSphereGraphic`、`Cog3DCircleGraphic`、`Cog3DLineSegGraphic`（`Shape: Cog3DLineSeg`）、`Cog3DPointGraphic`、`Cog3DRectangleGraphic`、`Cog3DLabelGraphic`（`Text`、`Position`、`FontSize`、`Interactive`）、`Cog3DRangeImageGraphic`（`RangeImage`、`GreyImage`、`ShowGreyImage`）、`Cog3DPointCloudMeshGraphic`。
**9.5 API 中不存在 `Cog3DPlaneGraphic` / `Cog3DCylinderGraphic`**（9.7 命名空间表同样没有）；平面/圆柱仅作为形状类 + 可绘制图形（`Cog3DBox/Circle/LineSeg/...`）组合显示，若我们需要“平面/圆柱图形”属于自扩展，不能标成对齐 VP。

### 显示控件 `Cog3DDisplayV2`

方法：`Add(Cog3DVisionDataGraphicBase, string group)`、`Add(Cog3DGeometryGraphicBase, Cog3DVisionDataGraphicBase, string group)`、`Remove(...)`、`Clear()`、`FitView()`、`ResetView()`、`SetView(...)`、`SaveAsImage(string)`、`SaveAsImage(int w, int h, string)`、`GetVisionDataGraphic(s)`、`GetGeometryGraphic(s)`、`GetLostAndFound*`。
属性：`CameraPosition`、`CameraTarget`、`CameraUpDirection`、`DisplayMode`、`DisplaySpaceName3D`、`AutoResolution`、`Resolution`、`MouseCoordinates`、`MouseCoordinatesTracked`、`EnableDrawing`、`BackColor`、`VisionDataGraphicsCount`、`GeometryGraphicsCount`。
`ResetView` 默认相机位于 (0,0,Z) 看向原点并自动适配。

---

## 8. 与 `doc/update-plan-vtk-record.md` §2.6 的差异修正

| 原计划写法 | API 实际 | 处理 |
|---|---|---|
| 高度：参考平面模式（自动拟合/外部输入/固定平面） | 只有 `BasePlane: Cog3DPlane` 外部输入；自动拟合由上游 Plane Estimator 完成，固定平面用 `Execute(..., double z)` 重载/构造水平 `Cog3DPlane` | 面板改为 `BasePlane` 绑定上游平面或本地构造；不要做“工具内自动拟合” |
| 高度输出 `Min/Max/Mean/Range/点数` | `Minimum/Maximum/Mean/Median/LowTail/HighTail/MeanPlusStdDevMult/StdDevMult/Histogram/PixelCounts/PixelCountsDiagImage` | 结果表按实际属性列；`Range` 自行计算 |
| 体积输出 `体积（上/下）、基准面积、最大高度、网格分辨率` | 只有 `Volume` + `PixelCounts` + `PixelCountsDiagImage`；参数 `PlaneSide`、`MinimumHeightThreshold`、掩膜 | 删除基准面积/最大高度/网格分辨率 |
| 截面：`截面平面/盒（3D 图形可拖）、厚度、Profile` | 截面区域是 **2D `CogRectangleAffine`**（`ProfileParams.Region`）；`CuttingPlane` 由区域中心线派生；无厚度参数（有 `ProjectionHeight`）；工具无 `Result` 属性 | 面板改为 2D 仿射矩形（或 3D 视图中拖矩形投影回 2D）；结果列从 `RunParams.OutputProfile` 与算子结果取 |
| 模板匹配结果 `Score/X/Y/Z/Rx/Ry/Rz/Coverage/Clutter` | `Result` 直接暴露 `ID/Score/Coverage/Clutter`；位姿经 `GetPose()`（`Cog3DTransformRigid`）分解；另 `GetBoundingBox()`/`GetVisionData()` | 结果表由 `GetPose()` 计算 6 自由度；图形用 `GetBoundingBox()`/`GetVisionData()` |
| 运行参数“角度区域、重叠” | `ZoneAngleFirst/Second/Third`（各 `Low/High/Overlap`，弧度）+ `ZoneAngleDecomposition`（EulerXYZ/EulerZYZMovingAxes）；另有 `RunMode`、`ScoreMode`、`StartPose`、`XYZOverlap` | 补 `RunMode/ScoreMode/StartPose` |
| 平面估计“拟合方法 LS/RANSAC、方向、残差阈值” | `FitMethod`(Points/Area) × `ZLookupMethod`(SinglePixel/NeighborhoodMedian/Neighborhood) × `RobustFitParameters.RobustFitTechnique`(AllPoints/AdaptiveRANSAC) + `PlaneDirection` + `ResidualsRMSThreshold` + `InputImageMask`/`RegionMode` | 面板参数补齐，`RegionMode`/掩膜对齐 VP |
| 3D 图形补齐 `Cog3DPlane`/`Cog3DCylinder` 图形 | VP 9.5 图形仅 `Box/Sphere/Circle/LineSeg/Point/Rectangle/Label` + `RangeImage/PointCloudMesh`；无平面/圆柱图形类 | 框/球/圆/线段/点/标签标为 VP 对齐；平面、圆柱图形标注为自扩展 |
