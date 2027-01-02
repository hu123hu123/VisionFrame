# VisionFrame 更新计划：VTK 3D 渲染 / Record 机制 / 终端模型对齐 VP / 工程级布局 / 3D 工具对齐

> 状态：待评审（2026-12-29）。本文件只定方案与顺序，不含代码改动。
> 调研依据：
> - 本地用户帮助（CHM）：`C:\Users\30423\Desktop\VisionPro9.5 中文版.Documentation.chm`（仅 Users Guide / 工具说明，无 API 手册；`hh.exe -decompile <目录> <chm>` 解包）
>   - 关于工具记录 `4dff0594-f1a8-4423-a41a-f7841db4ae4a.htm`、关于记录键 `0215fe18-c0ed-4455-a0c1-116e51af554b.htm`、从工具记录读取工具信息 `3080a335-97fc-4028-b3c7-c5234d05987d.htm`
>   - 使用 3D 查看器 `5daca71c-9048-4fc0-882f-7b5a1aaa4671.htm`、3D PatMax 编辑控件 `4642A74D-0C78-476c-B21D-AD60A431562B.htm`、3D Vision 数据渲染/拼接编辑控件 `15008FD6-...`/`62DB8B24-...`
> - VisionPro 9.5 在线 API 手册（本机未安装 VisionPro，无本地程序集/XML）：`https://docs.cognex.com/vpro_950/web/EN/help/html/`，导航页 `N_Cognex_VisionPro3D.htm`，类页 `T_Cognex_VisionPro3D_<类名>.htm`；程序集 `Cognex.VisionPro3D.dll 69.0.0.0`。已提取的 3D 工具数据结构见 `doc/vp-3d-api-reference.md`
> - 在线帮助/资料：docs.cognex.com「Adding a 3D Viewer to Your Application」「Creating a 3D Alignment Application」，VisionPro 3D-Locate Getting Started，VisionPro 3D-Locate 开发人员指南（v9.5 SR2）
> - 本机依赖：Qt 5.14.2（msvc2017_64）、PCL 1.14.1（`D:/PCL 1.14.1`，自带 VTK 9.3 无 Qt 模块）

---

## 0. 从 VisionPro 文档/API 得到的结论（约束后续设计）

### 0.1 Record（记录）模型
- 每个工具产生两种记录树：**CurrentRecord**（当前参数/区域快照）与 **LastRunRecord**（最近一次 Run 的输入、输出、结果、图形、诊断）。
- 记录结构：`CogRecord { 内容(图像/图形/数值/点云), 记录键 Key, 内容类型, 用途 Usage, 子记录 SubRecords[] }`；键就是终端/结果名（如 `InputImage`、`OutputImage`、`Result.Plane`）。
- **引用 vs 深拷贝是显式语义**：例如 `InputImageByReference` 直接引用上游记录（`CogRecord` 指针共享），`InputImageDeepCopy` 才新建；`CreateLastRunRecord()` 返回的是一棵可共享子记录的树。
- 显示控件只持有记录引用，不持有拷贝：`CogRecordsDisplay.Subject = tool.CreateLastRunRecord()` 列出整棵树的记录供下拉选择；`CogRecordDisplay.Record = ...SubRecords[0]` 显示单条。工具编辑控件的本地显示同样只是请求/展示该工具的记录。
- 因此「工具内 record 与主页面显示同一条」在 VP 里是**同一个记录对象引用**，不是两份列表 + 两次取数。

### 0.2 3D 显示与交互（Cog3DDisplayV2 / 3D Viewer）
- API（`Cog3DDisplayV2`）：`Add(VisionDataGraphic/GeometryGraphic)`、`FitView()`、`ResetView()`、`SetView(cameraPos, target, up)`、`CameraPosition/Target/UpDirection`、`DisplayMode`、`AutoResolution/Resolution`、`DisplaySpaceName3D`、`SaveAsImage`、`MouseCoordinates`、`MouseCoordinatesChanged`。
- 交互（帮助文档「使用 3D 查看器」）：左键拖动旋转；`Shift+左键` 平移；滚轮缩放；`Ctrl+滚轮` 缩放 3D 表面；右键菜单 `Fit View / Reset View`（Reset 后 X 轴水平、Z 轴朝向观察者）；点击坐标轴代表面吸附到该轴。
- 模型设置：颜色、自动分辨率/手动分辨率（按显示空间单位下采样，影响性能）、不透明度、带灰度范围。
- 3D 图形与 3D 形状分离：形状 `Cog3DBox/Cog3DPlane/Cog3DSphere/Cog3DCylinder/Cog3DLineSeg/Cog3DPoint/Cog3DCircle/Cog3DRectangle`；图形 `Cog3DBoxGraphic/Cog3DPlaneGraphic/...`，通过 `Add` 叠加到显示。
- 3D PatMax 编辑控件结构（`Cog3DPatMaxTool`，我们 3D 模板匹配的直接参照）：
  - **训练参数**：内嵌 3D 查看器、粒度（GrainSize，控制速度/精度）、训练超时、训练、抓取训练数据；
  - **训练区域**：`Cog3DBox` 区域（尺寸/平移/旋转控件 + 居中），可切换整个输入数据；
  - **原点**：平移/旋转定位 3D 模型原点、居中、对齐；
  - **运行参数**：查找数量、接受阈值、杂波乘法器、超时、位置约束（原点 / 边界框 8 角）、保存训练数据、角度区域（EulerXYZ / EulerZYZMovingAxes 及重叠）、XYZ 重叠；
  - **搜索区域**：`Cog3DBox`；
  - **图形**：CurrentRecord / LastRunRecord / LastRunRecordDiag 各键的勾选；
  - **结果**：得分、X/Y/Z、EulerX/Y/Z、Coverage、Clutter；`显示位姿`（坐标轴）、`显示边界框`（半透明深绿框）、`显示训练模型`（亮绿点）；曲面/顶点模式切换。
- 3D 工具 API 类型（已按 9.5 API 手册核对，详见 `doc/vp-3d-api-reference.md`）：
  - `Cog3DRangeImagePlaneEstimatorTool`：`RunParams`（`FitMethod` Points/Area、`ZLookupMethod` SinglePixel/NeighborhoodMedian/Neighborhood、`PlaneDirection`、`RegionMode`、`InputImageMask`、`RobustFitParameters` AllPoints/AdaptiveRANSAC、`ResidualsRMSThreshold`、`Timeout`）→ `Result`（`Plane`、`ResidualsRMS`、`NumberOfPointsUsedInEstimation`）；
  - `Cog3DRangeImageHeightCalculatorTool`：`BasePlane: Cog3DPlane`（外部输入）→ `Result`（`Minimum/Maximum/Mean/Median/LowTail/HighTail/MeanPlusStdDevMult/StdDevMult/Histogram/PixelCounts/PixelCountsDiagImage`）；
  - `Cog3DRangeImageVolumeCalculatorTool`：`BasePlane` + `RunParams`（`PlaneSide`、`MinimumHeightThreshold`）→ `Result`（`Volume`、`PixelCounts`、`PixelCountsDiagImage`）；
  - `Cog3DRangeImageCrossSectionTool`：无 `Region`/`Result` 属性；`RunParams.ProfileParams.Region` 是 2D `CogRectangleAffine`，`OperatorsParams` 为算子集合（`ExtractPoint/ExtractLineSegment/ExtractCornerV2/Distance*/AngleLineLine/AreaLineSegments/...`，多输入按算子名引用），`OutputProfile` 为输出轮廓；
  - `Cog3DPatMaxTool`：`Pattern`（`TrainVisionData/TrainRegion/Origin/Granularity/Train`）→ `RunParams`（`NumberToFind/AcceptThreshold/ClutterMultiplier/LocationConstraintMode/ZoneAngle*/XYZOverlap/RunMode/ScoreMode/StartPose`）→ `Results`（每项 `ID/Score/Coverage/Clutter` + `GetPose()/GetBoundingBox()/GetVisionData()`）；
  - `Cog3DVisionDataStitchTool` / `Cog3DVisionDataRerenderTool`：`RunParams` 含 `OutputEnable/ScaleMode/XYMode/ZMode/OverlapMode` 等，`Result` 含 `RangeImage/GreyImage/VisionData`；
  - 记录开关统一为 `<Tool>CurrentRecordConstants` / `<Tool>LastRunRecordConstants` / `<Tool>LastRunRecordDiagConstants`；编辑控件缓冲区显示为 `Current.InputImage`、`Current.TrainImage`、`LastRun.InputImage`、`LastRun.CombinedGraphics`、`Current.Profile` 等。

### 0.3 终端（Terminal）模型
来自帮助文档「使用 CogToolBlock」「QuickBuild 中的脚本」与 API 文档（`Cognex.VisionPro.xml` / `Cognex.VisionPro.ToolGroup.xml` 的 `CogToolBlockTerminal`、`CogToolBlockTerminalCollection`、`CogDefaultTool*TerminalAttribute`、`CogToolOwnsTerminalsAttribute`）：
- **普通工具终端是工具自身的成员/属性路径**，不是独立存储：工具拥有自己的输入/输出终端（`CogToolOwnsTerminalsAttribute` 表示由工具决定暴露哪些终端；未标注时用 `CogDefaultToolInputTerminalAttribute` / `CogDefaultToolOutputTerminalAttribute` 的 `Index/Name/Path` 生成默认终端）。工具终端只读，用户不能凭空给普通工具加终端。
- **ToolBlock 终端（`CogToolBlockTerminal`）是独立存储对象**：有 `Name`（须为合法 C#/VB 变量名）、`Value`、`ValueType`、`Description` 和唯一 ID/GUID；集合 `Inputs` / `Outputs`，可按索引、名称或 GUID 访问。
- **ToolBlock 可手动定义输入/输出**：右键 `Add Input` / `Add Output`，类型四选一——常用系统类型、常用 VisionPro 类型、`Browse` 任意对象及其成员、最近 8 种类型；也可以把其他工具/ToolBlock 的终端拖拽或 `Link To` 到 ToolBlock 建立数据流。IO 页签列出每个终端的名称、类型、当前值，简单类型直接改值。
- **集合变更自动刷新终端**：`Inputs/Outputs` 集合增删会自动刷新 ToolBlock 对外的终端（增/删同步）。
- **脚本访问**：ToolBlock 简单脚本直接 `Inputs.X / Outputs.X`，高级脚本 `mToolBlock.Inputs["X"].Value`；`DefineScriptTerminal` 对 ToolBlock 已废弃，统一用 `Inputs/Outputs` 集合；`CogToolGroup` 才用 `DefineScriptTerminal / GetScriptTerminalData / SetScriptTerminalData`（动态终端）。
- **编辑控件与节点端口是同一集合的两个视图**：终端页签看到的就是工具/ToolBlock 当前生效的终端集合及其值，不存在第二份列表。

