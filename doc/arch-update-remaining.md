# VisionFrame 增量架构设计（终端 / Record / 工程布局 / 3D 工具对齐）

> v1.0｜架构：高见远｜输入：`prd-update-remaining.md`、`update-plan-vtk-record.md` §2.2/2.3/2.4/2.6/2.9、`range-image-format.md`、`plugin-contract.md`(v8)
> 基线：HEAD 663da11（VtkCloudView 完成、3D 面板已用 TerminalPicker）

## 0. 关键决定（先看这 6 条）

| # | 决定 | 影响面 |
|---|---|---|
| D1 | `FTerminal::id` = **稳定键**；工具声明终端 `id == name`（name 不可改），ToolBlock 用户终端 `id` = GUID。连线/记录 path 仍按 `name`，**改名只改 `label`** → 不断链，且 `GraphEdgeData` 不用动 | 全图零迁移 |
| D2 | `PortConfig` v2 = `hiddenIds` + `extraTerminals` + `labels`。可见性统一为 `visible = !hiddenIds.contains(id)`；加载时 `normalize()` 把 `visibleByDefault=false` 的终端补进 `hiddenIds`（一次定型） | 旧 removed/added → 映射一次 |
| D3 | 终端修改**单一入口** `TerminalOps::apply(ITerminalStore&, TerminalOp)`（FrameToolRegistry，仅 Qt Core），宿主实现 `NodeTerminalStore`；改完发 `terminalsChanged(nodeId)` | 面板/右键/终端页同一路径 |
| D4 | `RecordStore` 为**进程内会话单例**，**只在 GUI 线程写**；执行线程产出的记录快照进 `TaskItem::m_pendingRecords`（加锁），由 `onHighlightTick`（30ms）drain 后调 `nodeRan` → 无需重锁 | TaskItem / VisonFrame |
| D5 | `VtkCloudView::displayPrefs()` 静态保留签名但转发 `UiPrefs::current().cloudDefaults()`（会话级，随工程替换），编译面改动最小 | 复用现有调用点 |
| D6 | `FRangeImage` **本轮只落头文件 + `PinType::RangeImage` 枚举 + 纯逻辑单测**（Batch F），工具/显示接入后置；算法程序集不新增任何 Qt/VTK 依赖 | 契约 v8→v9，一次全量重编 |

## 1. 阶段 1：终端模型

### 1.1 数据结构（`FarmeToolBase/FrameToolBase.h`）
```cpp
struct FTerminal {
  std::string id;            // 稳定键：工具终端==name；ToolBlock 用户终端==GUID（见 D1）
  std::string name, label, description;  // name=标识名(连线/记录 key，不可改)；label=显示名(可改)
  PinType type; bool isInput, optional, visibleByDefault;
  std::string owner;         // "tool" | "block"
};
```
`FarmeToolBase` 不新增虚函数（终端仍由 `GetTerminals()` 现算）。`PortInfo`（ToolEditorHost.h）补 `id/description/visible/owner`（原地扩展，旧字段保留）。

### 1.2 PortConfig v2 + 迁移（`VisionFrame/Graph/PortConfig.{h,cpp}`）
```cpp
struct ExtraTerminal { QString id, name, label, description; int type{3}; bool isInput{true};
                       QString bindNodeId, bindPin; };  // 仅 ToolBlock 用户终端；binding 指向子图终端
struct PortConfig { QStringList hiddenIds; QVector<ExtraTerminal> extraTerminals; QHash<QString,QString> labels; };
void normalizePortConfig(GraphNodeData&);                       // 补 hiddenIds、回填/生成 id（幂等）
void migratePortConfigV1(const QJsonObject& pc, GraphNodeData&); // removed/added/extra/labels → v2
```
JSON 键：`portConfig{ hiddenIds[], extraTerminals[{id,name,label,description,type,isInput}], labels{id:label}, v:2 }`。
旧读取规则：`hiddenIds = removed ∪ {t | !t.visibleByDefault && !added.contains(t.name)}`；`extra` 原样搬运（生成 GUID）；`labels` 按 name→id 重键。**写盘一律 v2**。

