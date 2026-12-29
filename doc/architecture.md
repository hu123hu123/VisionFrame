# VisionFrame 整体架构

> 本文档由阅读 VisionFrame 源码生成，描述系统的分层架构、模块职责、核心数据流、线程模型与部署视图。
> 配套可视化架构图见 `doc/architecture.html`。

---

## 1. 项目概述

VisionFrame 是一个基于 **Qt5 + OpenCV** 的可视化视觉任务框架，采用「蓝图（Blueprint）」方式组织图像处理流程：

- 用户从**工具面板**拖入工具节点（图像源、灰度、模糊、模板匹配、仿射变换、图像截取、图像保存、入队/出队等），在**画布**中连线构成数据流图；
- 每个**任务（Task）**运行在独立线程（`QThread`）中，按**拓扑顺序**周期执行图中的全部节点；
- 执行中的节点会**高亮**显示（运行中=绿、成功=复原、失败=红）；
- 支持**多任务**管理、任务间通过**命名队列**跨线程传递数据；
- 项目以 `.vfProj`（JSON）格式保存/加载。

## 2. 总体分层架构

```
┌──────────────────────────────────────────────────────────────────────┐
│                            表示层（VisionFrame.exe）                  │
│  ┌──────────────┐ ┌──────────────────┐ ┌──────────────────────────┐   │
│  │ 工具面板     │ │ 蓝图编辑器        │ │ 图像显示 / ROI 编辑        │   │
│  │ ToolPalette │ │ NodeEditorView   │ │ ImageDisplayWidget       │   │
│  │            │ │ NodeEditorScene │ │  ├ ImageViewWidget        │   │
│  │            │ │ NodeGraphicsItem │ │  └ RoiImageViewWidget      │   │
│  │            │ │ PinItem/WireItem │ │                          │   │
│  └──────────────┘ └──────────────────┘ └──────────────────────────┘   │
│  ┌──────────────┐ ┌──────────────────┐ ┌──────────────────────────┐   │
│  │ 任务/状态面板  │ │ 日志面板          │ │ 运行控制                 │   │
│  │ TaskStatus   │ │ LogPanelWidget   │ │  TaskController         │   │
│  │ Panel        │ │ QtLogBridge       │ │  TaskItem(每任务一线程)  │   │
│  └──────────────┘ └──────────────────┘ └──────────────────────────┘   │
└──────────────────────────┬───────────────────────────────────────────┘
                           │ 调用
┌──────────────────────────▼───────────────────────────────────────────┐
│                        工具注册表（FrameToolRegistry.dll）             │
│              ToolFactory（全局单例，工具类型注册/查找/创建）             │
└───────┬──────────────────────────────────────────┬─────────────────┘
        │ 插件 C ABI（vfPluginApiVersion / vfRegisterTools）
        │                                             │ 虚接口继承
┌───────▼───────────────────┐          ┌──────────────▼──────────────────┐
│  工具插件（FrameImageTools 等）   │          │        基础接口库             │
│  ImageSourceTool          │          │  FrameToolBase.dll（工具基类）   │
│  ImageGrayscaleTool       │◄─────────│  FrameCameraBase.dll（相机基类） │
│  ImageBlurTool            │  实现    │  FrameLog.dll（日志/崩溃）        │
│  TemplateMatchTool        │          │  FrameQueueTool.lib（数据队列）   │
│  AffineTransformTool      │          │  FrameImageView.dll（图像显示）   │
│  ImageSaveTool/ShotTool   │          │                                  │
│  FrameEnQueue/DeQueueTool │          │                                  │
└───────────────────────────┘          └──────────────────────────────────┘
        │ 依赖
┌───────▼───────────────────────────────────────────────────────────────┐
│                        第三方运行时                                      │
│        Qt 5.14.2（Core/Gui/Widgets）   ·   OpenCV 4.12.0（opencv_world） │
└──────────────────────────────────────────────────────────────────────┘
```

### 2.1 模块职责一览

| 模块 | 类型 | 输出 | 职责 |
|---|---|---|---|
| `FarmeToolBase` | 动态库 | `App/Bin/FrameToolBase.dll` | 工具抽象基类 `FrameToolBase`、终端结构 `FTerminal`、`PinType`、`ToolResult`、ROI 结构 `FRect` |
| `FrameLog` | 动态库 | `App/FrameLog.dll` | 无 Qt 依赖的进程级日志单例 `vflog::Logger`、崩溃捕获 `CrashReporter` |
| `FrameCameraBase` | 动态库 | `App/Bin/FrameCameraBase.dll` | 相机抽象基类 `FrameCameraBase`（`GetImge`） |
| `FrameImageView` | 动态库 | `App/FrameImageView.dll` | 可复用图像显示视图 `ImageViewWidget`、ROI 视图 `RoiImageViewWidget`、`matToQImage` |
| `FrameToolRegistry` | 动态库 | `App/FrameToolRegistry.dll` | 工具注册表 `ToolFactory`、插件 C ABI 契约头 `FrameToolPlugin.h` |
| `FrameQueueTool` | 静态库 | `Include/lib/FrameQueueTool.lib` | 线程安全队列 `FrameDataQueue`、队列注册表、入队/出队工具 |
| `FrameImageTools` | 插件 DLL | `App/Bin/plugins/FrameImageTools.dll` | 内置图像工具集 + 参数控件 + 插件注册入口 |
| `VisionFrame` | 可执行 | `App/VisionFrame.exe` | 主程序：蓝图编辑器、任务调度、图像显示、日志/状态面板、工程管理 |