对我们现有实现的映射：
- 普通工具节点 → 只有「工具声明终端」；现 `PortConfig.extra`（给普通工具随意追加终端）与 VP 不符，应回归 ToolBlock 专有。
- ToolBlock 节点 → 需要补齐 VP 式 `Inputs/Outputs` 存储终端（Name/Type/Description/Value/GUID、增删改、绑定子图内终端），现有「由子图自动推导对外终端」保留为自动终端，两者合并成对外终端集合。
- 终端变化必须走同一集合的修改入口并发出变更事件，节点端口、面板终端页、连线、显示下拉都从该事件刷新。

---

## 1. 现状与四个问题的根因

### 1.1 3D 工具「添加终端」不刷新、两处弹窗不一致
- `FramePointToolsUI/PointCloudToolWidget.cpp:402`：「添加终端」用 `QInputDialog::getItem` 的扁平列表；而 2D 面板 `FrameImageToolsUI/ToolPanel.cpp:82` 与节点右键 `VisionFrame/VisonFrame.cpp:670` 用的是树形 `TerminalPicker::pick(...)`。两套 UI、两套过滤规则。
- 2D 面板增删终端后走 `notifyPortsChanged()`，宿主关闭对话框时经 `takePortsChanged()` 重建节点终端；**`PointCloudToolWidget` 没有实现 `takePortsChanged()`，也没有通知宿主**，所以 3D 面板里改终端只刷新了自身表格，蓝图节点、显示下拉都不更新。
- 右键「添加终端」直接改 `node->portConfig.removed` 并 `refreshNodePins`；若参数面板已打开（模态）不会感知；`EditorToolHost::setPortRemoved/addExtraPort/renamePort` 改的是同一份 `PortConfig`，但不触发任何回调。
- 根因：终端编辑没有单一入口，也没有统一的变更通知通路。

### 1.2 Record 显示：工具内与主页面不是同一个引用
- 主页面 `VisionFrame/Display/ImageDisplayWidget.cpp:94` 自己遍历图节点输出终端，生成「块.工具.终端」下拉，取数走 `TaskItem::snapshotNodeOutputs`（执行缓存的另一份 map）。
- 3D 工具面板 `PointCloudToolWidget.cpp:1473 refreshRecordCombo()` 自己列 `m_host->fetchInput/fetchOutput`，输出来自 `EditorToolHost::m_outputs`（面板试运行另存一份）。
- 两边没有 Record 对象：只有「节点 + 终端名」坐标和各自的数据副本；工具试运行结果主页面看不到，主页面选中项与工具面板选中项互不相关。
- 也没有「工具决定输出是新建 record 还是引用上游 record」的语义：每次运行都是整张 `std::map<std::string, NodeData>` 覆盖。

### 1.3 工程保存不含页面布局；布局全局共享
- `VisionFrame/VisonFrame.cpp:923 collectUiState()` 只存主窗口 `windowGeometry/windowState` 与 `PointCloudCanvas::displayPrefs()`；`MultiDisplayWidget` 的窗口数量、列数、每个卡片绑定的记录、视图缩放/相机、图像视图状态都没存。
- `PointCloudCanvas::DisplayPrefs` 是进程级静态单例（`static DisplayPrefs& displayPrefs()`），所有工程/所有画布共用；切换工程不会重建显示窗口。
- 结论：布局必须成为工程状态（`root["ui"]`）的一部分，显示偏好也从全局静态改为「当前工程会话」拥有。

### 1.4 3D 视窗与 3D 工具实现
- `FrameImageView/PointCloudCanvas` 是自写 `QOpenGLWidget` 渲染器（点/面/叠加线、轨道相机），无拾取、无 3D 控件手柄、无真正 3D 图形体系；`PointCloudMesher` 用 PCL 自建网格。
- 3D 工具（`FramePointTools`，21 个）算法基于 PCL；面板是统一参数堆栈 + 结果表 + 终端表，没有 VisionPro 3D 编辑控件的结构（训练/区域/原点/运行参数/搜索区域/图形/结果），也缺 VP 对应工具的完整参数语义。
- PCL 1.14 自带的 VTK 9.3 只有 Rendering 相关库，**没有 `vtkGUISupportQt` / Qt 模块**（`D:/PCL 1.14.1/3rdParty/VTK/lib` 已确认），且当前 CMake 明确过滤了 `VTK::*`。

---

## 2. 目标架构

### 2.1 分层约束（保持现有约定）
```
FarmeToolBase / Frame2DGraphic / Frame3DGraphic   零 Qt、零 VTK（数据与算法契约）
FrameToolRegistry                                 零 Qt 的宿主契约（IToolEditorHost 等）
FramePointTools / FrameImageTools                 PCL/OpenCV 算法，不链接 VTK
FrameImageView                                    Qt Widgets + OpenGL/VTK 显示层（3D 视窗、图形交互）
FramePointToolsUI / FrameImageToolsUI             参数面板（只 include 工具头，不链接算法 DLL）
VisionFrame                                       宿主：RecordStore、布局/工程状态、多显示窗口
```
- VTK 只允许出现在 `FrameImageView`（与 `VisionFrame` 的打包依赖），算法 DLL 不得链接 VTK，避免把渲染依赖带进插件和 headless。

### 2.2 Record 数据层（新增，放在 `FrameToolRegistry` + `FarmeToolBase`，零 Qt）
- 新增 `FRecord` / `RecordStore`（建议 `FrameToolRegistry/RecordStore.{h,cpp}`）：
  - `FRecord { std::string key; std::string path; PinType type; RecordUsage usage; NodeData value; std::vector<FRecordPtr> children; uint64_t version; ... }`；`value` 的载荷本身是共享对象（`cv::Mat` 引用计数、`FPointCloudPtr`），因此记录复制/引用是廉价的。
  - `RecordUsage`：`Current`、`LastRun`、`InputRef`、`OutputNew`、`Diagnostic`。
  - `RecordStore`（每 `TaskItem`/工程会话一个）按 `path = block.tool.terminal` 存最新 `LastRun` 记录树；提供 `nodeRan(nodeId, inputs, outputs, policy)`、`record(path)`、信号 `recordUpdated(path)` / `storeReset()`（宿主侧信号，零 Qt 层只暴露回调/监听接口）。
  - 每个节点的 `LastRunRecord` 是一棵树：子记录 `InputXxx`（引用上游记录，`InputRef`）与 `OutputXxx/ResultXxx`（新建，`OutputNew`）；`CurrentRecord` 首期可只保留参数快照，供终端页/图形页使用。
- 工具决定引用/新建：`FrameToolBase` 增加虚函数（默认实现满足大多数工具）：
  - `virtual bool outputByReference(const std::string& pin) const { return false; }` 或在 `execute` 后由宿主比较：若输出载荷与某输入载荷共享同一底层对象（`FPointCloudPtr` 相等 / `cv::Mat::data` 相等）且工具声明该终端 `outputByReference`，则不建新 record，直接挂输入记录（`InputRef`）；
  - 输入终端一律引用上游 record（不深拷贝）；输出终端默认新建（`OutputNew`）；工具可声明「透传/仅统计」类终端为引用。
- 真实执行（`TaskItem`）与面板试运行（`EditorToolHost`）写同一 `RecordStore`：
  - 面板试运行记录标记 `preview`，写入同一路径，主页面绑定该路径的显示即时刷新（同一 `FRecordPtr`）；对话框确定时提交为该节点 `LastRun`，取消时恢复进入前的记录快照。
- `ImageDisplayWidget` 与 `PointCloudToolWidget` 的记录下拉都从 `RecordStore` 取同一批 `FRecordPtr`，选中项保存为 `path`；两处任选其一，另一处高亮同一记录；数据从 `FRecord::value` 取，不再各自 `fetchInput/fetchOutput`。
- 终端页「值」列也改为读记录，不再单独取数。

### 2.3 终端模型对齐 VisionPro（两类终端 + 单一集合 + 变更通知）
- **两类终端**：
  - **工具终端（普通节点）**：由工具声明、工具拥有，只读集合；字段：稳定 `id`(GUID)、`name`(标识名)、`label`(显示名)、`description`、方向(输入/输出)、类型(`PinType` + 可选自定义类型名)、`optional`、`visibleByDefault`。用户只能显示/隐藏、改显示名，**不能给普通工具凭空加终端**（现有 `PortConfig.extra` 从普通工具移除）。
  - **ToolBlock 终端**：对齐 `CogToolBlockTerminal`，独立存储对象（`Name/Type/Description/Value/ID`），用户可新增输入/输出（类型分组同 VP：系统类型 / 应用类型 `Image/PointCloud/Bool/Int/Double/String/...` / 最近使用类型）、删除、重命名、改类型、编辑值/描述；用 `binding` 指向子图内某节点终端（首期用下拉选，后做拖拽）；对外终端 = 自动推导终端 + 用户定义终端，集合变更自动刷新对外终端。
  - 脚本动态终端按 `DefineScriptTerminal` 语义放到工具脚本能力（后续项），不混进普通工具终端页。