### 1.3 TerminalOps（新：`FrameToolRegistry/TerminalOps.h/.cpp`，仅 Qt5::Core）
```cpp
struct TerminalRecord { std::string id,name,label,description; int type; bool isInput,optional,visible; std::string owner; };
enum class TerminalOpKind { Show, Hide, Rename, Add, Remove, SetType, SetValue, Reset };
struct TerminalOp { TerminalOpKind kind; std::string id, name, text; int type{0}; bool isInput{true}; };

class FRAMETOOLREGISTRY_API ITerminalStore {           // 宿主实现
 public:
  virtual std::vector<TerminalRecord> terminals() const = 0;
  virtual bool supportsUserTerminals() const = 0;      // 仅 ToolBlock 为真
  virtual bool applyRaw(const TerminalOp&, TerminalRecord*, std::string* why) = 0;
  virtual std::string nodeId() const = 0; };
class FRAMETOOLREGISTRY_API TerminalOps {
 public:
  static bool apply(ITerminalStore&, const TerminalOp&, std::string* why = nullptr); // 校验+委托+日志
  static bool validIdentifier(const std::string&);     // 合法标识符、同容器唯一（ToolBlock）
};
```
校验规则：`Add/SetType` 先看 `supportsUserTerminals()`（普通工具直接 `why="终端只读"`）；重名/非法标识符拒绝；`Remove` 只对 ToolBlock 用户终端；`Hide/Show/Rename` 对所有终端可用。

### 1.4 通知链路（三入口一致）
```
TerminalPicker / 终端页 / 节点右键
   → IToolEditorHost::{setTerminalVisible|renameTerminal|addTerminal|removeTerminal|setTerminalType|setTerminalValue}
   → NodeTerminalStore（VisionFrame/Graph/NodeTerminals.*，包装 GraphNodeData+TaskGraph）
   → TerminalOps::apply → 改 PortConfig / 用户终端集合 → 回调 terminalsChanged(nodeId)
   → VisionFrame::onTerminalsChanged(nodeId):
        m_running ? 状态栏提示"停止后重建连线"
                  : (NodeTerminals::rebuild → TaskGraph::dropDanglingEdges 清失效连线
                     → m_editorScene->refreshNodePins(nodeId) → m_multiDisplay->refreshCombos()
                     → RecordStore 关联列表刷新)
```
`IToolEditorHost` 新增（带默认实现，旧面板不破）：`terminals()`（含 id/visible）、`setTerminalsChangedCallback(std::function<void(const std::string&)>)`、`addTerminal/removeTerminal/renameTerminal/setTerminalVisible/setTerminalType/setTerminalValue`、`supportsUserTerminals()`、`recordValue(id)`（终端页值列，读 RecordStore）。`IFrameToolEditor::takePortsChanged()` **语义不变**（终端集合变过），`PointCloudToolWidget` 已实现 → 保留；`EditorToolHost` 现有 `setPortRemoved/addExtraPort/renamePort` 保留为 shim，内部转发 TerminalOps。

### 1.5 节点终端合成规则（`VisionFrame/Graph/NodeTerminals.h`）
`NodeTerminals buildNodeTerminals(const GraphNodeData&)`：普通工具 = `GetTerminals()`（只读）；ToolBlock = 自动推导（现有 `blockPorts`，key = `子图节点标题.终端名`）+ 用户定义 `extraTerminals`（`owner="block"`），重名时用户定义优先；`binding` 存 `extraTerminals[i].binding{nodeId,pin}`，执行时按 binding 取子图值。

## 2. 阶段 2：Record 体系