## 3. 核心数据流

### 3.1 蓝图编辑流（工具 → 图模型）

```
工具面板 ToolPaletteWidget（双击 / 拖拽）
   │  mimeData: application/x-vf-tool = typeId
   ▼
NodeEditorView::dropEvent / toolActivated
   │
   ▼
NodeEditorScene::addNode(typeId, pos)
   │  ToolFactory::create(typeId) 创建工具实例
   │  GraphNodeData{id=UUID, toolTypeId, title, pos, tool=shared_ptr}
   │  m_graph->nodes.append(...) → rebuild() → graphChanged()
   ▼
TaskGraph（数据模型，与 UI 解耦）
```

连线交互：输出终端拖拽 → `PinItem::wireDragStarted/Moved/Ended` → `NodeEditorScene::tryConnect` → `TaskGraph::canConnect` 校验（方向/类型/单入边/无环）→ 写入 `edges`。

### 3.2 任务执行流（图模型 → 线程执行）

```
TaskController::StartAllTasks()
   │
   ▼ 每个 TaskItem::StartTask() → QThread::start()
   ▼
TaskItem::run()   （while !m_stop）
   │
   ├─ 有图（graph.nodes 非空）→ doTask() → executeGraphOnce()
   │     │  Kahn 拓扑排序（topoOrder），有环则中止并记录入环节点
   │     │  按拓扑序逐节点：
   │     │    1. 收集上游边指向本节点的 inputs（按终端名）
   │     │    2. 置 m_nodeStates[id]=Running（UI 高亮绿）
   │     │    3. node->tool->execute(inputs, outputs)
   │     │    4. 保存 outputs 到节点，置 Success/Failed
   │     └─ m_frameCounter++
   │
   ├─ 无图但有 m_tools（旧线性路径）→ 顺序执行每个工具
   │
   └─ 帧间隔 msleep(m_frameIntervalMs)
```

### 3.3 跨任务数据流（命名队列）

```
任务A（生产者）                             任务B（消费者）
FrameEnQueueTool::execute()               FrameDeQueueTool::execute()
   │  setTargetQueueName("任务B")             │  sourceQueueName（默认=所属任务名）
   ▼                                        ▼
FrameDataQueueRegistry::getOrCreate("任务B")   FrameDataQueueRegistry::getOrCreate("任务B")
   │  shared_ptr<FrameDataQueue>                │
   └──────────────► FrameDataQueue ◄───────────┘
                    enqueue(std::any)
                    dequeue() 阻塞等待（超时/stop 唤醒）
```

- `TaskItem` 构造时创建自己的 `FrameDataQueue`，并以**任务名**注册到 `FrameDataQueueRegistry`；
- `FrameDeQueueTool` 的 `execute()` 是**线程启用条件**：阻塞直到源队列有数据或被 `stop()` 唤醒；
- 队列停止时 `dequeue` 返回 `false`，工具返回 `ToolInterrupted`，任务线程优雅退出。

### 3.4 图像显示流

```
TaskItem::executeGraphOnce() 每帧更新节点 outputs（m_outputMutex 保护）
   │
ImageDisplayWidget::reloadPixmap()（33ms 定时器）
   │  任务/节点/输出终端/帧计数 去重，未变化则跳过
   ▼
TaskItem::snapshotNodeOutputs(nodeId, out)   // 线程安全读取
   ▼
matToQImage(cv::Mat) → QImage
   ▼
ImageViewWidget::setImage() → 场景内显示，自适应/缩放/平移
```

### 3.5 ROI 编辑流（工具 ↔ 显示视图双向同步）