- **配色/命名约束**：ToolBlock 终端 `Name` 校验为合法标识符且同一容器内唯一；改名只改显示名/标签，连线与记录按 `id` 引用，不改名断链。
- **单一修改入口**：新增 `TerminalOps`（宿主/界面共用），所有增删改/显示隐藏/改值都走 `applyTerminalEdit(nodeId, op)`，统一更新节点终端集合与 `PortConfig`（旧 `removed/extra/labels` 迁移为 `hiddenIds/extraTerminals/labels`，读取时按旧 name→id 映射兼容旧工程）；随后发出 `terminalsChanged(nodeId)`。
- **变更通知**：`IToolEditorHost` 暴露 `terminals/addTerminal/removeTerminal/renameTerminal/setTerminalValue/setTerminalVisible`；宿主在 `VisonFrame::onNodeEditRequested` 注入回调，收到变更即：重建节点端口并清理失效连线（运行中提示停止后生效）、刷新打开中的面板终端页、刷新 `RecordStore` 关联列表与显示下拉；`PointCloudToolWidget` 实现 `takePortsChanged()`（与 `ToolPanel` 一致），不再自己改完只刷新局部表格。
- **终端页（VP 风格）**：列 = 名称 / 方向 / 类型 / 值(来自 `RecordStore` 当前记录) / 描述；普通工具行只可切换显示/隐藏与显示名，ToolBlock 行可增删改；面板「添加终端」与节点右键「添加输入终端 / 添加输出终端 / 隐藏终端 / 重命名 / 删除」共用同一个终端树对话框（按类型分组，已显示项置灰不可重复选）。

### 2.4 工程级 UI 状态
```
ui: {
  version: 2,
  mainWindow: { geometry, state },
  layout: { ...dock/面板尺寸...(按需) },
  displays: {
    columns: 2, active: 0,
    cards: [ {
      recordPath: "Block1.ImageSource.OutputImage",   // 无记录时为空=自动
      kind: "cloud" | "image",
      camera: { position[3], target[3], up[3], parallelScale? },
      view: { zoom, panX, panY } | imageView state,
      cloud: { colorMode, colorLow, colorHigh, displayMode, pointSize, opacity, lodThreshold, showResult3D }
    } ]
  },
  pointCloudDefaults: { ...新开窗口的默认显示偏好... }
}
```
- 去掉 `PointCloudCanvas::DisplayPrefs` 的进程级静态共享：改为 `ProjectUiState`/`UiPrefs`（挂在 `VisionFrame` 会话，随工程切换替换）；新画布/显示设置弹窗读写当前工程值。
- `MultiDisplayWidget` 增加：`addDisplay(recordPath, kind)`、`removeDisplay`、`setColumns`、`serialize/restore`、`clearDisplays`；构造时不再固定 `addDisplay()` 一个，而是由宿主恢复工程布局（新工程默认 1 个）。
- `VisionFrame::openProjectFile/newProject`：先切换/重建显示布局与偏好，再应用主窗口布局；老工程无 `ui.displays` 时使用默认布局并把当前显示窗口重置为 1 个默认窗口。
- 保存工程时 `collectUiState()` 收集上述全部内容；关闭/切换工程时按需自动保存当前已命名工程。

### 2.5 VTK 3D 视窗
- 新依赖：独立 **VTK 9.3.x**（MSVC x64 + Qt5 支持），由 `find_package(VTK)` 引入，仅 `FrameImageView` / `VisionFrame` 链接。CMake 选项与打包（`VisionFrame.iss` / 运行目录）补齐 VTK DLL 与插件；PCL 自带的 `D:/PCL 1.14.1/3rdParty/VTK` 不参与链接，避免两套 VTK 冲突。
- 新增 `FrameImageView/VtkCloudView`（继承 `QVTKOpenGLNativeWidget`），`PointCloudView` 容器改为承载它，保留现有对外 API（`setCloud/setGraphics/setShowResult3D/DisplayPrefs` 先兼容转发，后续收敛到工程偏好）。
- 渲染职责：
  - 点云：`vtkPolyData`（点/顶点）+ `vtkScalarBarActor`/LUT（高度色带、单色、原始 RGB）、`vtkPointGaussianMapper` 或顶点 glyph、不透明度、点大小、自动分辨率/抽稀（LOD）、曲面网格 actor（沿用 `PointCloudMesher` 输出转 polydata，后续可换 VTK 重建）；
  - 3D 图形：`Frame3DGraphic*`（Box/Plane/Sphere/Cylinder/LineCaliper/Marker/Segment/Polyline/Label）映射到 VTK actors；标签用 `vtkBillboardTextActor3D`；图形高亮/选中态；
  - 交互：自定义 `vtkInteractorStyle` 对齐 VP——左键旋转、`Shift+左键` 平移、滚轮缩放、`Ctrl+滚轮` 缩放表面、右键菜单 `适应视图/重置视图`；左下角 XYZ 坐标轴（`vtkAxesActor` + 方向立方体，点击轴面吸附），鼠标坐标显示；
  - 拾取/编辑：3D 框角点手柄（训练区域/搜索区域/模板框）、截面平面、3D 卡尺搜索框等，用 `vtkCellPicker`/自定义 handle actor 回写 `Frame3DGraphic*`；
  - 截图与相机状态读写（`saveAsImage`、`cameraState/restoreCamera`），供布局保存。

### 2.6 3D 工具对齐 VisionPro
- 统一 3D 工具面板骨架（`PointCloudToolWidget` 重构）：
  - 公共页签：**设置 / 图形 / 结果 / 终端**；
  - 3D 模板匹配单独展开为 VP 3D PatMax 结构：**训练参数 / 训练区域 / 原点 / 运行参数 / 搜索区域 / 图形 / 结果 / 终端**；
  - 内嵌显示从当前右侧自绘画布换为 `VtkCloudView`，显示「显示结果」开关与记录下拉（来自 `RecordStore`）。
- 工具语义对齐表（本轮目标）：

| 我们现有 | VisionPro 对应 | 改造要点 |
|---|---|---|
| `PointCloudRegistrationTool` | 3D PatMax / 3D Align | 训练区域 `Cog3DBox`（可拖拽手柄 + 尺寸/平移/旋转数值）、原点（`Cog3DTransformRigid`）、搜索区域 `Cog3DBox`（`ICog3DShape`）、运行参数（`NumberToFind`、`AcceptThreshold`、`ClutterMultiplier`、`Timeout`、`LocationConstraintMode`、`RunMode`、`ScoreMode`、`StartPose`、角度区域 `ZoneAngleFirst/Second/Third` 的 Low/High/Overlap + `ZoneAngleDecomposition`、`XYZOverlap`）、训练数据抓取（`TrainVisionData`）/模板保存加载、结果表（`ID/Score/Coverage/Clutter`，位姿经 `GetPose()` 分解为 X/Y/Z/Rx/Ry/Rz）与显示位姿/边界框（`GetBoundingBox()`）/训练模型（`GetVisionData()`）；记录键与图形键对齐 VP；算法在现有 FPFH+ICP 外包一层区域裁剪/多实例/评分 |
| `PointCloudPlaneFitTool` + `PointCloudPlaneSegmentTool` | 3D Plane Estimator | 合并为一个「平面估计」工具（或保留内部模式）：`FitMethod`(Points/Area) × `ZLookupMethod`(SinglePixel/NeighborhoodMedian/Neighborhood) × `RobustFitParameters.RobustFitTechnique`(AllPoints/AdaptiveRANSAC)、`PlaneDirection`(PositivePixelSpaceZ/NegativePixelSpaceZ)、`ResidualsRMSThreshold`、`RegionMode` + `InputImageMask`；输出 `Plane`(法向+偏移，`GetTilt/GetRotation`)、`ResidualsRMS`、`NumberOfPointsUsedInEstimation`，内点/外点云作扩展；平面图形+法向箭头；记录键按 `CurrentRecordConstants`/`LastRunRecordDiagConstants` 对齐 |
| `PointCloudHeightTool` | 3D Height Calculator | 基准面 `BasePlane` 由上游平面估计输出（或本地固定平面），不在工具内做自动拟合；`RunParams`：`PlaneSide`、`HeightRangeFilterEnabled/Low/High/Mode`、`LowTailFrac/HighTailFrac`、`StdDevMult`、`IncludeHistogramInResult`、`ComputePixelCountsDiagImage`、`RegionMode`、掩膜；输出 `Minimum/Maximum/Mean/Median/LowTail/HighTail/MeanPlusStdDevMult/StdDevMult/Histogram/PixelCounts/PixelCountsDiagImage`（无 `Range` 属性）；高度着色标尺与这些结果图形 |
| `PointCloudVolumeTool` | 3D Volume Calculator | 基准面 `BasePlane`、区域 `Region`、`RunParams`：`PlaneSide`、`MinimumHeightThreshold`、`ComputePixelCountsDiagImage`、`RegionMode`、掩膜；输出仅 `Volume`、`PixelCounts`、`PixelCountsDiagImage`（无基准面积/最大高度/网格分辨率）；基准面与被用像素（`UsedPixels`）图形 |
| `PointCloudSectionTool` | 3D Cross Section | 截面区域为 2D 仿射矩形 `CogRectangleAffine`（`ProfileParams.Region`，3D 视图中可拖矩形再投影回 2D），`CuttingPlane` 由区域中心线派生；算子集合（`ExtractPoint`/`ExtractLineSegment`/`ExtractCornerV2`/`DistancePointPoint`/`DistancePointLine`/`AngleLineLine`/`AreaLineSegments` 等，多输入按算子名引用），每算子带 `Tolerance` 与 `Status`；结果从 `OutputProfile` 与算子读取；工具本身无 `Region`/`Result` 属性，结果图形走 `LastRun.CombinedGraphics`（Features/Measurements） |
| `PointCloudMergeTool` / `PointCloudTransformTool` | VisionData Stitch / Rerender | 本轮保留算法，补齐记录/3D 图形/面板骨架；拼接的 `OutputEnable`/`OverlapMode`(MaxZ/MinZ/NearestImageCenter/Priority)/`ScaleMode`(XYZ/Input/FirstInput)/`XYMode`(Limit/Auto)/`ZMode`(UseZMin/Auto)/`OutputSpaceName3D`/`SharedSpaceName3D` 等列入后续 |
| 其余 3D 工具（Source/Save/Voxel/PassThrough/Outlier/DepthToCloud/CloudToHeight/Cluster/ShapeFit/LineFit/Compare/Distance/Angle/LineCaliper） | 扩展工具（VP 无直接对应） | 统一面板骨架、记录键、3D 图形交互与 VTK 显示；参数与结果格式向 VP 风格靠拢（结果表、图形键、输出命名） |