### 2.1 数据层（新：`FrameToolRegistry/RecordStore.h/.cpp`，仅 Qt Core，零 Qt GUI）
```cpp
enum class RecordUsage { Current, LastRun, InputRef, OutputNew, Diagnostic };
struct FRecord;  using FRecordPtr = std::shared_ptr<FRecord>;
struct FRecord { std::string key, path; PinType type{PinType::Any}; RecordUsage usage{RecordUsage::LastRun};
                 NodeData value; std::vector<FRecordPtr> children; uint64_t version{0}; bool preview{false}; };
struct RecordInput  { std::string terminalId, name; FRecordPtr src; };
struct RecordOutput { std::string name; PinType type; NodeData value; };
class FRAMETOOLREGISTRY_API RecordStore {
 public:
  static RecordStore& instance();
  // 一次运行：inputs 建 InputRef 子记录（挂上游 FRecordPtr，不深拷）；outputs 建 OutputNew；
  // byRef(pin) 且 payload 与某输入同一底层对象 → 直接复用该输入记录
  void nodeRan(const std::string& nodeId, const std::string& title,
               const std::vector<RecordInput>&, const std::vector<RecordOutput>&,
               const std::function<bool(const std::string&)>& outputByRef, bool preview);
  void commit(const std::string& nodeId);   // preview → LastRun
  void restore(const std::string& nodeId);  // 回滚到预览前快照
  FRecordPtr nodeRecord(const std::string& nodeId) const;
  FRecordPtr find(const std::string& path) const;
  std::vector<FRecordPtr> list() const;     // 显示下拉 + 终端页值列的唯一来源
  void removeNode(const std::string& nodeId); void clear();
  void addListener(IRecordListener*);       // recordUpdated(path) / storeReset()
};
```
- path = `块名.节点标题.终端名`；`nodeId` = 节点 UUID（嵌套子图内也唯一）→ 跨层不撞。
- 每节点只保留**最新一棵** LastRun 树（`version++`），不累积历史。
- `payload 同一`判定：`NodeData` 持有的底层对象指针比较（`cv::Mat::data`、`FPointCloudPtr`、`FPlane3DPtr` `get()`）；无 `any_cast` 特化的类型按 `&value` 相同兜底。

### 2.2 `FrameToolBase` 契约新增（v9）
`virtual bool outputByReference(const std::string& pin) const { return false; }`（默认新建；透传/统计类如 PassThrough 按需覆写，不破坏任何现有工具）。

### 2.3 两条写入路径（写同一个 store，D4 线程约定）
| 路径 | 位置 | nodeId 来源 | 说明 |
|---|---|---|---|
| 真跑 | `TaskItem::runGraph()` → `m_pendingRecords`（QMutex）→ `VisionFrame::onHighlightTick` drain → `RecordStore::nodeRan(preview=false)` | `GraphNodeData::id`（递归时用同 id） | 执行线程不碰 store |
| 试运行 | `EditorToolHost::runOnce()` → 直接 `nodeRan(preview=true)`；进入对话框时 `snapshot = nodeRecord(nodeId)` | `EditorToolHost::m_nodeId` | 对话框 OK → `commit`；Cancel/关闭 → `restore` |

`TaskItem` 增 `QVector<NodeRecordPatch> takePendingRecords()`；`snapshotNodeOutputs` 保留（ROI 编辑等旧调用点），但显示下拉不再用它。

### 2.4 显示/值列统一
- `ImageDisplayWidget`：下拉改遍历 `RecordStore::list()`（`record->path` + `type` 过滤 Image/PointCloud），选项 data 只存 `path`；`reloadPixmap` 从 `RecordStore::find(path)->value` 取值；增 `setRecordPath(QString)`/`recordPath()`。`m_lastFrame` 去重改为 `FRecord::version`。
- `PointCloudToolWidget::refreshRecordCombo()` 同样改读 `list()`，`updateDisplay()` 用 `FRecord::value`；与主显示**同一 FRecordPtr**（同 path 即同指针）。
- `ToolPanel::refreshTerminalPage()` / `PointCloudToolWidget::refreshTerminalPage()` 的「值」列 → `host->recordValue(id)`；两处选中项变化只改 host 侧"当前记录 path"，另一处按 `recordUpdated` 高亮同一 path。

## 3. 阶段 4：工程级 UI 布局

### 3.1 `ui` v2（`VisionFrame/VisonFrame.cpp::collectUiState/applyUiState`）
```json
{"version":2, "mainWindow":{"geometry":"<b64>","state":"<b64>"},
 "displays":{"columns":2,"active":0,"cards":[{"recordPath":"Block1.图像源.OutputImage","kind":"image|cloud",
   "camera":{"position":[x,y,z],"target":[x,y,z],"up":[0,0,1]},"view":{"zoom":1.0,"panX":0,"panY":0}}]},
 "pointCloudDefaults":{"colorMode":2,"colorLow":0,"colorHigh":1,"displayMode":0,"lodThreshold":1.2,
                       "pointSize":2,"showResult3D":true},
 "toolDialogs":{"<typeId>":{"w":980,"h":720,"x":0,"y":0}}}
```
`version` 缺省/1 → 落默认：`displays` 忽略、`pointCloudDefaults` 由旧 `pointCloud` 字段读、窗口数与列数 = 1（老工程 A1）。