```
用户双击节点 → VisionFrame::onNodeEditRequested
   │
   ├─ tool->getRoiRect(&probe) 返回 true → 支持 ROI 编辑
   │     │ 取第一个 PinType::Image 输入终端
   │     ├─ showNodeInput(nodeId, inPin)：把显示切到上游节点输出
   │     ├─ enterRoiEdit(tool)：视图开启 ROI 拖拽，回填已有 ROI（无则默认中央 1/3）
   │     ├─ 用户拖拽绘制/移动/改大小 → RoiImageViewWidget::roiChanged
   │     ├─ clampRoiToImage() 边界裁剪
   │     └─ setRoiRect(FRect) 写回工具，同时回写视图（所见即所得）
   │
   └─ 不支持 ROI → 参数对话框（ToolEditorFactory 按 typeId 取界面，宿主只认 IFrameToolEditor）
```

## 4. 线程模型

| 线程/对象 | 说明 |
|---|---|
| GUI 主线程 | 主窗口、蓝图编辑器、图像显示、日志面板、状态面板（200ms 刷新） |
| 每个 `TaskItem` 一个 `QThread` | 任务执行线程，按帧间隔（默认 33ms）周期执行整图 |
| 日志回调线程 | `vflog::Logger` 的 UI sink 在任意工作线程被调用；`LogPanelWidget` 用互斥缓冲 + 80ms 定时器批量刷入表格模型 |
| 诊断定时器 | 主线程每 10s 记录进程工作集与存活工具实例数（类别 `diag`） |

**并发安全关键点：**

- 节点输出与运行态由 `TaskItem::m_outputMutex` 保护（`snapshotNodeOutputs` / `nodeRunStates` / `currentNodeId`）；
- `FrameDataQueue` 内部 `QMutex + QWaitCondition`，支持阻塞/超时/非阻塞出队；
- `FrameDataQueueRegistry` 内部 `std::mutex` 保护注册表；
- `vflog::Logger` 内部 `std::mutex` 保护历史缓冲与文件写入。

## 5. 部署视图

```
App/
├── VisionFrame.exe              # 主程序（GUI 与 --headless 同一二进制）
├── Qt5Core.dll / Qt5Gui.dll / Qt5Widgets.dll
├── opencv_world4120.dll
├── FrameImageView.dll           # 含 Q_OBJECT，随 exe 放置
├── FrameLog.dll                 # 进程级日志单例，隐式链接
├── FrameToolRegistry.dll        # 工具注册表锚点（宿主与插件共用）
├── platforms/qwindows.dll       # Qt 平台插件
├── Bin/                         # 业务 DLL（延迟加载）
│   ├── FrameToolBase.dll
│   ├── FrameCameraBase.dll
│   └── plugins/
│       └── FrameImageTools.dll # 工具插件（宿主启动时扫描）
└── logs/                          # 运行日志与崩溃转储 dumps/
```

- 业务 DLL 通过 `/DELAYLOAD` 延迟加载，`main()` 中 `SetDllDirectoryW("...\\Bin")` 先行执行；
- Linux 下通过 RPATH `$ORIGIN;$ORIGIN/Bin;$ORIGIN/..` 定位依赖；
- `Include/include/` 为对外公共头（SDK），`Include/lib/` 为导入库/静态库。

## 6. 关键技术机制

### 6.1 工具插件机制（工具 / 界面两个程序集）

- 契约版本 `VF_PLUGIN_API_VERSION = 3`；
- **工具程序集**（`FrameImageTools.dll`）：导出 `vfPluginApiVersion` + `vfRegisterTools`（由 `VF_PLUGIN_EXPORT_MAIN()` 生成），
  只依赖 Qt Core + OpenCV，无任何 UI 代码；
- **界面程序集**（`FrameImageToolsUI.dll`）：导出 `vfPluginApiVersion` + `vfRegisterEditors`（由 `VF_UI_PLUGIN_EXPORT_MAIN()` 生成），
  按 `typeId` 把参数编辑器注册进 `ToolEditorFactory`，依赖 Qt Widgets；
- 宿主 `ToolPluginManager::loadAll(bool loadUi)` 扫描 `<exe>/Bin/plugins/`，按导出符号识别类型，校验版本后注册，
  单个程序集失败仅记日志；`--headless` 传 `false` 跳过界面程序集；
- 自注册：工具用 `VF_REGISTER_TOOL`，界面用 `VF_REGISTER_TOOL_EDITOR`，两个导出文件都不随增减而修改；
- 宿主取界面：`ToolEditorFactory::instance().create(node->toolTypeId, node->tool.get())` → `IFrameToolEditor::widget()`，
  不 include 任何工具头、不做 `static_cast`；界面程序集不链接工具 DLL（只 include 工具头）。

### 6.2 终端（终端）系统

- `PinType`：`Image / Bool / Int / Double / String / Any`；
- 声明为 Image 的终端，其 `std::any` 内部承载 `cv::Mat`；
- 连线规则：输出→输入、类型匹配（或任一侧 `Any`）、输入终端最多一条入边、不允许成环；
- 工程文件中边（edges）的 `fromPin`/`toPin` 与 `GetTerminals` 声明的终端名一致。