- 3D 图形扩展：`Frame3DGraphic` 补齐 `Cog3DBox`（8 角点手柄 + 平移/旋转）、`Cog3DSphere`、`Cog3DCircle`、`Cog3DLineSeg`、`Cog3DPoint`、标签等形状的图形封装（对应 VP 9.5 的 `Cog3DBoxGraphic/Cog3DSphereGraphic/Cog3DCircleGraphic/Cog3DLineSegGraphic/Cog3DPointGraphic/Cog3DRectangleGraphic/Cog3DLabelGraphic`）与图形样式（`Color`、`Opacity`、`LineWidth`、`MarkerSize`、`Visible`、`DisplayState`、`Interactive`）；`Cog3DPlane`、`Cog3DCylinder` 在 VP 9.5 没有对应图形类，作为我们的自扩展补齐（平面法向箭头、圆柱线框）；图形契约继续走 `get3DGraphicBase/set3DGraphicBase`，JSON 持久化。
- 面板实时性：图形编辑后写回工具参数，按「电动模式（自动重算）」开关决定是否自动执行并刷新记录；结果页与 3D 视窗同源（记录）。
- 数据结构对照与来源见 `doc/vp-3d-api-reference.md`（含各工具类/RunParams/Result 属性类型、枚举值、记录键常量）。

### 2.7 深度图（Range 图）+ 2D 彩色/灰度图双数据模型 + 3D 相机接入（面向工业现场）
> 结论：**能做到，且应以深度图为主数据形态**。一般 3D 相机（结构光/ToF/激光轮廓）输出的是「一张 2D 彩色或灰度图 + 一张与之像素对齐的深度图（每个像素一个 Z/距离值）」；VisionPro 的 `CogImage16Range` 也是这种 2D 栅格图（外加 x/y/z 物理尺度、无效值、坐标系），大部分 3D 工具直接在它上面按像素/邻域计算，需要点云时再转换。我们当前只有无序点云 `FPointCloud`，需要把「深度图 + 对齐 2D 图」补成与点云并列的一等数据类型。

- **新增 `FRangeImage`（`FarmeToolBase/RangeImage.h`，零 Qt/VTK/PCL/OpenCV）——格式规范已定稿：`doc/range-image-format.md`**：
  - 深度栅格：`width/height` + `std::vector<float> depth`（行优先，单位米，轴向 Z，无效像素 = NaN，float32 可无损容纳 16 位原始值）；**不内嵌彩色/灰度像素**；
  - 坐标模型（双模型）：`ScaleOffset`（`X=xOffset+u*xScale, Y=yOffset+v*yScale`，VP `Cog3DTransformLinear`/Gocator 式）或 `Pinhole`（`X=(u-cx)*Z/fx, Y=(v-cy)*Z/fy`，Basler blaze/RGB-D 式）；`cx/cy/fx/fy`、可选 `pose`（3×3 R + t，等价 `RootFromSensor3D`）、`coordinateSpace`（默认 `Sensor3D`）；原始量化元数据 `zScale/zOffset/invalidRaw`；v1 不含畸变系数（由采集端校正）；
  - 帧元数据：`timestamp`、`frameId`、`encoder`；
  - 派生接口：`toPointCloud()`（按坐标模型展开，可带对齐彩色）、`fromPointCloud()`（按模型投影，同像素默认取最近最小 Z）。
- **对齐的 2D 彩色/灰度图**：仍用现有 `Image` 终端（`cv::Mat`），与 `Range` 同宽高、像素对齐、同帧号配对；工具需要颜色时加可选 `ColorImage` 输入；源节点输出 `Range` + 可选 `ColorImage` 两个终端。
- **工具直接吃深度图，点云是可选的派生形态**：
  - 新终端类型 `PinType::RangeImage`（追加在 `PinType` 枚举末尾，已有取值不变，契约版本 +1）；相机读取工具同时输出 `Range`(RangeImage，含深度+对齐灰度/彩色)、必要时拆出 `ColorImage`(Image) 供 2D 工具使用；
  - 3D 工具的**默认/首选输入就是深度图**（主输入终端名统一 `InputImage`，对齐 VisionPro 属性名）：平面估计、高度计算、体积计算、截面分析、3D 模板匹配按像素栅格 + 邻域直接算（高度差、有效像素掩码、Z 连续性、行/列剖面、ROI 掩膜都天然是 2D 操作）；带 `xScale/yScale/zScale` 的像素坐标可直接换到物理坐标；需要 PCL 的点云算法（FPFH/ICP、聚类、体素等）在边界用 `toPointCloud()` 适配；
  - 转换工具：`RangeToPointCloudTool`（深度图→点云，带对齐颜色）与 `PointCloudToRangeTool`（点云→深度图，按指定视角/尺度栅格化）；现有 `DepthToCloudTool` 改为复用 `FRangeImage`（支持 16U/32F、scale、对齐彩色）；
  - 深度图也可直接当 `Image` 接现有 2D 工具（16bit/32F，附 x/y 尺度），与 VP「2D 工具处理 Range 图」一致；现有 `CloudToHeightTool` 保留为点云侧兼容路径；现有点云输入终端继续可用（基类在边界自动转 `FRangeImage`）。
  - 输出形态跟随输入：深度图输入→深度图/数值结果为主；点云输入→点云/数值结果；记录键按 VP 命名。
- **3D 相机/传感器接入（采集层独立插件，算法层不绑 SDK）**：
  - 抽象 `IFrame3DSource`（枚举设备→打开/关闭→触发/连续→取帧：深度图 + 对齐 2D 灰度/彩色图 + 时间戳 + 编码器；参数：曝光/增益/激光/触发模式/ROI/Z 单位/无效值/深度范围）；
  - 接入路径按优先级：
    1. 文件/回放源（先做）：深度 PNG/TIFF（16/32bit，配套 JSON/YAML 提供 `xScale/yScale/zScale`、`invalidValue`）+ 对齐彩色/灰度 PNG/JPG；`.cdb/.idb`、PCD/PLY/XYZ；
    2. 通用标准后端：GigE Vision 3D / GenICam GenDC / GenTL（深度图 + 彩色/灰度分量，覆盖支持标准的 3D 相机，不绑厂商）；
    3. 厂商 SDK 适配插件（按实际选型逐个接）：Cognex 3D 传感器 / LMI Gocator / Keyence / Mech-Eye / Zivid 等，编译为独立采集插件 DLL，缺失不影响主程序；
  - 多相机/传感器：先支持多源同时取帧与简单合并（配合后续 Stitch），相机标定/手眼标定/坐标系树（`Cog3DCoordinateSpaceTree` 等价物）列为后续专项（阶段 7）。
- **显示**：
  - 2D 显示：深度图直接以 2D 灰/伪彩图显示（可叠加对齐彩色图、ROI/图形），与现有 `ImageViewWidget` 共用；
  - 3D 显示：`VtkCloudView` 由深度图栅格 + 尺度直接生成高度面/点云（`vtkImageData`/structured grid 或有序点云），支持自动分辨率下采样、无效点剔除、灰度/彩色贴图叠加；点云与深度图同一套交互/相机/图形。
- **兼容性**：现有 21 个点云工具、终端与工程 JSON 不动；深度图能力以新终端/新工具/新插件追加，点云路径继续保留。

### 2.8 坐标系与空间树（结论：需要引入最小内核，UI/标定后置）
- **为什么需要**：深度图/点云、2D/3D 图形、ROI、工具参数、记录都以「坐标系」为基准。VisionPro 的 `CogImage16Range` 自带坐标空间树（`Sensor3D` / `Raw2D` 等），工具参数与结果图形用空间名引用（`SelectedSpaceName3D`、`FixturedSpaceName`、`RootFromSensor3D`）；没有空间树，夹具（Fixture）、多相机拼接、手眼标定、跨空间图形/记录都无从落地。
- **最小内核（现在做，成本低，避免返工）**：
  - `FCoordinateSpaceTree`（`FarmeToolBase/CoordinateSpace.h`，零 Qt/VTK/PCL）：节点 = 唯一空间名 + 父节点 + 变换；同时维护 3D 树（刚体/线性变换，米）与 2D 树（仿射：像素↔空间，供 2D 工具/图形映射）；根空间固定 `Root`，默认子空间 `Sensor3D`、`Raw2D`（恒等/尺度映射）；支持 `addSpace(name, parent, transform)`、`transform(from,to)`、`selected3D/selected2D`、最近公共祖先路径合成、序列化 JSON；
  - `FRangeImage`：`coordinateSpace` + `pose` 升级为携带 `shared_ptr<const FCoordinateSpaceTree>` 与 `selectedSpaceName3D/2D`（默认树只有 `Root/Sensor3D/Raw2D`，与原字段等价，旧用法零成本兼容）；
  - `FPointCloud` 增加可选 `spaceName`/共享空间树（空 = 默认当前空间），图形 `Frame2DGraphic/Frame3DGraphic` 带 spaceName；工具参数按需加 spaceName 下拉，结果/记录记录其所在空间；
  - Fixture 类工具（后续）按 VP 语义在输出图像的空间树里追加新空间，下游工具/图形用名字引用。