### 3.2 会话级 UiPrefs（新：`VisionFrame/Display/UiPrefs.{h,cpp}`）
```cpp
class UiPrefs {  public:  static UiPrefs& current();               // 挂在 VisionFrame 会话，随工程切换整体替换
  VtkCloudView::DisplayPrefs& cloudDefaults();                    // 新画布/设置弹窗读写
  QJsonObject toolDialog(const QString& typeId) const;             // 对话框尺寸位置记忆（P1-07 复用）
  void setToolDialog(const QString& typeId, const QRect&);
  QJsonObject toJson() const;  void fromJson(const QJsonObject&); };
```
`VtkCloudView::displayPrefs()` → `return UiPrefs::current().cloudDefaults();`（D5）；`applyDisplayPrefs()` 保留但只广播刷新，不再写静态。`ProjectConfig::instance().uiState()` 仍是工程持久化容器，不进算法侧。

### 3.3 `MultiDisplayWidget` 接口（`VisionFrame/Display/MultiDisplayWidget.{h,cpp}`）
新增 `addDisplay(recordPath={}, kind={})`（取代无参版）、`removeDisplayAt(int)`、`clearDisplays()`、`setColumns(int)`、`QJsonObject serialize() const`、`void restore(const QJsonObject& displays)`（内部 clear + 逐卡创建/绑定）。
`ImageDisplayWidget` 增 `setKind/setRecordPath/recordPath()/cameraState()/restoreCamera()`（点云卡转发 `PointCloudView`→`VtkCloudView::cameraState/restoreCamera`）。构造不再固定 `addDisplay()`，由宿主恢复。

### 3.4 打开/新建/切换工程时序
```
openProjectFile(p) → StopAllTasks → applyMode(true) → setGraph(nullptr)
  → ProjectConfig::loadProject  → UiPrefs::current().fromJson(ui.pointCloudDefaults)
  → m_multiDisplay->restore(ui.displays)        // ① 先布局（重建卡片/列数/绑定/相机）
  → applyUiState(ui)                            // ② 后窗口：restoreGeometry/State + toolDialogs
newProject()：同样顺序（ui 为空 → UiPrefs 默认 + restore({}) → 1 窗 1 列）；切换块/工程先 StopAllTasks，保存前 setUiState(collectUiState()) 逻辑不变。
```

## 4. 阶段 5：3D 工具对齐 VisionPro（P0-11 收口）

参数/页签/结果项已按 v8 完成；本轮补「记录键 + 图形键 + 多实例 + 面板骨架统一」。语义边界：**算法内核保留现有 PCL/OpenCV 实现；参数 id、结果属性名、记录键、图形键一律 VP 口径，不做旧键兼容读取**（PRD 已确认）。

| 工具（现有类） | 参数 id（已 VP 口径，本轮只查漏） | 结果 key（VP 属性名） | 记录键 / 图形键 |
|---|---|---|---|
| `PointCloudPlaneFitTool` → PlaneEstimator | `fitMethod/zLookupMethod/robustFitTechnique/planeDirection/residualsRMSThreshold/regionMode/inputImageMask/samplePoints[]` | `Plane`、`ResidualsRMS`、`NumberOfPointsUsedInEstimation` | `LastRun.InputImage`、`LastRun.Plane`、`LastRun.CombinedGraphics`；图形 `0=采样点 1=区域 2=结果平面` |
| `PointCloudHeightTool` → HeightCalculator | `basePlane/planeSide/heightRange*(Enabled/Low/High/Mode)/lowTailFrac/highTailFrac/stdDevMult/includeHistogramInResult` | `Minimum/Maximum/Mean/Median/LowTail/HighTail/MeanPlusStdDevMult/StdDevMult/Histogram/PixelCounts` | `LastRun.BasePlane`、`LastRun.Result`、`LastRun.CombinedGraphics`（高度着色） |
| `PointCloudVolumeTool` → VolumeCalculator | `basePlane/planeSide/minimumHeightThreshold` | `Volume`、`PixelCounts`（仅此三项，去基准面积/网格分辨率） | `LastRun.BasePlane`、`LastRun.UsedPixels`、`LastRun.Result` |
| `PointCloudSectionTool` → CrossSection | `profileRegion(RectangleAffine,centerX/Y,sideXLength,sideYLength,rotation)/profileDefaultSpaceName/useInputProfile/operators[i].*` | `OutputProfile` + 每算子 `<名>/<名>.Y/<名>.Status` | `LastRun.OutputProfile`、`LastRun.CombinedGraphics`（Features/Measurements 两类图形） |
| `PointCloudRegistrationTool` → 3D PatMax | `trainVisionDataPath/granularity/numberToFind/acceptThreshold/clutterMultiplier/timeoutMs/locationConstraintMode/runMode/scoreMode/zoneAngleFirst~Third(Low/High/Overlap)/xyzOverlap/startPose*` | `ID/Score/Coverage/Clutter/PoseX/Y/Z/Rx/Ry/Rz/Accepted` | `Current.TrainImage/TrainRegion`、`LastRun.InputImage`、`LastRun.CombinedGraphics`；图形 `0=训练框 1=搜索框 2~4=位姿轴+标签 5=边界框` |