### 6.3 参数持久化

- 两级机制：`SaveParamsToJson()/LoadParamsFromJson()`（新，工程文件使用）与 `LoadParam/SaveParam(strFilePath)`（旧接口存根）；
- 工程文件顶层结构：`{version, projectName, tasks: [{taskName, graph: {nodes[], edges[]}}]}`；
- 节点 `params` 对象原样传给 `LoadParamsFromJson`。

### 6.4 无头运行（边缘部署）

```bash
VisionFrame --headless /path/to/project.vfproj
```

- 无 GUI（`QCoreApplication`），加载插件 → 加载工程 → 启动全部任务 → 常驻直到 `SIGINT/SIGTERM`；
- 退出码：`0` 正常；`1` 缺少工程路径；`2` 工程加载失败。

## 7. 内置工具速查

| 工具 typeId | 显示名 | 分类 | 输入终端 | 输出终端 | 参数（JSON 键） |
|---|---|---|---|---|---|
| `ImageSourceTool` | 图像源 | 图像采集 | — | `OutputImage`(Image) | `imagePath` |
| `ImageGrayscaleTool` | 灰度化 | 图像处理 | `InputImage`(Image) | `OutputImage`(Image) | — |
| `ImageBlurTool` | 图像滤波 | 图像处理 | `InputImage`(Image) | `OutputImage`(Image) | `filterType`、`kernelSize`、`sigma`、`diameter` |
| `ImageThresholdTool` | 二值化 | 图像处理 | `InputImage`(Image) | `OutputImage`(Image) | `mode`、`threshold`、`maxValue`、`inverse`、`blockSize`、`c` |
| `MorphologyTool` | 形态学 | 图像处理 | `InputImage`(Image) | `OutputImage`(Image) | `opType`、`kernelShape`、`kernelSize`、`iterations` |
| `ImageEnhanceTool` | 图像增强 | 图像处理 | `InputImage`(Image) | `OutputImage`(Image) | `brightness`、`contrast`、`gamma` |
| `EdgeDetectTool` | 边缘检测 | 图像处理 | `InputImage`(Image) | `OutputImage`(Image) | `method`、`lowThreshold`、`highThreshold`、`aperture` |
| `ImageArithmeticTool` | 图像运算 | 图像处理 | `InputImage`(Image)、`InputImage2`(Image,opt) | `OutputImage`(Image) | `opType`、`constant`、`gain` |
| `ColorConvertTool` | 色彩转换 | 图像处理 | `InputImage`(Image) | `OutputImage`(Image) | `target`、`channel` |
| `HistogramTool` | 直方图均衡 | 图像处理 | `InputImage`(Image) | `OutputImage`(Image) | `mode`、`clipLimit`、`tileSize` |
| `MirrorTool` | 镜像翻转 | 图像处理 | `InputImage`(Image) | `OutputImage`(Image) | `direction` |
| `ResizeTool` | 图像缩放 | 图像处理 | `InputImage`(Image) | `OutputImage`(Image) | `mode`、`scale`、`width`、`height`、`interpolation` |
| `TemplateMatchTool` | 模板匹配 | 图像处理 | `InputImage`(Image) | `OutputImage`(Image)、`Score`(Double)、`X`(Double)、`Y`(Double)、`Found`(Bool)、`Angle`(Double)、`Scale`(Double)、`Count`(Int) | `template`(Base64 PNG)、`threshold`、`maxMatches`、`numFeatures`、`weakThreshold`、`strongThreshold`、`angleStart`、`angleEnd`、`angleStep`、`scaleStart`、`scaleEnd`、`scaleStep` |
| `BlobTool` | 斑点分析 | 定位 | `InputImage`(Image) | `OutputImage`(Image)、`Count`(Int) | `otsu`、`threshold`、`inverse`、`minArea`、`maxArea`、`maxCount` |
| `EdgeFindTool` | 边缘查找 | 定位 | `InputImage`(Image) | `OutputImage`(Image)、`PointCount`(Int)、`Angle`(Double) | `direction`、`polarity`、`threshold`、`blurSize`、ROI(`x`/`y`/`width`/`height`) |
| `LineFindTool` | 直线查找 | 定位 | `InputImage`(Image) | `OutputImage`(Image)、`LineCount`(Int)、`Angle`(Double) | `cannyLow`、`cannyHigh`、`houghThreshold`、`minLineLength`、`maxLineGap`、`maxLines`、ROI |
| `CircleFindTool` | 圆查找 | 定位 | `InputImage`(Image) | `OutputImage`(Image)、`CircleCount`(Int)、`Radius`/`CenterX`/`CenterY`(Double) | `dp`、`minDist`、`param1`、`param2`、`minRadius`、`maxRadius`、`maxCircles`、ROI |
| `FeatureMatchTool` | 特征匹配 | 定位 | `InputImage`(Image) | `OutputImage`(Image)、`Score`/`CenterX`/`CenterY`/`Angle`(Double)、`MatchCount`(Int) | `template`(Base64 PNG)、`numFeatures`、`ratio`、`minInliers` |
| `PixelStatTool` | 像素统计 | 测量 | `InputImage`(Image) | `OutputImage`(Image)、`Mean`/`StdDev`/`Min`/`Max`(Double)、`PixelCount`(Int) | ROI(`x`/`y`/`width`/`height`) |
| `AngleMeasureTool` | 角度测量 | 测量 | `InputImage`(Image,opt)、`P1X`~`P3Y`(Double,opt) | `OutputImage`(Image)、`Angle`/`AngleRad`(Double) | `p1x`、`p1y`、`p2x`、`p2y`、`p3x`、`p3y` |
| `DistanceMeasureTool` | 距离测量 | 测量 | `InputImage`(Image,opt)、`P1X`/`P1Y`/`P2X`/`P2Y`(Double,opt) | `OutputImage`(Image)、`Distance`(Double)、`Angle`(Double) | `p1x`、`p1y`、`p2x`、`p2y` |
| `AffineTransformTool` | 仿射变换 | 图像处理 | `X`(Double,opt)、`Y`(Double,opt)、`Scale`(Double,opt)、`Rotation`(Double,opt)、`InputImage`(Image) | `OutputImage`(Image) | `angle`、`scale`、`transX`、`transY`、`interpolation` |
| `ImageShotTool` | 图像截取 | 图像处理 | `InputImage`(Image) | `OutputImage`(Image) | `x`、`y`、`width`、`height`（ROI） |
| `ImageSaveTool` | 图像保存 | 图像处理 | `InputImage`(Image) | — | `savePath` |
| `ConditionTool` | 条件检测 | 逻辑 | `Value`(Double,opt)、`InputImage`(Image,opt) | `Result`(Bool)、`Value`(Double)、`OutputImage`(Image) | `compare`、`threshold`、`lower`、`upper`、`fallbackValue` |
| `BranchTool` | 条件分支 | 逻辑 | `Value`(Double,opt)、`TrueImage`/`FalseImage`(Image,opt) | `OutputImage`(Image)、`Result`(Bool)、`BranchIndex`(Int) | `compare`、`threshold`、`fallbackValue` |
| `DelayTool` | 延时 | 逻辑 | `InputImage`(Image,opt) | `OutputImage`(Image)、`DelayMs`(Int) | `delayMs` |
| `FormatTool` | 格式化 | 逻辑 | `V0..V(n-1)`(Double,opt，n 由 `format` 里的占位符推导)、`InputImage`(Image,opt)、`InputCloud`(PointCloud,opt) | `Text`(String)、`OutputImage`(Image) | `format`、`decimals`、`cloudAzimuthDeg`、`cloudElevationDeg`、`cloudPointSize` |
| `FrameEnQueueTool` | 入队工具 | 队列 | — | — | `targetQueueName` |
| `FrameDeQueueTool` | 出队工具 | 队列 | — | — | `sourceQueueName` |