- **后置项（阶段 7）**：空间树编辑 UI（名称/父子/变换查看）、标定/手眼/多相机拼接产生空间节点、坐标系可视化（坐标轴/网格）、`Cog3DCoordinateSpaceTree` 等价的完整 API 兼容层。
- **验收（最小内核）**：单位测试覆盖变换合成/求逆与往返；默认树行为与现有单空间一致，现有示例与工程文件不受影响；序列化往返一致。

---

## 3. 分阶段实施计划

> 顺序原则：先修独立且影响日常使用的问题（终端、记录），再换 VTK 渲染底座，再做依赖二者的布局与 3D 工具对齐。括号为粗略规模（人日，仅用于排序）。

### 阶段 0：技术验证 Spike（已完成 2026-12-31）
- 获取/编译独立 VTK 9.3.1（Qt5 + MSVC v143 x64）：
  - 源码：`D:/VTK/src`（v9.3.1 源码包），构建目录 `D:/VTK/build`，安装目录 **`D:/VTK/install`**（`lib/cmake/vtk-9.3/VTKConfig.cmake`，63 个 DLL、约 123 MB）；
  - 裁剪模块（`VTK_GROUP_ENABLE_*=DONT_WANT` + 显式启用）：GUISupportQt、RenderingCore/OpenGL2/FreeType/ContextOpenGL2/Annotation/UI、InteractionStyle/Widgets、FiltersCore/General/Sources/Geometry、IOGeometry/IOImage/IOXML/IOXMLParser、Common* 依赖自动带入；`CMAKE_CXX_FLAGS=/MP` 开启 MSVC 多进程编译（注意 Git Bash 下需 `MSYS_NO_PATHCONV=1` 避免 `/MP` 被转成路径）；
  - `QVTKOpenGLNativeWidget.h` 在 `D:/VTK/install/include/vtk-9.3`，DLL 在 `D:/VTK/install/bin`。
- 独立 Spike（`D:/VTK/spike`）：Qt5 QMainWindow + `QVTKOpenGLNativeWidget` + `vtkGenericOpenGLRenderWindow` 加载 `App/Examples/data3d/cluster_scene.xyz`（1250 点）→ vtkGlyph3D 球点渲染 + TrackballCamera + 截图 `D:/VTK/spike/shot.png` 成功，验证 Qt5.14.2/MSVC v143/VTK 9.3.1 链路可用。
- 集成约定（阶段 3 落地）：顶层 CMake 增 `VF_WITH_VTK/VTK_DIR` 可选查找，仅 `FrameImageView` 链接 VTK imported targets（算法 DLL 不链接）；构建后把 `D:/VTK/install/bin/*.dll` 拷到 `App/`；`PointCloudCanvas` 以兼容 API 的 `VtkCloudView` 替换（后续阶段），打包脚本（VisionFrame.iss）补 VTK DLL 与 plugins。
- 验收：Spike 在 Qt 窗口显示点云并可旋转/缩放/截图（已完成）；待阶段 3 完成 `VisionFrame.exe` 内替换。

### 阶段 1：终端模型对齐 VisionPro（3~5 人日）
- 数据层：`FTerminal` 扩展（id/name/label/description/owner 等）；节点终端集合 `NodeTerminals`；`PortConfig` 迁移为 `hiddenIds/extraTerminals/labels`（兼容旧 JSON）；普通工具移除自定义终端追加，ToolBlock 增加用户定义 `Inputs/Outputs`（Name/Type/Description/Value/GUID）与 `binding`，对外终端 = 自动推导 + 用户定义。
- 单一入口：`TerminalOps` + `IToolEditorHost` 新终端接口；`EditorToolHost` 与 `VisonFrame::onNodeEditRequested` 接 `terminalsChanged` 回调；`PointCloudToolWidget` 实现 `takePortsChanged()`。
- 界面：终端页改为 VP 风格表格（名称/方向/类型/值/描述）；「添加终端」对话框统一为按类型分组的终端树（系统/应用/隐藏终端）；ToolBlock 增删改/改值/绑定下拉；右键菜单与面板按钮共用同一动作。
- 验收：三处入口弹同一个终端树；任一处增删/隐藏/重命名/改值，节点端口、连线清理、面板终端页、显示下拉即时一致（运行中提示停止后重建连线）；改名不断链（按 ID）；ToolBlock 可新增输入/输出并在子图绑定，保存/加载往返一致；旧 `.vfproj` 的 `removed/extra/labels` 自动迁移。

### 阶段 2：Record 体系（4~6 人日）
- 新增 `FRecord/RecordStore` 与工具引用策略虚函数；`TaskItem` 执行接入；`EditorToolHost` 试运行接入（preview 语义）。
- `FrameToolBase` 契约新增记录相关虚函数（默认实现不破坏现有工具）；`doc/plugin-contract.md` 升级契约版本。
- `ImageDisplayWidget` 与 `PointCloudToolWidget` 记录下拉改读同一 `RecordStore`；终端页值列改读记录；记录选中持久化 path。
- 验收：
  - 两处下拉是同一批记录对象（路径与指针一致），任选其一另一处同步；
  - 工具试运行产生的记录主页面可即时看到（同引用），确认/取消语义符合设计；
  - 支持一个透传型测试工具：输出不新建 record 而是引用输入 record；
  - 运行后显示自动刷新，旧记录可回看（LastRun 保留）。

### 阶段 3：VTK 3D 视窗替换（6~9 人日）
- **接入（已完成 2026-12-31）**：
  - 顶层 CMake 新增 `VF_WITH_VTK` / `VF_VTK_ROOT`（默认 `D:/VTK/install`），`find_package(VTK COMPONENTS ...)` 并创建 `vf::vtk` imported target；注意 PCLConfig 会把 `VTK_DIR` 缓存改指向 PCL 自带 VTK，必须 `FORCE` 覆盖；
  - `FrameImageView` 私有链接 `vf::vtk` + 编译定义 `VF_VIEW_HAS_VTK`（算法/工具程序集不链接 VTK）；
  - `VisionFrame` POST_BUILD 自动把 `${VF_VTK_ROOT}/bin/*.dll`（63 个）拷到 exe 同级（`App/`）；安装包 `VisionFrame.iss` 递归打包 `App`，VTK DLL 自动带入；
  - Release 构建通过，示例 headless 正常。
- `VtkCloudView` 第一版（已完成 2026-12-31，`FrameImageView/VtkCloudView.{h,cpp}`）：点数/点色（高度 Jet LUT、单色、原始 RGB）/点大小、面片渲染（PointCloudMesher 按聚类三角化）、高度色带区间、轨迹球相机（Z 朝上）、ResetCamera/轴向视图、CloudGraphics 标记与线段叠加、相机状态读写、右键请求显示设置、截图；独立验证程序（`D:/VTK/spike_view`）加载 cluster_scene.xyz 点模式/面片模式截图正常。
- `VtkCloudView` 3D 图形渲染（已完成 2026-12-31）：`setShapes3D` 线框+手柄点+Marker 渲染（Box/Rect/Plane/Sphere/Cylinder/LineCaliper/Segment/Polyline，颜色/选中高亮/显示结果开关），测试程序叠加 Box 截图正常。
- `VtkCloudView` 3D 图形交互（已完成 2026-12-31）：在 VTK 控件上装事件过滤器实现左键拾取/拖拽——手柄命中(≤11px)拖拽 `moveHandle`、图形体拖拽 `translate`、选中图形旋转轴(3 轴)拖拽 `rotateAboutAxis`、空白点击取消选中并放行给轨迹球旋转；拖拽发出 `shape3DSelected/shape3DEdited`；合成鼠标事件测试手柄拖拽（Box size 0.10/0.10/0.04 → 0.091/0.1007/0.0355，中心偏移）通过。
- `VtkCloudView` 切换与画布替换（已完成 2026-12-31）：
  - `PointCloudView` 改用 `VtkCloudView`（`PointCloudView.ui` customwidget），`canvas()` 返回 `VtkCloudView*`；`PointCloudDisplayDialog`、`PointCloudToolWidget`、`VisionFrame`（工程界面设置）显示偏好统一为 `VtkCloudView::DisplayPrefs`；旧 `PointCloudCanvas.{h,cpp}` 已从代码与构建中移除。
  - 自动 LOD：渲染前按相机距离/场景半径在面片（半透明）与点之间切换（`AutoLOD/FacesOnly/PointsOnly`）；仅改着色/色带/显示偏好时不再复位相机。
  - 左下角固定 XYZ 坐标轴（`vtkOrientationMarkerWidget` + `vtkAxesActor`，随相机旋转）。
  - 修复：高度色带曾因 `UseLookupTableScalarRange(true)` 使用 LUT 默认 0..1 导致全部映射为蓝色，去掉后按 Z 范围正常上色；右键拖动不再误触显示设置弹窗（拖动 >4px 视为缩放/平移）。
  - 验证：`D:/VTK/spike_panel` 实例化 `PointCloudView`（加载 UI、点云、Box 3D 图形）截图正常：高度色带、图形线框/手柄、坐标轴、点数摘要均显示；截图 `D:/VTK/spike_panel/panel.png`。
- 待做（后续阶段）：标签文字/半透明面片填充；交互对齐 VP 的点击坐标轴吸附/鼠标坐标；示例 04/05/07/13 人工走查；与 Record（阶段 2）联动的显示记录切换。