- **多实例（N>1）**：`execute()` 外层循环 —— 取最佳位姿 → 按模板包围球半径×1.2 剔除已匹配区 → 复用 FPFH 缓存重跑粗/精配准 → 直到 N/`score<acceptThreshold`/`timeoutMs`；结果按位姿差去重，上限 8。**N==1 时输出键不变（示例 09 不回归）**；N>1 追加 `Count`(Int) 与 `Result{i}.ID/Score/Coverage/Clutter/PoseX..Rz`（i=1..N），`ID/Score/...` 仍为最佳实例。
- **保留/合并/废弃**：21 个 3D 工具**一个不删**（旧工程可打开）。`PointCloudPlaneSegmentTool` 定位改为「平面分割/取内点」辅助工具（面板/记录键统一，标注 Legacy 用途）；`CloudToHeightTool` 定位为「点云→高度图」派生工具（不再承担 HeightCalculator 语义）；`DepthToCloudTool` 待 P1 后改复用 `FRangeImage`。其余扩展工具（Source/Save/Voxel/PassThrough/Outlier/Cluster/ShapeFit/LineFit/Compare/Distance/Angle/LineCaliper/Merge/Transform）只统一骨架：设置/图形/结果/终端 四页签 + `LastRun.*` 记录键 + 记录下拉来自 RecordStore。
- **面板骨架（`PointCloudToolWidget`）**：内嵌显示已为 `VtkCloudView`；新增「显示结果」开关 + 记录下拉（`RecordStore::list()`），结果页表格与 3D 视窗同源（同 `FRecordPtr`）；图形页勾选开关写 `showResult3D` 到当前 card 的 `cloud.showResult3D`。

## 5. 数据结构与算法边界（P1 结论）
**结论：`FRangeImage` / `PinType::RangeImage` / `FCoordinateSpaceTree` 本轮只做「头文件 + 枚举 + 单测」，不做工具/显示接入**（工期风险，且需一次全量重编，放在最后一批最安全）。

- `FarmeToolBase/RangeImage.h`（零 Qt/VTK/PCL/OpenCV）：`FRangeImage{ width,height, std::vector<float> depth(米,NaN无效), double xScale,yScale,zScale,zOffset; int invalidRaw; enum CoordModel{ScaleOffset,Pinhole}; double cx,cy,fx,fy; bool hasPose; double R[9],t[3]; std::string coordinateSpace; uint64 timestamp; uint64 frameId; int64 encoder; }` + `FRangeImagePtr` + `bool toPointCloud(FPointCloudPtr* out, std::string* why) const;`（未标定→false + 原因）与 `void fromPointCloud(const FPointCloud&, const Options&)`。v1.1 字段按 `doc/range-image-format.md` §2 对齐。
- `FrameToolBase.h`：`PinType` 末尾追加 `RangeImage`（既有取值不变，契约 v9）。`FCoordinateSpaceTree` 暂不建文件（`coordinateSpace` 先为字符串名，默认 `Sensor3D`），语义在 `RangeImage.h` 注释预留 `spaceTree()` 挂点。
- **红线**：`FrameImageTools` / `FramePointTools` / `FrameToolRegistry` / `FarmeToolBase` 均不链接 Qt Gui/Widgets 与 VTK；`RecordStore`/`TerminalOps` 只链接 `Qt5::Core`（与现 FrameToolRegistry 一致）。新增头必须加进公共导出（`Include/include`）与各程序集 `target_include_directories` + `add_library` 源列表。

## 6. 任务分解（6 批，每批可独立构建/冒烟）