> 注：`ImageGrayscaleTool` 只做灰度转换，二值化请用 `ImageThresholdTool`。
>
> **分类体系对齐 VisionMaster**：`图像采集` / `图像处理` / `定位` / `测量` / `逻辑`，工具箱按此顺序分组。
> 每个工具在注册时声明图标名，宿主用内置 SVG 资源渲染（见 7.2）。

### 7.1 模板匹配工具说明

算法为形状匹配（shape-based matching / LINEMOD，实现见 `FrameImageTools/ShapeMatcher.h`）：
只比梯度方向，不比灰度相关性，因此对光照/对比度/部分遮挡不敏感，并支持旋转与缩放搜索。

- **训练**：模板 = 训练图上的矩形 ROI 裁剪；按「角度范围 × 尺度范围」生成模板族
  （多角度由特征点旋转派生，多尺度按缩放后重提特征）。
- **持久化**：工程只存模板图（Base64 PNG）+ 训练参数，加载后首次执行时重建特征并缓存，
  不存特征文件，避免模板与参数不同步。
- **参数界面**（`TemplateMatchToolWidget`）分两页：`模板训练` 页框选 ROI 并可视化特征点；
  `匹配测试` 页选测试图直接看旋转框与结果表，改阈值/匹配数会自动重跑。
- **输出**：`Score` 为 0..1 的相似度；`X`/`Y` 为命中模板包围盒左上角；`Angle`/`Scale` 为命中模板的角度与尺度；
  `OutputImage` 里画的是贴合目标的旋转框 + 中心十字。