### 阶段 4：工程级 UI 布局（3~4 人日，依赖阶段 2/3）
- 扩展 `ui` JSON：主窗口、多显示卡片（记录绑定、视图类型、图像缩放/平移、点云相机/显示偏好、结果开关）、列数。
- 去掉 `DisplayPrefs` 全局静态，改为工程会话偏好；`MultiDisplayWidget` 支持序列化/恢复/重建/清空。
- 切换/新建/打开工程时应用对应布局；老工程默认布局兼容；保存/切换时收集布局。
- 验收：A/B 两个工程各自保存显示窗口数量、列数、记录绑定、相机角度与显示偏好，来回切换互不干扰，重启后保持；老工程可正常打开。

### 阶段 5：3D 工具对齐 VisionPro（7~12 人日，依赖阶段 2/3）
- 统一 3D 面板骨架与页签（设置/图形/结果/终端；3D PatMax 专用页签）。
- 按 §2.6 表格逐项改造：平面估计、高度、体积、截面、3D 模板匹配；其余工具统一记录/图形/面板。
- 3D 图形补齐（Box/Plane/Sphere/Cylinder 等手柄与 JSON 持久化）；工具图形与 VTK 视图双向绑定。
- 验收：各工具页签/参数/结果项/记录键与 VP 9.5 API 文档（`doc/vp-3d-api-reference.md`）对应；3D PatMax 示例 07 位姿结果不回归；训练/搜索区域框可在 3D 视窗拖动并重算；截面/平面/高度/体积结果图形正确（高度/体积基准面来自外部 `BasePlane`，截面区域为 2D 仿射矩形）。
- **进度（2026-12-29，契约 v8）**：已按 `doc/vp-3d-api-reference.md` 完成 5 个主工具的界面/参数/流程对齐（按用户确认：**直接切换 VP 口径**，旧 `.vfproj` 参数键与旧输出终端不再兼容，示例 05/06/07 已改为新口径）——
  - 终端/图形：新增 `PinType::Plane` / `FPlane3D`（`FarmeToolBase/Plane3D.h`，`FPlane3DPtr` 载荷）与 `Frame3DGraphicRect`（`Frame3DGraphic`）；平面拟合输出 `Plane/ResidualsRMS/NumberOfPointsUsedInEstimation`，截面输出 `Output/Profile/CuttingPlane` + 每算子 `<名>/<名>.Y/<名>.Status`，高度/体积新增 `BasePlane` 必填输入，3D PatMax 输出 `Score/Coverage/Clutter/ID/PoseX/Y/Z/Rx/Ry/Rz/Accepted`。
  - 平面估计器：`fitMethod`(Points/Area)、采样点列表（`numPoints/addPoint/deletePoint/setPoint`，JSON `samplePoints`）、`zLookupMethod`+邻域、`regionShape/regionMode` 仿射矩形、`planeDirection`、`robustFitTechnique`(AllPoints/AdaptiveRANSAC)+`distanceThreshold/assurance/worstCaseProportionOutliers`、`residualsRMSThreshold`、`timeout`；图形契约 2 个可编辑图形（点=Marker、区域=Rect）与 2 个只读结果图形（Plane+Label）。`inputImageMask`/`RegionMode`/`worstCaseProportionOutliersMode` 仅保存。
  - 高度/体积：`planeSide`、高度范围过滤（Enable/Low/High/Mode）、`lowTailFrac/highTailFrac/stdDevMult`、`includeHistogramInResult`（256 bin 直方图 + Offset/Scale）、`minimumHeightThreshold`、`PixelCounts` 四项；`computePixelCountsDiagImage` 仅保存，区域内点处理为 XY 矩形筛选（`region*`）。
  - 截面：`profileRegionShape`(RectangleAffine/WholeImage)+`profileCenterX/Y/SideXLength/SideYLength/Rotation`、`profileDefaultSpaceName`、`useInputProfile`；夹具 `profileSpaceSelection/ExistingSpaceName/NewSpaceName/pinRegions/OffsetX/Y/RotationDeg`；`operators` 列表 15 种类型（ExtractPoint/ExtractLineSegment/ExtractCornerV2/ExtractCircleFit/DistancePointPoint/DistancePointLine/AngleLineLine/AreaLineSegments/IntersectLineLine/PointLineSegment/LineSegmentPointPoint/MidpointPointPoint/NearestPoint/PointCircle/PointAreaResult），按算子名引用上游、每算子带区域/公差/显示选项与 Status；`ExtractCornerV2` 为近似实现、`areaMaxFillLength` 仅保存。
  - 3D PatMax：训练参数（`trainVisionDataPath`、终端 `TrainVisionData` 优先、`trainFromInput`、`granularity/granularityAutoSelect/granularityFineFraction`、`trainTimeoutMs/Enabled`、`trained`、训练/清除训练流程）、训练区域（`trainRegionShape` Box/WholeTrainImage + `trainBox`）、原点（`originX/Y/Z/Rx/Ry/Rz` + 中心/对齐到点云）、运行参数（`numberToFind/acceptThreshold/clutterMultiplier/timeoutMs/Enabled/locationConstraintMode/runMode/scoreMode/saveTrainedVisionDataInResults/zoneAngleDecomposition/xyzOverlap/zoneAngleFirst~Third(Low/High/Overlap)/startPoseX~Rz`）、搜索区域（`searchRegionShape` + `searchBox`）、图形 0=训练框/1=搜索框、结果图形 0~2 坐标轴+3 标签+4 边界框及 `showPose/showBoundingBox/showTrainedModel` 联动。
  - 面板：`PointCloudToolWidget` 的 `buildDynamicPages` 为 5 个工具各建 VP 页签结构（平面估计器=采样/配件/图形/结果；高度与体积=设置/区域/图形/结果；截面=个人资料/夹具/运算符/图形/结果；3D PatMax=训练参数/训练区域/原点/运行参数/搜索区域/图形/结果），结果页含 VP 结果属性表；`TaskGraph` 路径键新增 `trainVisionDataPath`；修复 `FJson` 数组读取临时对象悬空导致 `operators`/`samplePoints` 未加载的问题。
  - 验证：全量 Release 构建通过；headless 示例 05/06/07 输出正确（05 平面 rms≈0.00010、高度 Hmin≈-0.0004/Hmax≈0.0304、体积≈0.000196；06 截面 rmse≈0.00007/topU≈0.0580；09 位姿≈(0.0298,-0.0103,0.0047) Rz≈20.0°±0.6°（真值 20°、见 `App/Examples/README.md`）score=1.0、比对 maxdev=0.0042/meandev=0.0007；注：早期记录的 17.6° 是偏离真值的旧样本，批次 F 复测 4 次 Rz 19.99~20.54°）。
  - 未完成：3D PatMax 多实例结果（`NumberToFind>1` 仍只输出 1 个结果）、`ExtractCornerV2` 精确算法、range image 区域/掩膜与 `PixelCountsDiagImage` 诊断图、Record 键名体系与 VTK 渲染（阶段 2/3 依赖）。