| 批次 | 目标 | 文件（新增 N / 改 E） | 依赖 | 验收 |
|---|---|---|---|---|
| **A** 终端数据层 | FTerminal 扩展 + PortConfig v2 + 迁移 + NodeTerminals 合成 + TerminalOps/ITerminalStore + 序列化 v2（**无可见行为变化**） | N: `FrameToolRegistry/TerminalOps.{h,cpp}`、`VisionFrame/Graph/NodeTerminals.{h,cpp}`；E: `FarmeToolBase/FrameToolBase.h`、`VisionFrame/Graph/{PortConfig,ToolBlock,TaskGraph}.{h,cpp}`、`FrameToolRegistry/CMakeLists.txt`、`VisionFrame/CMakeLists.txt` | — | 构建 0 error；旧 `.vfproj` 打开后 `hiddenIds/labels` 一致，保存写 v2 |
| **B** 终端入口统一 | IToolEditorHost 新终端接口 + NodeTerminalStore + VisonFrame 回调 + TerminalPicker 统一（类型分组/新建模式）+ ToolPanel/PointCloudToolWidget 终端页 VP 列 + ToolBlock 用户输入输出与 binding + 右键菜单 | E: `FrameToolRegistry/ToolEditorHost.h`、`VisionFrame/NodeEditor/EditorToolHost.{h,cpp}`、`VisionFrame/VisonFrame.cpp`、`FrameImageToolsUI/{TerminalPicker.*,ToolPanel.*}`、`FramePointToolsUI/PointCloudToolWidget.{h,cpp}`、`VisionFrame/Graph/ToolBlock.cpp`、`VisionFrame/NodeEditor/NodeEditorScene.cpp` | A | A2/A3/A4：三处弹同一终端树；改一处端口/终端页/下拉即时一致；运行中提示；往返一致 |
| **C** Record 数据层与执行路径 | FRecord/RecordStore + `outputByReference` + TaskItem pending drain + EditorToolHost preview/commit/restore + 直通测试工具 | N: `FrameToolRegistry/RecordStore.{h,cpp}`；E: `FarmeToolBase/FrameToolBase.h`、`VisionFrame/TaskItem.{h,cpp}`、`VisionFrame/NodeEditor/EditorToolHost.{h,cpp}`、`VisionFrame/VisonFrame.cpp`（highlight drain）、`FrameToolRegistry/CMakeLists.txt`、`FramePointTools/PluginExport.cpp`(测试工具) | A | A5/A6：headless 09 位姿不回归；透传工具输出==上游输入指针；每节点只留最新 LastRun |
| **D** Record 显示接入 | ImageDisplayWidget / PointCloudToolWidget 下拉改读 `list()`、值列读记录、两处同步高亮、取消回滚主显示 | E: `VisionFrame/Display/ImageDisplayWidget.{h,cpp}`、`VisionFrame/Display/MultiDisplayWidget.cpp`、`FramePointToolsUI/PointCloudToolWidget.cpp`、`FrameImageToolsUI/ToolPanel.cpp`、`VisionFrame/VisonFrame.cpp` | C | 面板执行后主显示可见同一记录；取消后主显示回到进入前；05/06/07/09 headless 输出不变 |
| **E** 工程级布局 | UiPrefs 会话化 + DisplayPrefs 静态转发 + MultiDisplay serialize/restore/clear + ui v2 collect/apply + 打开/新建/切换时序 + 老工程回落 | N: `VisionFrame/Display/UiPrefs.{h,cpp}`；E: `FrameImageView/VtkCloudView.{h,cpp}`、`VisionFrame/Display/{MultiDisplayWidget,ImageDisplayWidget}.{h,cpp}`、`VisionFrame/VisonFrame.cpp`、`VisionFrame/ProjectConfig.cpp`、`VisionFrame/CMakeLists.txt` | D（可并行 C） | A7/A8：A/B 两工程窗口数/列数/绑定/相机/偏好互不干扰、重启保持；无静态偏好残留 |
| **F** 3D 对齐收口 + 深度图接口预留 | 5 主工具记录键/图形键/多实例 + 21 工具面板骨架统一 + `FRangeImage.h` + `PinType::RangeImage` + 契约 v9/文档 bump | N: `FarmeToolBase/RangeImage.h`、`FramePointToolsUI/TerminalPageUtil.h`(可选)；E: `FramePointTools/{PointCloudRegistrationTool,PointCloudPlaneFitTool,PointCloudHeightTool,PointCloudVolumeTool,PointCloudSectionTool}.{h,cpp}`、`FramePointToolsUI/PointCloudToolWidget.{h,cpp}`、`FarmeToolBase/FrameToolBase.h`、`doc/plugin-contract.md`、`Include/include` 导出列表 | B,C,D | A9/A10/A11/A12：示例 09 位姿不回归；`NumberToFind>1` 得 N 个唯一 ID；21 面板无自绘画布 |