- **精度**：位置量化到最细层步长 T=4（约 ±2px），未做亚像素精修。

### 7.2 工具箱分类与图标

分类沿用 VisionMaster 的四级体系，工具在 `VF_REGISTER_TOOL_ICON` 里声明所属分类：

| 分类 | 工具 |
|---|---|
| 图像采集 | 图像源 |
| 图像处理 | 灰度化、图像滤波、二值化、形态学、图像增强、边缘检测、图像运算、色彩转换、直方图均衡、镜像翻转、图像缩放、仿射变换、图像截取、图像保存 |
| 定位 | 模板匹配、斑点分析、边缘查找、直线查找、圆查找、特征匹配 |
| 测量 | 像素统计、距离测量、角度测量 |
| 逻辑 | 条件检测、条件分支、延时、格式化 |

`ToolFactory::categories()` 按注册顺序去重，所以分组顺序即工具注册顺序。

图标：

- 资源在 `VisionFrame/icons/*.svg`，经 `icons.qrc` 编进 **宿主 exe**（前缀 `:/vf/icons/`）。
- 渲染在宿主侧 `NodeEditor/ToolIcons.{h,cpp}`：`QSvgRenderer` 自行绘制成 2x 位图再包成 `QIcon`，
  不依赖 Qt 的 svg 图片格式插件，部署时不用带 `qsvg.dll`。
- 工具注册时用图标名（`"blur"`）；第三方插件也可以直接传文件路径，宿主先查资源再按路径加载。
- 图标同时用于工具箱条目与参数对话框窗口图标。

### 7.3 终端系统（Terminal）

**项目里只有「终端」一个概念**，不再区分"端口 / 引脚"。终端 = 蓝图节点上的**具名出入口**。

系统分两层，职责分开：

| 层 | 谁决定 | 存在哪 |
|---|---|---|
| **注册层**：工具有哪些终端 | 工具代码（`GetTerminals()`） | 工具类本身 |
| **可见性默认值**：默认显示哪些 | 工具注册时每个终端的 `visibleByDefault` | `FTerminal` |
| **显示层**：这个节点实际显示哪些 | 界面配置（参数页 / 右键） | `portConfig.removed`（删掉的）/ `portConfig.added`（加回的） |

#### 注册层：工具代码注册终端

工具通过 `GetTerminals()` 声明自己能提供哪些终端，这是**全集**，也是唯一的真相来源：

```cpp
void FormatTool::GetTerminals(std::vector<FTerminal>& ts) const
{
    // 输入终端数量按格式模板里的 {n} 自动推导
    for (int i = 0; i < requiredInputCount(); ++i)
        ts.push_back({ "V" + std::to_string(i), PinType::Double, true, true });
    ts.push_back({ "InputImage",  PinType::Image,  true,  true });
    ts.push_back({ "Text",        PinType::String, false });
    ts.push_back({ "OutputImage", PinType::Image,  false });
}
```

约束：**只能依赖已加载的参数**（不能依赖执行期状态），否则工程加载时终端名对不上、连线会断。

`FTerminal::visibleByDefault` 对应 VisionPro 的 **Terminal Visibility**：工具把自己不常看的终端
（常量输出、调试图、中间量）声明为 `false`，节点上就不显示，保持蓝图干净；用户需要时从终端树加回来。
例：`DelayTool` 的 `DelayMs` 是常量输出，默认隐藏。

#### 显示层：界面决定显示哪些

`portConfig` 只记"删掉了哪些"（`removed`）和"改了什么名"（`labels`）：

```cpp
struct PortConfig {
    QStringList             removed;  // 节点上不显示的终端
    QVector<ExtraPort>      extra;    // 历史字段，用于加载旧工程；当前 UI 不再产生
    QHash<QString, QString> labels;   // 重命名：终端名 -> 显示名
};
```

生效终端 = `effectivePorts(tool, cfg)`，规则：

```
默认显示的终端：不在 removed 里        → 显示
默认隐藏的终端：在 added 里            → 显示
历史 extra 字段：加载旧工程时追加
```
宿主侧**所有**用到终端的地方（建节点、执行收集输入、图像显示找图像终端、清理失效连线）
都必须走这个函数，否则会出现"节点上看得见但执行时不认"的错位。

#### 添加终端：终端树

两个入口，同一个 `TerminalPicker`（`FrameImageToolsUI/TerminalPicker`，宿主与插件源码级复用）：

1. 参数对话框「终端」页 → [添加终端]
2. 蓝图节点右键 → [添加终端…]

树的结构：

```
▾ FormatTool                     ← 根节点 = 工具类名
    V0        Double  输入  已显示    ← 灰、不可选
    V1        Double  输入  已显示
    亮度和    Double  输入  已显示
    V3        Double  输入  可添加    ← 可选
    OutputImage Image 输出  可添加
```