- **进度（2026-12-31，批次 F，契约 v9）**：阶段 5 的「3D 对齐收口」部分完成——
  - **3D PatMax 多实例（`NumberToFind>1`）已完成**：`PointCloudRegistrationTool` 外层按「取最佳位姿 → 剔除已匹配区（模板包围球中心随 `Tinv` 落到运行时空间，半径×1.2）→ 复用模型侧 FPFH 缓存重跑粗/精配准」迭代，终止条件 = N / 未达 `acceptThreshold` / `timeoutMs`；位姿去重（中心距 <0.5×球半径 且 姿态差 <5°），上限 8。`ID/Score/Coverage/Clutter/PoseX..Rz/Accepted` 仍为最佳实例；`NumberToFind>1` 时追加 `Count`(Int) 与 `Result{i}.ID/Score/Coverage/Clutter/PoseX..Rz`（i=1..N，ID 从 0 递增、唯一）。**`NumberToFind==1` 时终端集合与输出键不变**（示例 09 回归：位姿 (0.030,-0.010,0.0047)、Rz 20.0°±0.6°、score 1.0，对照 `App/Examples/README.md` 真值 20°）。多实例用一次性工程验证：两实例 `Count=2`、两实例 `PoseX` 相差 0.1497 m（应为 +0.15 平移）、`Score2=1.0`。
  - **3D 面板骨架统一已完成**：`PointCloudToolWidget` 非 VP 页签的 3D 工具由「图形属性塞在设置页」改为独立顶层「图形」页签 → 21 个 3D 工具统一「设置 / 图形 / 结果 / 终端」四页签（5 主工具保留各自 VP 页签结构 + 图形子页签）；顶部「显示结果」开关写 `cloudDefaults.showResult3D`；记录下拉/值列读 `RecordStore`；内嵌显示为 `VtkCloudView`，无自绘画布。页签切换改按页指针判定（「图形」页只存在于部分工具，下标会错位）。
  - **裁决（F2.1 记录键 VP 口径）**：**本轮不改名**，保留现有终端名（`Input/Output/Profile/NumUsedPixels/…`）。**批次 F 裁决：终端/记录键 VP 命名随 P1-03（深度图输入）一批迁移；CombinedGraphics 随图形记录类型设计**。**2026-12-31 用户更新指示（覆盖旧口径）：开发阶段不考虑旧工程兼容，P1-03 时直接改 VP 口径（不做加载器旧名→新名映射），开发完成后重新生成 App/Examples 下所有示例工程**。
  - **终端可见性（`shownIds`，方案 A）**：`FTerminal::visibleByDefault=false` 的终端（3D PatMax 的 `Result{i}.*`）此前被 `normalizePortConfig` 的一次性 `normalized` 门漏掉、会直接露在节点上。现改为两条规则：默认显示终端看 `hiddenIds`（`!hiddenIds.contains(id)`），默认隐藏终端看 `shownIds`（`shownIds.contains(id)`）；`portConfig` JSON v2 新增 `shownIds` 键（总是写出），旧工程缺该键时把 `!visibleByDefault && !hiddenIds.contains(id)` 的终端迁移进 `shownIds`；`TerminalOps` 的 Show/Hide 按上述规则维护两侧列表；`PointCloudToolWidget` 提交 `numberToFind` 后调 `notifyPortsChanged()` 让宿主重算终端集合。详见 `doc/plugin-contract.md` §5.1。
  - **记录键 / 图形键核对结论（未改名，见上裁决）**：VP 记录键与现有终端名存在差异，见下表。改终端名会同时打断 `.vfproj` 的 `fromPin/toPin` 与界面取值 path（示例里 `Input` 被 21 条边引用、`NumUsedPixels` 被 2 条引用），本轮按「不得破坏 headless 输出与现有 UI 取值路径」保守处理，未改名、未加重复终端；`CombinedGraphics` / `TrainImage` / `TrainRegion` 属记录与图形体系（RecordStore 目前只承载 `NodeData`，不含图形记录），需与「图形记录类型」一并设计。

    | 主工具 | 架构要求的记录键 | 现状 | 差异 |
    |---|---|---|---|
    | PlaneEstimator | `LastRun.InputImage` / `LastRun.Plane` / `LastRun.CombinedGraphics` | 输入终端 `Input`、输出 `Plane` | 缺 `InputImage` 命名与 `CombinedGraphics` |
    | HeightCalculator | `LastRun.BasePlane` / `LastRun.Result` / `LastRun.CombinedGraphics` | `BasePlane` ✓；结果拆成 `Minimum/Maximum/…` 终端 | 缺聚合 `Result` 与 `CombinedGraphics` |
    | VolumeCalculator | `LastRun.BasePlane` / `LastRun.UsedPixels` / `LastRun.Result` | `BasePlane` ✓、`Volume`、`Num*Pixels`、`Output` | 缺 `UsedPixels`(掩膜/被用像素) 与 `Result` |
    | CrossSection | `LastRun.OutputProfile` / `LastRun.CombinedGraphics` | `Output`/`Profile`/`CuttingPlane` + 算子终端 | 缺 `OutputProfile` 命名与 `CombinedGraphics` |
    | 3D PatMax | `Current.TrainImage` / `Current.TrainRegion` / `LastRun.InputImage` / `LastRun.CombinedGraphics` | 输入 `Input`/`TrainVisionData`、输出 `Output`/`Score`… | 缺 `Current.TrainImage/TrainRegion` 与 `CombinedGraphics` |

    图形键（`0=采样点 1=区域 2=结果平面`、`0=训练框 1=搜索框 2~4=位姿轴+标签 5=边界框`）在现有契约里分「可编辑图形 / 只读结果图形」两个列表（`get3DGraphicBase` / `get3DResultGraphicBase`），3D PatMax 已按 0=训练框 1=搜索框、0~2=位姿轴 3=标签 4=结果框实现；平面估计器缺少「采样点」图形类型（需新增点集图形），`CombinedGraphics` 记录亦未建模。
  - **仍留待后续**：P1-02~P1-07（`RangeToPointCloudTool`/`PointCloudToRangeTool` 转换工具、3D 工具深度图输入 `InputImage`+`ColorImage`、`FCoordinateSpaceTree` 空间树、深度图 2D/3D 显示、深度文件回放、UI 界面优化）；P2-01~P2-05（逻辑工具补齐、3D 视窗增强、拼接/重渲染参数、精度补齐（`ExtractCornerV2`/`PixelCountsDiagImage`）、文档与测试资产）；以及上表的记录键/图形键改名（按上裁决随 P1-03 一批迁移）。

- **进度（2027-01-02，P1-03，契约 v10）**：**阶段 5 的「终端/记录键 VP 口径迁移」结案**（P1-03 一大批，任务卡见 `doc/p1-03-task-cards.md`）——
  - 5 主工具改为**双输入**：`Input`(PointCloud) → **`InputImage`(RangeImage，必填)** + 新增可选 **`ColorImage`(Image，默认隐藏)**，
    并保留可选 **`InputCloud`(PointCloud)** 直连入口（声明顺序 `InputImage` → `InputCloud` → `ColorImage`；
    两路**互斥**：只连一路按其计算，**同时连接直接报错** `InputImage 与 InputCloud 同时连接，请只连接一路`）；
    工具边界换算点唯一（`cloudutil::inputCloudFromRange`：`InputImage` → `toPointCloud()`，`InputCloud` 直接取点云）。
    需要深度图时走 **`PointCloudToRangeTool`**（ScaleOffset 栅格、同像素 MinZ、尺度全显式）——它是转换器，
    **不是**点云进 5 主工具的唯一通路（原因见 `doc/p1-03-contract-addendum.md` §1：单层深度图表达不了多层遮挡点云）。
  - 新增 **`DepthImageSourceTool`**（「深度图读取」）：16U/32F 单通道 PNG（`IMREAD_UNCHANGED`）→ `FRangeImage`，
    参数全显式（`depthPath/colorPath/model/xScale,yScale,xOffset,yOffset/fx,fy,cx,cy/zScale,zOffset/invalidRaw/coordinateSpace`），
    `colorPath` 非空才声明 `ColorImage` 输出（终端集合随参数变化，改完 `notifyPortsChanged()`）。
  - 终端/记录键改名与新增：`Profile`→**`OutputProfile`**、`NumUsedPixels`→**`UsedPixels`**；
    高度/体积末尾追加 **`Result`**(String，JSON；高度 15 键、体积 5 键)；3D PatMax 末尾追加 **`TrainImage`**(PointCloud)、
    **`TrainRegion`**(String)。`Output`/`CuttingPlane`/算子终端/`NormalX..Rotation`/`Score..Accepted`/`Result{i}.*` 不变。
  - §2.6 对照表里的差异逐项结账（`CombinedGraphics` 留 P0-11 尾巴）：

    | §2.6 / 记录键核对表差异 | 本批结果 |
    |---|---|
    | PlaneEstimator 主输入缺 `InputImage` 命名 | **已改**：`Input`→`InputImage`(RangeImage) + 新增 `ColorImage` |
    | HeightCalculator 缺聚合 `Result` | **已改**：`Result`(String, JSON, 15 键，默认隐藏) |
    | VolumeCalculator 缺 `UsedPixels`、`Result` | **已改**：`NumUsedPixels`→`UsedPixels`、新增 `Result`(5 键) |
    | CrossSection 缺 `OutputProfile` 命名 | **已改**：`Profile`→`OutputProfile`（算子终端不变） |
    | 3D PatMax 缺 `TrainImage`/`TrainRegion` | **已改**：输出终端末尾追加（均默认隐藏） |
    | 深度图输入（`InputImage`+`ColorImage`） | **已改**：5 主工具齐活，深度图成为主输入（见阶段 5B 进度） |
    | 各工具 `CombinedGraphics` 记录 | **仍缺**：`RecordStore` 现只承载 `NodeData`，图形记录类型未建模 → 留 **P0-11 尾巴** |
    | `PixelCountsDiagImage` 诊断图 | **仍缺**：`computePixelCountsDiagImage` 仍只有参数、不出图 → **P2-04** |
    | 平面估计器「采样点」点集图形类型 | **仍缺**：现用 `Marker` 图形近似、无多点图形类型 → **P2-04/P2-05** |
    | VP 的 `Current.*`/`LastRun.*` 记录键前缀 | **有差异（保留）**：本项目用 `RecordStore` 的 `path = 块.节点.终端` + `usage(Current/LastRun/OutputNew)` 表达同一语义 |
  - 示例与基线：`App/Examples/03_3D点云检测/07,08,09` 改名为新终端名（点云侧直连 **`InputCloud`**，基线按原值），
    新增 **`14_深度图驱动3D检测.vfproj`**（双支路对照：支路 A 同场景同栅格的「深度 PNG 路 vs 可见面点云路」、支路 B 完整点云细栅格转换进 `InputImage`（R4 裁定），覆盖 5 主工具 + PatMax）；
    数据由 `App/Examples/data3d/generate_examples.py` 生成（16 位深度 PNG + 对齐彩图 + `*_visible.xyz`）；基线与 A14 实测值见 `App/Examples/README.md`（U-011 回填）。