**总批次 6**：顺序 A→B→C→D→E→F（E 可与 D 并行；工期约 12~17 人日：A/B 3~4d、C/D 4~6d、E 2~3d、F 3~4d）。每批验收命令（全量，约 2 分钟）：
```
env -u https_proxy -u http_proxy -u HTTPS_PROXY -u HTTP_PROXY "D:/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe" --build --preset Release
App/VisionFrame.exe --headless "App/Examples/03_3D点云检测/07_平面高度体积量测.vfproj"   # 平面 rms≈0.00010 / 体积≈0.000196
App/VisionFrame.exe --headless "App/Examples/03_3D点云检测/09_3D模板匹配与比对.vfproj"  # Rz≈20.0°±0.6°（真值 20°，见 App/Examples/README.md），score=1.0，maxdev=0.0042
```
（09 需运行到输出 `out/09_pose.png` 后手动结束进程；每批另做一次依赖检查：`dumpbin /dependents` 确认 FrameImageTools/FramePointTools 无 Qt5Gui/Qt5Widgets/vtk*。）
## 7. 共享约定（易踩坑）

- JSON 读写统一 `FarmeToolBase/FJson.h`（零 Qt）；**不要 `QJsonObject` 进算法程序集**。注意 `asArray()` 临时对象悬空历史坑（v8 已修，勿回退成 `const auto&`）。路径统一 `vfpath::toAbsolute/toRelative`（`FrameToolRegistry/AppPath.h`）：工程内存相对路径，工具收绝对路径。
- 新公共头必须同步：① 加入该程序集 `add_library` 源列表；② `include_directories` 可见；③ 被 UI/插件用的还要进 `${VF_INCLUDE_DIR}`（`Include/include`）导出，否则插件侧找不到。
- 导出宏：`FARMETOOLBASE_API` / `FRAMETOOLREGISTRY_API`；FrameToolRegistry 新类一律加 `FRAMETOOLREGISTRY_API`（否则插件链接失败）。
- 解耦红线：算法程序集（FrameImageTools/FramePointTools）不链接 Qt Gui/Widgets/VTK；UI 程序集只 include 工具头不链接算法 DLL；`TerminalPicker` 这类共用控件跨目录复用时**复用源码**（同 FramePointToolsUI CMake 现有做法），不做跨 DLL 链接。
- 终端/记录改动只在 GUI 线程做图结构变更，运行中只提示不重建（沿用 `m_running`）；枚举只追加末尾（PinType），契约 `VF_PLUGIN_API_VERSION` 8→9 一次 bump + 全量重编。

## 8. 风险与对策

| 风险 | 对策 |
|---|---|
| A/B 批改 `PortConfig`/`FTerminal` 引发旧工程终端错乱 | `normalizePortConfig` 幂等 + 加载后一次性归一化；每批用示例 01/04/11（含 ToolBlock/脚本）回归打开+保存往返 |
| RecordStore 并发/内存（执行线程写 + 大图常驻） | D4 约定只在 GUI 线程写；每节点只留最新树，`RecordStore::clear()` 随工程切换；`version` 去重避免 33ms 重复转换 |
| 试运行 preview 把主显示刷乱 | 进入对话框存 `FRecordPtr` 快照（共享指针，拷贝廉价），Cancel/关闭一律 `restore`；只对当前节点 path 生效 |
| 布局恢复把用户已有显示窗口改丢 | `restore()` 先 `clearDisplays()` 再建；ui 缺字段一律落默认并保留至少 1 窗；`applyUiState` 拆成"先布局后窗口"两段 |
| P0-11 体量大、易长期不可编译 | 按工具逐个提交（每工具独立可编译）；多实例默认 `NumberToFind=1` 路径不变，N>1 只增新键，示例 09 作不回归护栏；如工期紧，F 批可先只交"记录键+图形键"，多实例与 `FRangeImage` 推到下一轮（接口已留） |

> 附图：`doc/arch-update-classes.mermaid`（类图）、`doc/arch-update-sequences.mermaid`（终端变更/试运行记录/工程打开三条时序）。