- 已显示的终端置灰、`NoItemFlags`，防止重复添加；**类型列保留配色**，否则整行灰掉看不出数据类型
- 选中可添加项 → `setPortRemoved(name, false)`，按该终端的默认可见性记进 `removed` 或 `added`
- **不支持凭空追加终端**：终端是工具的对外契约，数量由工具自己决定

#### 命名与配色（对齐 VisionPro）

- 全名 `工具类名.终端名`，如 `FormatTool.V2`、`DelayTool.DelayMs`；终端页与终端树的 tooltip 显示全名
- 类型配色全局统一（蓝图引脚 / 终端页 / 终端树一致）：

  | 类型 | 颜色 |
  |---|---|
  | Image | 绿 |
  | Bool | 红 |
  | Int | 青 |
  | Double | 蓝 |
  | String | 橙 |
  | Any | 灰 |

#### 配置变更后重建

```
界面改配置 → notifyPortsChanged()（ToolPanel 置标志）
对话框关闭 → 宿主 editor->takePortsChanged() == true
        → NodeEditorScene::refreshNodePins(nodeId)
             1. 按新生效终端清理引用了已消失终端的连线
             2. 记住选中 → rebuild() → 恢复选中（位置由 GraphNodeData::pos 保证）
```

#### 与 VisionPro 的对应

| VisionPro | 本项目 | 状态 |
|---|---|---|
| Tool 的 Terminal（输入/输出） | `GetTerminals()` 注册的全部终端 | ✅ |
| Terminal Visibility（Always / Never） | `FTerminal::visibleByDefault` | ✅ |
| Terminal 强类型 + 类型配色 | `PinType` + 全局统一配色 | ✅ |
| Terminal 命名 `Tool.Terminal` | tooltip 显示全名 | ✅ |
| Terminal 旁直接显示当前值 | 参数对话框「终端」页；节点上未显示 | ⬜ |
| ToolBlock 容器 + 对外 Terminal 映射 | 无容器概念 | ⬜ |

### 7.4 顶层块与嵌套块（ToolBlock 两级模型）

项目里没有独立的「Task」概念，顶层容器就是 ToolBlock。两种 ToolBlock 共用同一份数据结构和终端推导，
**唯一区别是执行单元**：

| | 顶层 ToolBlock | 嵌套 ToolBlock |
|---|---|---|
| 数据 | `ProjectConfig::taskItems` 里的一个 `TaskItem` | `GraphNodeData::subGraph` |
| 执行 | **独占一个线程**，有自己的帧循环 | 父块执行流里的**一个节点**，同线程串行 |
| 并行 | 多个顶层块并行 | 不可并行，父块轮到它才跑 |
| 对外终端 | `TaskItem::blockTerminals()` | `blockPorts()` |
| 终端推导 | 未接上游的输入 / 未接下游的输出（同一套 `derive()`） | 同左 |

工程文件 v2：

```json
{ "version": 2, "projectName": "...",
  "blocks": [ { "blockName": "主处理块", "graph": { "nodes": [...], "edges": [...] } } ] }
```

旧的 `tasks` 结构（v1）不再兼容。

### 7.5 三粒度保存

| 粒度 | 后缀 | 内容 | 入口 |
|---|---|---|---|
| 整个项目 | `.vfproj` | `blocks[]` | 文件菜单 |
| 单个块 | `.vfblock` | 一个顶层块的图 + 块名 | 蓝图空白右键「导出当前块」 |
| 单个工具 | `.vftool` | 一个节点的 typeId + params + portConfig | 节点右键「导出此工具」 |

导入：空白右键「导入工具 / 导入块」。导入块时落地成一个容器节点（可继续双击编辑）。
单工具文件内部用「只含自己的图」包一层，复用图序列化，不另写一套节点序列化。

#### 块终端面板

底部 dock 做成两个标签页：**日志 / 块终端**（默认块终端）。

「块终端」显示**当前顶层块**的对外终端：未接上游的输入、未接下游的输出，以及它们的实时值。

- 值的来源：`graphPortBindings()` 给出「终端名 → 图内节点 + 终端」映射，
  再从 `TaskItem::snapshotNodeOutputs()`（内部加锁）取该节点的输出
- 输入终端显示「（待外部输入）」——顶层块没有上游
- 刷新：复用 200ms 状态定时器，且只在当前页是块终端时才刷

和参数对话框的「终端」页的区别：

| | 参数对话框「终端」页 | 底部「块终端」 |
|---|---|---|
| 作用域 | 单个工具（节点上的引脚） | 顶层块（对外接口） |
| 编辑 | 可删除/重命名/添加 | 只读 |

### 7.6 多显示窗口