### 阶段 5B：深度图（Range）数据底座与 3D 相机接入（7~12 人日，依赖阶段 2，可与阶段 4/5 并行）
- `FRangeImage`（2D 深度栅格 16U/32F + 对齐灰度/彩色图 + `xScale/yScale/zScale` + 无效值/坐标系/内参）+ `PinType::RangeImage`（契约版本 +1）；`RangeToPointCloudTool` / `PointCloudToRangeTool`，`DepthToCloudTool` 并入 `FRangeImage`。
- 3D 工具以深度图为默认输入：平面估计、高度、体积、截面、3D 模板匹配直接按像素栅格/邻域/掩膜计算（Z 连续性、行/列剖面、ROI 掩膜天然 2D）；需要 PCL 的算法经 `toPointCloud()` 适配；点云输入继续兼容。
- 2D 显示（深度图灰/伪彩 + 对齐彩色 + ROI/图形）与 3D 显示（深度栅格 + 尺度生成高度面/有序点云，VTK）。
- 回放源：深度 PNG/TIFF（16/32bit + scale/invalid 配置）+ 对齐彩色/灰度图；PCD/PLY/XYZ；`.cdb/.idb` 按格式开放程度支持。
- 采集插件：`IFrame3DSource`（深度图 + 对齐 2D 图 + 时间戳/编码器）+ 通用 GenTL/GenDC 后端 + 至少 1 家目标 3D 相机 SDK 适配（独立插件 DLL，按实际选型）；先做单相机连续/软触发取帧。
- 验收：深度图驱动平面/高度/体积/截面/3D 模板匹配得到与点云路径一致的结果；2D/3D 视窗显示正常（含对齐彩色）；回放源 + 至少一款真实 3D 相机可连续取帧进入检测链路；现有 21 个点云工具回归通过。
- 后续专项（阶段 7，按需）：多相机标定/拼接（Stitch）、手眼标定、3D 位移传感器编码器拼接/场标定；空间树最小内核 `FCoordinateSpaceTree` 随阶段 5B 一起落地（见 §2.8），编辑 UI 与标定产生空间节点后置。
- **进度（2026-12-31，批次 F，契约 v9）**：只落了**数据层**——`FarmeToolBase/RangeImage.h`（`FRangeImage`：depth float32/米/NaN=无效、`ScaleOffset`/`Pinhole` 两种坐标模型 + `xScale/yScale/xOffset/yOffset`/`fx/fy/cx/cy`、`zScale/zOffset/invalidRaw`、`coordinateSpace/hasPose/rotation/translation`、`timestamp/frameId/encoder`，以及 `toPointCloud`（未标定→`false` + 原因）/`fromPointCloud`（ScaleOffset 投影 + `MinZ/FarthestZ/MeanZ` 同像素竞争））、`PinType::RangeImage`（末尾追加，`FRangeImagePtr` 载荷）、`tests/RangeImageTest.cpp` 33 项 `check()` 断言 + 9 条 `static_assert` 全部通过（未标定失败并给原因、尺度往返 0 误差、NaN 像素往返仍为 NaN、三种同像素竞争策略、Pinhole 换算、自动推导宽高、离群点/NaN 坐标不撑爆宽高与尺寸越界输出空图、复用对象时旧元数据复位、`hasPose` 外参、既有 PinType 取值不变）。`fromPointCloud` 对非有限坐标跳过、单轴索引与整图像素上限保护，超限输出空图。**未做**：`RangeToPointCloudTool`/`PointCloudToRangeTool`、`DepthToCloudTool` 改造、3D 工具 `InputImage`(RangeImage) 输入、深度图 2D/3D 显示、深度文件回放与 sidecar、`FCoordinateSpaceTree`、3D 相机采集插件（见 P1-02~P1-06）。

- **进度（2027-01-02，P1-03，契约 v10）**：深度图从「数据结构」走到 **5 主工具的实际输入**（本批最小落地，任务卡 `doc/p1-03-task-cards.md` + 附录 `doc/p1-03-contract-addendum.md`）——
  - **已落**：`PinType::RangeImage` 首次被工具使用；`DepthImageSourceTool`（16U/32F 单通道深度 PNG → `FRangeImage`，
    参数全显式、无 sidecar，`ValidPixels` 输出，`colorPath` 非空才带出 `ColorImage`）；
    `PointCloudToRangeTool`（点云 → `FRangeImage`，ScaleOffset 栅格、同像素 **MinZ**、`width/height<=0` 按投影上界推导）；
    5 主工具为双输入：`InputImage`(RangeImage) 为深度图主输入、`InputCloud`(PointCloud) 为显式直连点云入口
    （点云可直连 `InputCloud`，深度图路径经 `PointCloudToRangeTool`）；示例 07/08/09 走 `InputCloud`（基线=原值），
    14 支路 A 用「16 位深度 PNG 路 vs 可见面点云路」同栅格对照验证 A14；支路 B（PatMax）按 R4 裁定改用完整点云
    `part_moved.xyz` 经细栅格（`xScale=5e-5`）转换 + 模板 `part_template.xyz`（09 参数），见 task-cards §6-R4。
  - **仍缺（本批明确不做）**：`FarthestZ/MeanZ` 竞争策略参数（现只用默认 MinZ）、`RangeToPointCloudTool`、
    `DepthToCloudTool` 改造为复用 `FRangeImage`（**P1-02**）；深度文件 sidecar `_depth.json`、对齐 `_color/_gray`
    自动配对、TIFF、裸 PNG 缺参的强制填写引导（**P1-06**）；深度图 2D 灰/伪彩与对齐彩色叠加、
    `RangeImage` 的 3D 高度面显示（**P1-05**）；`FCoordinateSpaceTree`（**P1-04**）；3D 相机采集插件（另立项）。
  - 口径与错误文案见 `doc/plugin-contract.md` §4.2.1；格式见 `doc/range-image-format.md`。

### 阶段 6：兼容、测试与文档（2~3 人日）
- 旧工具 JSON 参数兼容读取、旧 `.vfproj` 的 `ui` 缺省兼容；示例工程更新（3D 工具已按用户决定直接切换 VP 参数口径，不保留旧键兼容）。
- 测试：终端三入口、记录引用语义、布局切换、VTK 交互、headless 冒烟、DLL 依赖检查（无 Qt/VTK 泄漏）。
- 文档：`doc/plugin-contract.md`（记录契约/终端通知/UI 状态）、`doc/3d-tools-plan.md`、`doc/graphics-plan.md` 同步。

**总规模估算：约 34~54 人日**（不含外部 VTK 编译环境搭建时间；含阶段 5B 的 Range 数据底座与首款 3D 相机接入；多相机标定/手眼标定/Stitch 专项另计）。

---

## 4. 风险与对策
| 风险 | 对策 |
|---|---|
| VTK 9.3 + Qt 5.14.2 + MSVC 2026 编译/ABI 兼容 | 阶段 0 先验证；固定 VTK 版本与构建选项；独立安装目录，不进 PCL 目录 |
| PCL 自带 VTK 与独立 VTK 同名 DLL 冲突 | 算法 DLL 不链接任何 VTK；UI 层只链接独立 VTK；打包只带独立 VTK DLL |
| 大点云 VTK 渲染性能 | 自动分辨率/抽稀、LOD、可选 `vtkPointGaussianMapper`；保留每聚类尺度网格 |
| QOpenGLWidget 与 VTK OpenGL 上下文混用 | 统一由 `QVTKOpenGLNativeWidget` 管理 3D 上下文，2D 图像仍用现有 `ImageViewWidget` |
| Record 生命周期/内存 | 每节点只保留最新 `LastRun` 记录树，历史不无限积累；`shared_ptr` 引用语义，试运行取消时回滚快照 |
| 模态参数对话框期间主界面不刷新 | 终端变更回调即时刷新节点数据模型；需要时把参数对话框改为非模态/延迟 `refreshNodePins` |
| 布局切换与老工程兼容 | `ui` 带 `version`；缺字段回落默认；切换工程先重建显示窗口再应用窗口状态 |
| 3D 相机 SDK 绑定/授权/版本差异 | 采集层独立插件 DLL（`IFrame3DSource`），算法与主程序不依赖具体 SDK；优先标准 GenTL/GenDC 后端 + 文件回放，厂商 SDK 按需单独适配 |
| Range 图与点云语义不一致（无效值/尺度/Z 方向） | `FRangeImage` 明确单位、`invalidValue`/`valid` 掩码、`xScale/yScale/zScale`、坐标系名；互转工具做单元测试（往返误差/无效点） |

---

## 5. 待确认（开工前拍板）
1. **VTK 获取方式**：推荐本机源码编译 `VTK 9.3.x`（开启 `GUISupportQt`，安装到 `D:/VTK`），作为新构建依赖；是否接受安装包体积增加与一次编译成本？备选：不编 Qt 模块，用 Win32 窗口句柄嵌入（不推荐，交互与维护差）。
2. **Record 试运行语义**：工具面板点「执行」的记录是否实时推到主页面（同一记录引用，主页面即时变化），取消对话框时回滚？推荐「是」，最贴合 VP 同引用。
3. **3D 工具范围**：本轮按 §2.6 只对齐 5 个主工具（模板匹配/平面/高度/体积/截面），其余扩展工具只统一面板+记录+VTK 图形；还是把「拼接/重渲染」也一起按 VP 参数语义改造？
4. **布局保存粒度**：是否需要连工具参数对话框的尺寸/位置、 docks 尺寸一起保存？（推荐保存主窗口 + 多显示卡片完整状态 + 工具对话框尺寸，不做停靠布局重构）
5. **终端范围**：阶段 1 是否一次做到「普通工具终端只读 + ToolBlock 用户定义输入/输出/绑定 + 终端页 VP 风格」？其中 ToolBlock 端子的「从其他工具拖拽终端」是否需要首期做，还是先用绑定下拉？推荐先下拉、拖拽放后。
6. **3D 相机选型**：阶段 5B 先接哪款 3D 相机/传感器（品牌型号、接口是 GigE Vision 3D/GenDC 还是厂商 SDK、输出是 Range 图还是点云+灰度）？建议先给一款目标机型 + 一份样机数据，采集插件按它落地，其余走回放/标准后端。

### 2.9 逻辑/脚本定位（结论：不做 VisionPro 式全局脚本）
- **不做 Job/ToolGroup 全局脚本**：主流程控制（运行/停止/单步/循环、触发、通信、流程调度）已由宿主和现有流程工具承担，全局脚本只会增加部署/调试/安全成本。
- **逻辑用拖拽工具表达**：现有「逻辑」类已有 条件判断、条件分支、格式化、延时、脚本；需补齐常用块：数学/表达式运算、逻辑门(AND/OR/NOT)、选择/开关(Select，Bool 选通两路数据)、常量/变量(Set/Get)、计数器、遍历(ForEach 对多结果/点云列表)、字符串/JSON 处理、时间/计时。能覆盖绝大多数工业检测的分支、计算、计数与循环逻辑。
- **脚本仅作兜底**：保留单节点 `ScriptTool`（已有）给特殊算法/临时逻辑用，不放进主流程必经路径；ToolBlock 的用户定义终端 + 绑定已覆盖 VP ToolBlock 脚本最常见的「动态/自定义输入输出」需求，无需 ToolBlock 脚本体。
- **可维护性**：图结构可静态检查、可 headless 执行、可单步调试，比全局脚本更适合部署到产线。