右侧「图像显示」dock 里是 `MultiDisplayWidget`，用它替换了原来单个 `ImageDisplayWidget`：

- 显示区**没有工具条**：排列与增删由宿主「布局」菜单驱动
  （`显示排列` 1/2/3 列互斥 + `添加显示窗口`），删除用卡片标题栏的 ×
- 卡片 = 标题栏（序号 + ×）+ 一个独立的 `ImageDisplayWidget`
- 网格用 `QGridLayout` 按「当前列数」填格，行数 = `ceil(n/cols)`；切换列数只重排不重建控件
- 卡片 `Expanding`，窗口少于可视空间时自动拉伸填满，多了就出滚动条
- 至少保留一个窗口（只剩一个时 × 置灰）
- 整体操作（ROI 编辑、showNodeInput）统一走 `primaryDisplay()`（第一个窗口），
  其余窗口只跟随 `refreshTasks` 刷新下拉

## 九、界面与执行的分离

早期界面直接读写执行线程正在用的对象（`GraphNodeData::outputs` 和 `node->tool`），
运行中一点就崩或者靠"锁死整个界面"绕开。现在按三层彻底分开：

| 数据 | 谁写 | 界面怎么拿 |
|---|---|---|
| 执行结果 | 执行线程写 `TaskItem::m_nodeOutputs` | `snapshotNodeOutputs()`（加锁拷快照） |
| 工具实例 | 界面改完参数后**整体替换** `node->tool` | 面板操作的是**参数副本** |
| 图结构（节点/连线/终端数） | 界面写，但**运行中不重建** | 停止后 `refreshNodePins` 才生效 |

### 执行结果独立存储

```cpp
QHash<QString, std::map<std::string, NodeData>> m_nodeOutputs;  // 在 TaskItem 内部
```

`GraphNodeData::outputs` 不再参与执行。好处：
- 界面删节点、改连线都不会让执行线程踩空
- 界面只能通过加锁快照读，永远看不到中间态

节点上显示的值、块终端面板、图像显示，全都走 `snapshotNodeOutputs`。

### 工具实例：副本编辑 + 原子替换

```
打开面板 → ToolFactory::create(typeId) 建副本 → LoadParamsFromJson(原参数)
        ↓ 面板所有操作（改参、试运行）都作用于副本
关闭面板 → task->replaceTool(nodeId, 副本)
        ↓
执行线程持着旧实例的 shared_ptr 跑完本轮，下一轮自然用新实例
```

所以**运行中改参数是安全的**（下一帧生效），不需要把界面锁死。

`shared_ptr` 的取用与替换都由 `TaskItem::m_nodeMutex` 保护。

### 唯一的例外

终端数量（`portConfig` 引起的引脚增删）在运行中不重建引脚——那属于改图结构，
停止后再生效，运行中只打一条警告日志。

### 锁的使用约定（血泪教训）

`TaskItem` 里有两把非递归 `QMutex`：`m_outputMutex`（执行结果）、`m_nodeMutex`（工具实例）。

**约定：所有带锁的辅助函数，调用方不得再持同一把锁。**

反例（曾导致「点停止整个界面卡死」）：

```cpp
void TaskItem::releaseGraphOutputs()
{
    QMutexLocker lock(&m_outputMutex);   // 持锁
    for (auto& n : m_graph.nodes)
        clearNodeOutputs();              // 内部又锁同一把 → 同线程自锁
}
```

工作线程在 `run()` 末尾调用它 → 线程自己卡住 → 主线程 `StopTask()` 的 `wait()` 永远等不到
→ 整个界面无响应。

正例：直接调 `clearNodeOutputs()`，让锁只出现在最内层。

> 这类 bug 用 headless + `taskkill` 测不出来（强杀掩盖了优雅退出路径），
> 必须在 GUI 里真正点一次「停止」。

#### 结构快照

`runGraph()` 每轮开始会在 `m_nodeMutex` 内拷贝一份「节点（id + 工具实例 + 子图 + portConfig）」和「边」，
本轮执行全程只看这份快照。

原因：`graph.nodes` / `graph.edges` 是界面在改的数据。界面上删个节点、加条连线都可能让
`QVector` 重分配，工作线程遍历到一半就是野指针。有了快照，界面改结构最多影响下一轮，
不会让当前这轮踩空。

### 加锁点清单（TaskItem）

| 锁 | 保护对象 | 持锁范围要求 |
|---|---|---|
| `m_outputMutex` | `m_nodeOutputs`、`m_currentNodeId`、`m_nodeStates` | 只包住一次读写，**不调用其它加锁函数** |
| `m_nodeMutex` | `node->tool` 的取用/替换、结构快照 | 同上 |

所有加锁都写成独立 `{ }` 作用域，工具执行、文件 IO、`wait()` 一律在锁外。
