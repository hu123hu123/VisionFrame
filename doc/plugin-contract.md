# VisionFrame 工具插件契约文档

> 版本：`VF_PLUGIN_API_VERSION = 10`
> 本文档描述宿主（VisionFrame）与插件程序集之间的全部接口约定。
> 实现新工具或新插件时，必须遵守本文档中的每一项契约。
>
> **v10 变更**（P1-03：3D 工具改用深度图输入 + 终端/记录键对齐 VisionPro；类型表与 `FTerminal` 字段未变）：
> 1. **5 主工具改为「双输入」**：`PointCloudPlaneFitTool` / `PointCloudHeightTool` / `PointCloudVolumeTool` /
>    `PointCloudSectionTool` / `PointCloudRegistrationTool` 的 `Input`(PointCloud) 改名 `InputImage`
>    （`RangeImage`，必填），并各自新增可选输入 `ColorImage`(Image，`optional=true, visibleByDefault=false`)。
>    `RangeImage` 由此从「仅数据结构」升级为 **5 主工具的实际输入**（格式见 `doc/range-image-format.md`）。
>    5 主工具另有可选输入 `InputCloud`(PointCloud，`optional=true, visibleByDefault=true`)，声明顺序固定
>    `InputImage` → `InputCloud` → `ColorImage`；两路**互斥取值**：只能连一路，**同时连接按配置错误报 `ToolError`**
>    （文案 `InputImage 与 InputCloud 同时连接，请只连接一路`，见 §4.2.1）。
>    点云可直连 `InputCloud`（无栅格损失），需要深度图时由 `PointCloudToRangeTool` / `DepthImageSourceTool` 显式产生。
>    本批示例：07/08/09 点云直连 `InputCloud`，14 两支路走 `InputImage`。
>    **不做旧工程兼容**：不写旧名→新名映射，旧 `.vfproj` 的 `Input` 边会在加载时被当成失效连线清掉，示例工程已重新生成。
> 2. **终端改名**（仅上述 5 工具，其余不动）：`PointCloudSectionTool` 的 `Profile` → `OutputProfile`；
>    `PointCloudHeightTool` / `PointCloudVolumeTool` 的 `NumUsedPixels` → `UsedPixels`。
>    `Output` / `CuttingPlane` / 截面算子终端 / `NormalX..Rotation` / `Score..Accepted` / `Result{i}.*` **一律不变**。
> 3. **记录键新增**（均默认隐藏）：高度/体积追加 `Result`(String，JSON)，3D PatMax 追加
>    `TrainImage`(PointCloud) 与 `TrainRegion`(String)，见 §5.2。
> 4. **新增两个工具**：`PointCloudToRangeTool`（「点云转深度图」，点云 → `FRangeImage`：ScaleOffset 栅格、
>    同像素取 MinZ、尺度全显式不隐式推断）与 `DepthImageSourceTool`（「深度图读取」，16U/32F 单通道 PNG →
>    `FRangeImage`，参数全显式；`colorPath` 非空时才额外声明 `ColorImage` 输出）。
> 5. **工程路径键**：`depthPath` / `colorPath` 加入 §10 的相对路径键表。
> 6. 类型表与 `FTerminal` 字段未变（无 ABI 变更），但终端集合与记录键语义已变，且宿主按版本号校验，
>    **v9 头文件编出的插件必须重新编译**后加载。
>
> **v9 变更**（一次 bump，四项）：
> 1. `PinType` 末尾新增 `RangeImage`（终端载荷 `FRangeImagePtr = std::shared_ptr<const FRangeImage>`，
>    深度图定义见 `FarmeToolBase/RangeImage.h`，随 `Include/include` 发布，零 Qt/VTK/PCL/OpenCV 依赖，
>    对应 VisionPro `CogImage16Range`）；旧类型整数值不变，v8 插件需重编译。
> 2. **记录契约**：`FrameToolBase` 新增 `virtual bool outputByReference(const std::string& pin) const`
>    （默认 `false` = 输出新建记录；透传/统计类工具返回 `true` 且输出载荷与某输入是同一底层对象时，
>    `RecordStore` 复用该输入记录）。**不覆写不破坏任何现有工具**。
> 3. **终端模型 v2**：`FTerminal` 在原字段之后追加 `id`(稳定键) / `label`(显示名) / `description` / `owner`
>    （`"tool"`=工具声明，`"block"`=ToolBlock 用户终端）。工具声明的终端 `id == name`；
>    连线/记录 path 仍按 `name` 引用，因此「改显示名只改 `label`」不断链。
>    终端变更统一入口 `TerminalOps`（`FrameToolRegistry/TerminalOps.h`），宿主经
>    `IToolEditorHost::{addTerminal,removeTerminal,renameTerminal,setTerminalVisible,setTerminalType,setTerminalValue}`
>    改完回调 `terminalsChanged(nodeId)`。普通工具终端**只读**，只有 ToolBlock  `supportsUserTerminals()==true`。
> 4. **工程 UI 状态 v2**：`.vfproj` 的 `ui` 节点升版为
>    `{version:2, mainWindow, displays{columns,active,cards[]}, pointCloudDefaults, toolDialogs}`；
>    显示偏好不再进程级静态共享，改为会话级 `UiPrefs`（随工程切换整体替换）。缺 `version`/`version:1` 的老工程
>    一律落默认（1 窗 1 列、`displays` 忽略、`pointCloudDefaults` 由旧 `pointCloud` 读）。
>
> **注意**：`FTerminal` 布局与终端模型 v2 在批次 A 就已改变 ABI，只是版本号到本次才 bump；
> 凡按 v8（含批次 A~E 期间）编出的插件一律需重编译，宿主会按版本不符拒绝加载。
>
> **v8 变更**：`PinType` 末尾新增 `Plane`（终端载荷 `FPlane3DPtr = std::shared_ptr<const FPlane3D>`，
> 平面定义见 `FarmeToolBase/Plane3D.h`，随 `Include/include` 发布）；旧类型整数值不变，v7 插件需重编译。
> 新增终端用于 3D 平面类工具输出（平面拟合 `Plane`、截面 `CuttingPlane`）与基准面输入
> （高度/体积的 `BasePlane`）。图形契约支持同一工具多个可编辑 3D 图形/多个只读结果图形
> （如 3D 模板匹配的模板框 + 搜索区域框、位姿标签 + 结果边界框）。
>
> **v7 变更**：`FrameToolBase` 增加 2D/3D 图形契约（`getXxxGraphicCount / getXxxGraphicBase /
> setXxxGraphicBase / getXxxResultGraphicCount / getXxxResultGraphicBase`，见 8.4 节）；
> 旧 `getRoiRect/setRoiRect` 保留兼容。
>
> **v6 变更**：`PinType` 末尾新增 `PointCloud`（终端载荷 `FPointCloudPtr`，定义见
> `FarmeToolBase/PointCloud.h`，随 `Include/include` 发布）；旧类型整数值不变，v5 插件需重编译。
>
> **v5 变更（破坏性）**：统一术语——`FPort` → `FTerminal`，`GetPorts()` → `GetTerminals()`，
> 项目里不再有"端口/引脚"叫法。任何按 v4 头文件编译的工具/界面 DLL 都必须重新编译，
> 宿主会因版本不匹配拒绝加载并报错。
>
> **v4 变更**：`IFrameToolEditor` 增加 `setHost()`，界面程序集可经 `IToolEditorHost`
> 取上游节点的实时输入、用当前参数执行一次（VisionMaster 式「执行」按钮）。
> 同时宿主入口改为「参数面板优先，主视图 ROI 编辑兜底」。v3 编辑器仍能加载（`setHost` 有默认空实现）。
>
> **v3 变更**：UI 与工具拆成**两个程序集**——
> 工具程序集（如 `FrameImageTools.dll`）只含算法与参数，仅依赖 Qt Core，可在无界面场景单独部署；
> 界面程序集（如 `FrameImageToolsUI.dll`）含控件，按 `typeId` 把参数编辑器注册进 `ToolEditorFactory`。
> `FrameToolBase` 因此不再有 `createEditor()` 虚函数。旧插件必须重编译。

---

## 1. 总体架构

```
┌─────────────────────────────────────────────────────┐
│  宿主 VisionFrame（GUI / --headless）                │
│  ToolPluginManager: 扫描 <exe>/Bin/plugins/ 并加载    │
│  GUI 取界面只经 ToolEditorFactory + IFrameToolEditor  │
└───────┬──────────────────────────────┬──────────────┘
        │ vfRegisterTools              │ vfRegisterEditors
        ▼                              ▼
┌───────────────────────────┐  ┌──────────────────────────────┐
│ ToolFactory（单例）        │  │ ToolEditorFactory（单例）     │
│ 都在 FrameToolRegistry.dll │  │ typeId → 参数编辑器工厂       │
└───────┬───────────────────┘  └──────────────┬───────────────┘
        │ FrameToolBase 契约                  │ IFrameToolEditor 契约
        ▼                                     ▼
┌───────────────────────────┐  ┌──────────────────────────────┐
│ 工具程序集                 │  │ 界面程序集                    │
│ FrameImageTools.dll       │  │ FrameImageToolsUI.dll        │
│ 算法 + 参数，只依赖 Qt Core │  │ 控件，Qt Widgets             │
│ 不含任何 UI 代码            │  │ 只 include 工具头，不链接工具  │
└───────────────────────────┘  └──────────────────────────────┘
```

涉及的关键头文件：

| 头文件 | 契约内容 |
|---|---|
| `FrameToolRegistry/FrameToolPlugin.h` | 插件 C ABI 契约（两类程序集、版本号、自注册宏） |
| `FrameToolRegistry/ToolFactory.h` | 工具注册项 `ToolEntry`、`makeToolEntry<T>`、注册表接口 |
| `FrameToolRegistry/ToolEditorFactory.h` | 界面注册表 `ToolEditorFactory` 与 UI 抽象契约 `IFrameToolEditor` |
| `FarmeToolBase/FrameToolBase.h` | 工具基类虚接口、终端、执行结果（**无 UI 概念**） |
| `VisionFrame/NodeEditor/ToolPluginManager.h` | 宿主侧加载规则（含 headless 跳过界面程序集） |

依赖方向是单向的：**宿主 → 契约 → 工具/界面**。工具程序集不依赖任何 UI 类型；
界面程序集只依赖工具**头文件**（不链接工具 DLL）；宿主两侧都不认识具体类型，也不做 `static_cast`。

---

## 2. 插件 C ABI 契约（必须遵守）

插件分**两类程序集**，都以 `vfPluginApiVersion()` 报版本，再由各自的注册导出函数提交内容：

```cpp
// 两类共有：返回本程序集编译时所用的契约版本号
extern "C" int vfPluginApiVersion();               // -> VF_PLUGIN_API_VERSION

// 工具程序集：把本程序集全部工具注册进 ToolFactory
extern "C" void vfRegisterTools(ToolFactory* factory);

// 界面程序集：把本程序集全部参数编辑器按 typeId 注册进 ToolEditorFactory
extern "C" void vfRegisterEditors(ToolEditorFactory* factory);
```

宿主按符号探测类型：有 `vfRegisterTools` 即工具程序集，有 `vfRegisterEditors` 即界面程序集
（一个 DLL 同时导出两者也合法，宿主会都调用）。

规则：

1. **版本校验**：宿主加载程序集时先调用 `vfPluginApiVersion()`，返回值不等于宿主的 `VF_PLUGIN_API_VERSION` 时拒绝注册并记日志。
2. **生成方式**：导出函数由宏生成（内部使用 `VF_PLUGIN_EXPORT`，跨平台）：
   - `VF_PLUGIN_EXPORT_MAIN()` → 工具程序集（`vfPluginApiVersion` + `vfRegisterTools`）
   - `VF_UI_PLUGIN_EXPORT_MAIN()` → 界面程序集（`vfPluginApiVersion` + `vfRegisterEditors`）
   - Windows：`extern "C" __declspec(dllexport)`；Linux/macOS：`extern "C" __attribute__((visibility("default")))`
3. **健壮性**：宏内已判空注册表指针；手写时同样必须判空。
4. **失败隔离**：单个程序集加载失败（缺失导出、版本不符、崩溃）只记日志，不影响宿主和其它程序集。
5. **无界面场景**：`--headless` 下宿主不注册界面程序集（`ToolPluginManager::loadAll(false)`），
   因此工具程序集可脱离 Qt Widgets 单独部署。

两类程序集的导出文件都只有一行：

```cpp
// FrameImageTools/PluginExport.cpp
#include "FrameToolPlugin.h"
VF_PLUGIN_EXPORT_MAIN()

// FrameImageToolsUI/EditorExport.cpp
#include "FrameToolPlugin.h"
VF_UI_PLUGIN_EXPORT_MAIN()
```

---

## 3. 工具注册契约（ToolEntry）

每个工具通过 `ToolFactory::registerTool(const ToolEntry&)` 注册，字段定义（`ToolFactory.h`）：

| 字段 | 类型 | 要求 |
|---|---|---|
| `typeId` | `QString` | **全局唯一**、稳定的类型标识（如 `"ImageSaveTool"`）。已保存工程（.vfproj）按它反序列化节点，**一旦发布不可更改** |
| `displayName` | `QString` | UI 显示名（中文，如 `"图像保存"`），由宏用 `QString::fromUtf8` 构造 |
| `category` | `QString` | 工具箱分类名（如 `"图像处理"` / `"图像采集"`）。内置工具统一为 `图像采集` / `图像处理` / `定位` / `测量` |
| `icon` | `QString` | 图标名（如 `"blur"`）：宿主先查内置资源 `:/vf/icons/<name>.svg`，再当作文件路径。可空 |
| `create` | `std::function<FrameToolBase*()>` | 工具工厂函数，每次调用返回新实例；由 `makeToolEntry<T>` 模板自动推导 |

注册项不包含任何 UI 字段：参数界面由**界面程序集**按 `typeId` 注册进 `ToolEditorFactory`（见第 7 节），
因此工具程序集不出现 Qt 控件类型，也不需要链接 Qt Widgets。

### 3.1 自注册（推荐，等价于类型反射）

每个工具在自己的 `.cpp` 末尾写一行，编译期完成登记、静态初始化期进插件自注册表，
`vfRegisterTools` 统一交给宿主：

```cpp
// ImageBlurTool.cpp 末尾
VF_REGISTER_TOOL_ICON(ImageBlurTool, "ImageBlurTool", "图像滤波", "图像处理", "filter");
// 无图标时用四参数版本（等价于 icon=nullptr）
// VF_REGISTER_TOOL(ImageBlurTool, "ImageBlurTool", "图像滤波", "图像处理");
```

```cpp
#define VF_REGISTER_TOOL_ICON(ToolClass, typeId, displayName, category, icon) \
    static const bool vf_reg_##ToolClass =                                   \
        ::vfplugin::addTool<ToolClass>(typeId, displayName, category, icon)
```

规则：

1. 自注册表 `vfplugin::toolEntries()` 是 header-inline 的函数局部静态，**按 DLL 隔离**——各插件互不干扰。
2. 同一工具类在同一插件内只能注册一次（宏会生成重复符号/重复项）。
3. 注册项顺序 = 链接顺序，工具箱按 `category` 分组显示，顺序不影响功能。

注册表接口（宿主与插件共用 `FrameToolRegistry` 动态库，保证单例唯一）：

```cpp
void registerTool(const ToolEntry& e);          // 注册
FrameToolBase* create(const QString& typeId) const;  // 按类型创建实例
const ToolEntry* find(const QString& typeId) const;
const QVector<ToolEntry>& tools() const;         // 全部已注册工具
QVector<QString> categories() const;             // 去重后的分类列表

// 头文件中的自由函数模板：由工具类推导注册项
template <typename T>
ToolEntry makeToolEntry(const char* typeId, const char* displayName, const char* category);
```

### 3.2 界面注册（界面程序集，等价于类型反射）

参数界面不在工具程序集里，而是由界面程序集按 `typeId` 注册编辑器工厂：

```cpp
// FrameImageToolsUI/ImageBlurToolWidget.cpp 末尾
VF_REGISTER_TOOL_EDITOR("ImageBlurTool", ImageBlurTool, ImageBlurToolWidget);
```

```cpp
#define VF_REGISTER_TOOL_EDITOR(typeId, ToolClass, WidgetClass) \
    static const bool vf_reg_editor_##ToolClass =               \
        ::vfplugin::addToolEditor<ToolClass, WidgetClass>(typeId)
```

规则：

1. `typeId` 必须与工具程序集中 `VF_REGISTER_TOOL` 的 `typeId` 完全一致——它是两侧唯一的连接键。
2. `WidgetClass` 的构造函数必须接受 `ToolClass*`（第一个参数），宏内部完成 `static_cast`，
   这是全链路中唯一的一处类型转换，且被封装在界面程序集内部。
3. 同一个 `typeId` 重复注册会覆盖前一项（`ToolEditorFactory::registerEditor` 用 `insert`）。
4. 无界面的工具（如灰度、截取）不要在界面程序集里注册任何条目，宿主会提示"该工具无参数界面"。
5. 界面程序集只 include 工具头、**不链接**工具 DLL：为此工具的参数字段访问器应写成头文件内联
   （如 `ImageBlurTool::kernelSize()`），否则界面程序集会因缺符号而链接失败——这是刻意设计的
   编译期检查：一旦有人把参数访问器改成 out-of-line，构建立刻报错，提醒保持两侧解耦。

---

## 4. 工具实现契约（FrameToolBase）

所有工具必须继承 `FrameToolBase`（`FarmeToolBase/FrameToolBase.h`）并实现以下纯虚函数：

| 虚函数 | 契约 |
|---|---|
| `std::string ToolName()` | 返回工具名（诊断/日志用） |
| `ToolResult execute()` | 无参执行（历史队列工具使用） |
| `void LoadParam(std::string strFilePath)` | 从文件加载参数（旧接口，可为存根） |
| `void SaveParam(std::string strFilePath)` | 保存参数到文件（旧接口，可为存根） |

按需覆写的虚函数：

| 虚函数 | 默认行为 | 何时覆写 |
|---|---|---|
| `void GetTerminals(std::vector<FTerminal>&) const` | 空（无终端） | 声明蓝图式终端的工具 |
| `std::string SaveParamsToJson() const` | 空串 | 有可持久化参数的工具 |
| `void LoadParamsFromJson(const std::string&)` | 忽略 | 与上一条成对实现 |
| `ToolResult execute(const std::map<std::string,NodeData>& in, std::map<std::string,NodeData>& out)` | 回退到无参 `execute()` | 参与数据流的终端工具 |
| `void setOwnerQueueName(const std::string&)` | 空 | 需感知所属任务队列的工具（如出队工具） |
| `bool getRoiRect(FRect*) const` / `void setRoiRect(const FRect&)` | 不支持 | 在原图上框选 ROI 的工具（见第 8 节） |
| `bool outputByReference(const std::string& pin) const` | `false`（输出新建记录） | 透传/统计类工具：输出直接引用某个输入时返回 `true`（见 5.2 记录契约） |
| `std::string LastError() const` | 空串 | 失败时需要给出原因的工具；宿主任务失败日志会附带该文本（如 `PointCloudToolBase`） |

> `FrameToolBase` 里**没有**任何 UI 相关成员：没有 `createWidget`，也没有 `createEditor`。
> 工具只管算法与参数；界面统一走第 7 节的界面程序集契约。

### 4.1 执行结果 `ToolResult`

```cpp
enum ToolResult {
    ToolOk = 0,           // 正常完成
    ToolInterrupted = 1,  // 被 stop 唤醒（队列停止等），任务应退出
    ToolError = 2         // 执行异常
};
```

`execute` 中任何失败路径（输入缺失、处理失败、写盘失败）必须返回 `ToolError`，不得抛异常穿越宿主。

### 4.2 数据流执行契约

- 输入 `in`：键为**输入终端名**（`FTerminal::name`）。取值前必须用 `find` 判断键存在，缺失且终端非 `optional` 时返回 `ToolError`。
- 输出 `out`：键为**输出终端名**。成功路径必须为每个非 optional 输出终端写入数据。
- 声明为 `PinType::Image` 的终端，`std::any` 内承载 `cv::Mat`。
- 声明为 `PinType::PointCloud` 的终端，`std::any` 内承载 `FPointCloudPtr`（`std::shared_ptr<const FPointCloud>`，
  `xyz` 每点 3 个 float，可选 `rgb`）。算法侧（`FramePointTools`）在内部转成 PCL 点云计算，公开头不依赖 PCL。
- 声明为 `PinType::RangeImage` 的终端，`std::any` 内承载 `FRangeImagePtr`（`std::shared_ptr<const FRangeImage>`，
  见 `RangeImage.h`：`depth` 为 width×height 个 float、米、NaN=无效，含坐标模型/尺度与 `toPointCloud/fromPointCloud`）。
  v10 起 5 主工具（PlaneFit / Height / Volume / Section / Registration）的 `InputImage` 即该类型，
  是深度图进入 3D 算法链的唯一边界；同时保留 `InputCloud`(PointCloud) 直连入口，二者互斥取值（适配约定见 §4.2.1）。

#### 4.2.1 深度图 → 点云的边界适配（v10）

3D 算法核心仍按 `FPointCloudPtr` 工作；深度图只在工具边界换算一次，不各写一套：

```cpp
// FramePointTools/CloudUtil.h（内部头，不进 Include/include）
bool fetchRange(const NodeData& data, FRangeImagePtr* out);   // 终端取值，类型不符/空返回 false
bool fetchImage(const NodeData& data, cv::Mat* out);
// 5 主工具统一输入入口（两路互斥，"有键且有值"才算连了）：两键都在 → 先报同时连接；
// 仅 InputImage(RangeImage) → toPointCloud()（含 ColorImage 时校验同宽高）；
// 仅 InputCloud(PointCloud) → 直连（不投影/不栅格/不猜尺度）；两者皆无 → 也报错
bool inputCloudFromRange(const std::map<std::string, NodeData>& in,
                         FPointCloudPtr* out, std::string* err);
```

约定：

1. **换算点唯一**：5 主工具 `execute` 开头统一调 `inputCloudFromRange` 取点云；返回 `false` 时 `err` 已是
   中文原因，调用方直接 `m_lastError = err` 并返回 `ToolError`。冻结文案（日志/自测按此 grep）：
   `InputImage 与 InputCloud 同时连接，请只连接一路`（#1，两键都在时先判）/
   `输入终端 InputImage 没有深度图数据`（#2）/ `输入深度图无法换算为点云：<FRangeImage 给出的原因>`（#3）/
   `ColorImage 与深度图尺寸不一致（%d×%d ≠ %d×%d）`（#4）/ `输入深度图换算后点云为空`（#5）/
   `输入终端 InputCloud 没有点云数据`（#6）/ `缺少输入：InputImage（深度图）或 InputCloud（点云）均未连接`（#7）。
2. **不隐式猜尺度**：未标定深度图（ScaleOffset 缺 `xScale/yScale`，Pinhole 缺 `fx/fy`）在 `toPointCloud()`
   内失败，原因原样透传到工具 `m_lastError`；工具不补默认尺度、不按点云反推尺度。
3. **`ColorImage` 只做尺寸校验，且只在 `InputImage` 路径**：尺寸与深度图不符即 `ToolError`，不静默忽略；
   `InputCloud` 路径不校验也不使用 `ColorImage`（点云没有像素尺寸）。
4. **双输入解析优先级（冻结；`in` 里「有键且有值」才算连了）**：

   ```cpp
   // 两键都在       → false，文案「InputImage 与 InputCloud 同时连接，请只连接一路」（先判）
   // 只有 InputImage → fetchRange →（含 ColorImage 时）同宽高校验 → toPointCloud() → 空判；
   //                   四条既有文案不变，且【不回退】InputCloud
   // 只有 InputCloud → fetchCloud 直接作 FPointCloudPtr（不投影/不栅格/不猜尺度）
   // 两者皆无       → false，文案见上第 7 条
   ```

   判定依据是 `in` 里**是否有该键且带值**：宿主只为「有连线且上游确实产出了值」的输入写键
   （`VisionFrame/TaskItem.cpp:190-211` 图内连线、`:407-419` `runOnce`），未连或上游失败的那一路天然没有键——
   所以「两路都在」等价于「两路都连且都有值」，单路工程与 14 两支路都不受影响。
   面板 `PointCloudToolWidget::fetchMainInputCloud` 的「`InputImage` 优先 → 回落 `InputCloud`」**仅为面板预览取值**，
   不重复判同时连接（节点运行时由工具报错，落在日志/状态条）。
5. **反向进入**：需要"点云 → 深度图"时走 `PointCloudToRangeTool`（ScaleOffset 投影、同像素取 **MinZ**
   = 相机视线最近可见面；`xScale/yScale == 0` 直接报错，尺度显式给）。它是转换器，
   **不是** 5 主工具点云输入的唯一通路（点云可直接连 `InputCloud`）。

示例（`ImageSaveTool::execute`）：

```cpp
ToolResult ImageSaveTool::execute(const std::map<std::string, NodeData>& in,
                                  std::map<std::string, NodeData>& out)
{
    auto it = in.find("InputImage");
    if (it == in.end())
        return ToolResult::ToolError;
    const cv::Mat img = std::any_cast<cv::Mat>(it->second);
    if (img.empty() || m_savePath.empty())
        return ToolResult::ToolError;
    if (!cv::imwrite(m_savePath, img))
        return ToolResult::ToolError;
    return ToolResult::ToolOk;
}
```

---

## 5. 终端契约（FTerminal / PinType）

```cpp
enum class PinType { Image, Bool, Int, Double, String, Any, PointCloud, Plane, RangeImage };

struct FTerminal {
    std::string id;            // 稳定键（v9）：工具声明的终端 id == name；ToolBlock 用户终端为 GUID
    std::string name;          // 标识名（连线/记录 key，创建后不可改）
    std::string label;         // 显示名（可改，空 = 用 name）
    std::string description;   // 终端说明（终端页「描述」列）
    PinType     type = PinType::Any;
    bool        isInput = true;   // true=输入终端, false=输出终端
    bool        optional = false; // 输入终端是否可缺省
    bool        visibleByDefault = true; // 是否默认显示在蓝图节点上（Always / Never）
    std::string owner = "tool";   // "tool"（工具声明/容器推导，只读） | "block"（ToolBlock 用户自定义）
};

// PinType::PointCloud 终端载荷：FPointCloudPtr = std::shared_ptr<const FPointCloud>
// PinType::Plane      终端载荷：FPlane3DPtr   = std::shared_ptr<const FPlane3D>（Plane3D.h：n·p + offset = 0）
// PinType::RangeImage 终端载荷：FRangeImagePtr = std::shared_ptr<const FRangeImage>（RangeImage.h）
```

连接规则（宿主 `TaskGraph::canConnect` 强制执行）：

1. 同名终端必须存在且方向匹配（输出→输入）。
2. 一个输入终端**最多一条入边**。
3. 类型兼容：两侧类型相等，或任一侧为 `PinType::Any`。
4. 不允许成环（拓扑排序校验）。
5. `GetTerminals` 返回的终端名即工程文件中边（edges）的 `fromPin`/`toPin` 值，**发布后不可随意改名**
   （要改只能改 `label` 显示名，`name`/`id` 动了会断连线与记录 path）。
6. 隐藏状态与显示名在 `.vfproj` 的 `portConfig` 里按 `id` 持久化
   （`hiddenIds/shownIds/extraTerminals/labels`，`v:2`）；老工程按 name→id 自动迁移，无需手工改文件。
   可见性规则见 §5.1「终端可见性与 `shownIds`」。
7. 5 主工具主输入为 `InputImage`(RangeImage)、备用入口为 `InputCloud`(PointCloud)，两者 `visibleByDefault=true`，
   声明顺序固定 `InputImage` → `InputCloud` → `ColorImage`（节点引脚序）；两路只能连一路（同时连按配置错误报 `ToolError`），
   取值规则与错误文案见 §4.2.1。

### 5.1 终端集合变更（v9）

- 工具声明的终端集合是 `GetTerminals()` 的现算结果，**普通工具的终端只读**：
  `ITerminalStore::supportsUserTerminals() == false`，`Add/Remove/SetType` 一律被 `TerminalOps::apply` 拒绝并给出原因。
- 只有 ToolBlock 允许用户在节点上自定义输入/输出终端（`owner == "block"`），并 `binding` 到子图里的某个终端。
- 宿主侧统一入口：`TerminalOps::apply(ITerminalStore&, TerminalOp, std::string* why)`
  （`TerminalOpKind = Show/Hide/Rename/Add/Remove/SetType/SetValue/Reset`）。改完宿主回调
  `terminalsChanged(nodeId)`，宿主据此重建节点引脚、清理失效连线、刷新显示下拉与记录关联列表。
- **运行中**不做图结构变更，只提示「停止后重建连线」（宿主 `m_running` 分支）。

#### 终端可见性与 `shownIds`

`FTerminal::visibleByDefault` 只表示**初始**可见性（`Always=true` / `Never=false`），用户在节点上用
Show/Hide 改过的结果落在 `portConfig`，两条规则互不干扰：

```cpp
isTerminalShown(t, cfg) = t.visibleByDefault ? !cfg.hiddenIds.contains(t.id)
                                             :  cfg.shownIds.contains(t.id);
```

- 默认显示终端：Hide 进 `hiddenIds`，Show 从 `hiddenIds` 移除（`shownIds` 与它无关）。
- 默认隐藏终端：Show 进 `shownIds`，Hide 从 `shownIds` 移除（不进 `hiddenIds`）。
- `shownIds` 是 `portConfig` JSON v2 的键（新保存的工程**总是写出**，空数组也写）；
  加载时若缺该键（批次 F 之前保存的工程），把每个 `!visibleByDefault && !hiddenIds.contains(id)`
  的终端补进 `shownIds`，保持「原来藏着的仍藏着」。
- `hiddenIds` 里历史遗留的默认隐藏终端 id 视为无效但保留，不主动清理（避免破坏旧文件往返）。
- 工具声明的终端集合随参数变化时（如 3D PatMax `numberToFind>1` 追加 `Result{i}.*`、
  `DepthImageSourceTool` 配置了 `colorPath` 才声明 `ColorImage` 输出），
  工具面板改完参数要调 `notifyPortsChanged()`，宿主重算终端集合并重建节点引脚；
  新增的默认隐藏终端不会自动出现在节点上，需用户 Show 或旧工程带上 `shownIds`。
  `GetTerminals()` 只能依赖**已加载的参数**（不能依赖执行期状态），否则工程加载时终端会对不上。

### 5.2 记录契约（v9）

一次运行/试运行的产出以「记录」暴露给界面（显示下拉、终端页值列、3D 面板结果页），
数据层为 `RecordStore`（`FrameToolRegistry/RecordStore.h`，进程内会话单例，**只在 GUI 线程写**）：

```cpp
struct FRecord { std::string key, path; PinType type; RecordUsage usage;
                 NodeData value; std::vector<FRecordPtr> children; uint64_t version; bool preview; };
```

- `path = 块名.节点标题.终端名`（节点根记录的 `path = 块名.节点标题`）；`key` 即终端名。
- `usage`：`Current`（试运行预览）/ `LastRun`（上一次正式运行）/ `InputRef`（挂上游记录，不深拷）/
  `OutputNew`（本节点新产出）/ `Diagnostic`（不参与显示下拉）。
- 每节点只保留**最新一棵** LastRun 树（`version` 自增，界面据此去重），历史不累积。
- 工具侧契约只有一条：`outputByReference(pin)`。返回 `true` 且输出载荷与某输入是同一底层对象
  （同一 `cv::Mat` 缓冲 / 同一 `FPointCloudPtr` / 同一 `FPlane3DPtr`）时，输出记录与输入记录是同一个
  `FRecordPtr`（别名 path 登记在 `FRecord::aliases`），不为透传多存一份。
- 试运行：`EditorToolHost::runOnce()` 直接写 `preview=true` 记录；对话框确定 → `commit`（转 LastRun）；
  取消/关闭 → `restore`（回滚到进入前的快照）。

#### 5.2.1 v10 新增记录键

| 键 | 工具 | 类型 | 默认可见 | 语义 |
|---|---|---|---|---|
| `Result` | 高度 / 体积 | `String`（JSON 文本） | 隐藏 | 该工具**除 `Output`(点云) 与 `Result` 自身以外**全部输出终端名的快照 |
| `TrainImage` | 3D PatMax | `PointCloud` | 隐藏 | 本次训练实际使用的点云（**裁剪前**的 `trainSrc`） |
| `TrainRegion` | 3D PatMax | `String`（JSON 文本） | 隐藏 | `{"trainRegionShape":0,"trainBox":"<m_trainBox->toJson()>"}`；`trainRegionShape==1`（整图）时省略 `trainBox` |

- `Result` 的键集合 = 该工具其余输出终端名（**单一事实来源**：输出终端表稳定则 `Result` 自动稳定），值与该终端写入值同源：
  高度 15 个键（`Minimum/Maximum/Mean/Median/LowTail/HighTail/MeanPlusStdDevMult/StdDevMult/Histogram/
  HistogramHeightFromBinOffset/HistogramHeightFromBinScale/NumRegionBoundingBoxPixels/NumCarePixels/
  NumVisibleCarePixels/UsedPixels`）、体积 5 个键（`Volume` + 上述 4 个像素计数）。
- 三个键都追加在各自工具终端表的**末尾**，`visibleByDefault=false`（需用户 Show 才出现在节点上，见 §5.1）。
- `TrainRegion` 的键名与训练区域参数键一致（`trainRegionShape` / `trainBox`），方便直接回填参数。
- `usage`（`Current`/`LastRun`/`OutputNew`）与其他输出一致，由 `RecordStore` 按运行模式决定，工具不额外控制。
- `InputCloud` 是普通 `PinType::PointCloud` 输入终端，`FRecord` / `PortConfig` 结构无改动；两路都连时记录树按终端名各自成键。

---

## 6. 参数持久化契约

两级序列化机制：

1. **JSON 序列化（新，工程文件使用）**：`SaveParamsToJson()` 返回 JSON 文本（空串表示无参数）；`LoadParamsFromJson()` 从 JSON 文本恢复。基类不依赖 Qt，故用 `std::string` 承载；具体工具可用 `QJsonDocument` 实现。
2. **文件存根（旧）**：`LoadParam/SaveParam(strFilePath)` 为历史接口，新工具实现为空存根即可。

规则：

- 两个函数必须**成对实现**、字段一致，保证保存-加载往返无损。
- JSON 中的键名是工程文件 `params` 对象的键，发布后不可随意改名（旧工程兼容）。

---

## 7. 参数界面契约（界面程序集）

界面单独构成一个程序集（如 `FrameImageToolsUI.dll`），按 `typeId` 向 `ToolEditorFactory` 注册编辑器工厂。
宿主在双击节点时按 `node->toolTypeId` 取编辑器，拿到的类型只有 `IFrameToolEditor*`，
**不认识具体工具、也不认识具体控件**——相当于"按 `typeId` 反射出界面"。

```cpp
// FrameToolRegistry/ToolEditorFactory.h
class FRAMETOOLREGISTRY_API IFrameToolEditor
{
public:
    IFrameToolEditor();
    virtual ~IFrameToolEditor();
    virtual QWidget* widget() = 0;   // 编辑器控件本体（实现类即控件，返回 this）
};

class FRAMETOOLREGISTRY_API ToolEditorFactory
{
public:
    static ToolEditorFactory& instance();
    void registerEditor(const QString& typeId,
                        std::function<IFrameToolEditor*(FrameToolBase*)> create);
    bool has(const QString& typeId) const;
    IFrameToolEditor* create(const QString& typeId, FrameToolBase* tool) const;
    int count() const;
};
```

### 7.1 实现约定（必须遵守）

1. **实现类必须同时继承 QWidget**，`widget()` 返回 `this`——编辑器即控件，没有独立的所有权对象。
2. 构造入参为**具体工具指针**（可为 `nullptr` 表示纯视图），构造体内完成双向绑定：
   - 工具 -> 控件：读工具参数填充控件；
   - 控件 -> 工具：`connect` 控件信号（或 `changed()`）回写工具。
3. 生命周期：控件由**容器**（参数对话框/面板）接管，宿主**不 delete 编辑器**；容器销毁即编辑器销毁。
   控件不持有工具所有权，**不得 delete 工具**。
4. 控件内部程序设值时用抑制标志（如 `m_updating`）避免误发 `changed()` 造成回写风暴。
5. 控件使用 `QWidget + Ui 前置声明` 模式，`.ui` 文件的 `<class>` 必须与控件类名一致。
6. **依赖方向**：界面程序集可 include 工具头（拿参数 getter/setter），但工具程序集不得 include 控件头、
   不得出现任何 Qt 控件类型——工具程序集链接 Qt Core + OpenCV，不链接 Qt Widgets。
7. 界面程序集不链接工具 DLL，只依赖工具头；因此参数字段的访问器必须在头文件内联。

### 7.2 标准写法

```cpp
// FrameImageToolsUI/ImageSaveToolWidget.h
class ImageSaveToolWidget : public QWidget, public IFrameToolEditor
{
    Q_OBJECT
public:
    explicit ImageSaveToolWidget(ImageSaveTool* tool = nullptr, QWidget* parent = nullptr);
    QWidget* widget() override { return this; }
    // ...
};

// FrameImageToolsUI/ImageSaveToolWidget.cpp（构造体内绑定）
if (tool)
{
    setSavePath(tool->savePath());                                     // 工具 -> 控件
    connect(this, &ImageSaveToolWidget::changed, this,
        [tool, this]() { tool->setSavePath(savePath()); });            // 控件 -> 工具
}

// 文件末尾：把界面登记到界面程序集的自注册表
VF_REGISTER_TOOL_EDITOR("ImageSaveTool", ImageSaveTool, ImageSaveToolWidget);
```

宿主侧（`VisionFrame::onNodeEditRequested`）不含任何工具分支：

```cpp
IFrameToolEditor* editor =
    ToolEditorFactory::instance().create(node->toolTypeId, node->tool.get());
if (!editor) { /* 该工具无参数界面（或未安装界面程序集） */ }
QWidget* w = editor->widget();
lay->addWidget(w);       // 容器接管，随对话框销毁
dlg.exec();
```

> 约定：`create()` 每次调用返回**新实例**，不要缓存复用（节点复用同一工具实例，
> 但界面每次打开都应反映最新参数）。

### 7.3 宿主服务（v4，可选）

参数面板要像 VisionMaster 那样「拿上游实时图跑一次」，需要宿主提供数据与执行能力。
宿主在 `create()` 之后调用 `setHost()` 注入，指针在对话框存续期内有效：

```cpp
class FRAMETOOLREGISTRY_API IToolEditorHost
{
public:
    virtual bool fetchInput(const std::string& pinName, NodeData* out) = 0; // 取上游输入
    virtual bool inputsReady() = 0;                      // 非 optional 输入是否齐备
    virtual ToolResult runOnce() = 0;                    // 用当前参数执行一次并回写节点输出
    virtual bool fetchOutput(const std::string& pinName, NodeData* out) = 0;
    virtual std::string lastError() const = 0;
    virtual ToolResult runUpstream() = 0;                // 先把上游链路跑到本节点
};
```

约定：

1. `setHost()` 默认空实现——不需要执行能力的旧编辑器无需改动。
2. 所有方法在 GUI 线程调用；宿主内部加锁读缓存。**任务正在运行时 `runOnce()` 直接返回 `ToolError`**
   （工具实例不保证可重入），面板据此提示「先停止任务」。
3. `NodeData` 为 `std::any`，图像终端内承载 `cv::Mat`。
4. 推荐直接用 `FrameImageToolsUI/ToolPanel.h` 的面板基类：工具栏/图像区/参数页/结果页/终端页已就绪，
   子类只实现参数页与结果绘制。
5. 「终端」页由基类自动生成：遍历工具 `GetTerminals()` 列出全部输入/输出终端及实时值。
   终端可以删除 / 重命名 / 恢复，但**不提供手动新增**——终端数量由工具自己的
   `GetTerminals()` 决定（例如「格式化」按格式模板占位符生成）。
6. **终端数量随参数变化**时（例如「格式化」改了格式模板导致占位符数量变化），编辑器必须调用
   `notifyPortsChanged()`（`ToolPanel` 提供）。宿主在对话框关闭后通过
   `IFrameToolEditor::takePortsChanged()` 取标志，为 true 则重建节点终端并清理失效连线。
   约束：`GetTerminals()` 必须只依赖已加载的参数（不能依赖执行期状态），否则工程加载时终端会对不上。

---

## 8. ROI 编辑契约（可选）

用于"在原图上框选区域"类工具（`ImageShotTool`、`EdgeFindTool` 等）。宿主**不依赖任何具体工具类型**，仅通过 `FrameToolBase` 的两个虚接口发现并驱动 ROI 编辑。

> **v4 入口优先级变更**：双击节点时宿主**先找参数面板**（`ToolEditorFactory::create`），
> 有面板就打开对话框（ROI 在面板图像区里编辑）；只有「没有面板」的工具才退回主视图 ROI 编辑。
> 因此新写的 ROI 类工具应当注册参数面板，不要再依赖主视图入口。

### 8.1 接口

```cpp
// 图像像素坐标下的矩形 ROI（基础库不依赖 Qt，故用 POD 承载）
struct FRect {
    double x = 0, y = 0, w = 0, h = 0;
    bool valid() const { return w > 0 && h > 0; }
};

// 支持 ROI 编辑的工具返回 true 并经 out 带出当前值；默认不支持
virtual bool getRoiRect(FRect* out) const { (void)out; return false; }
virtual void setRoiRect(const FRect& r) { (void)r; }
```

契约要点：

1. `getRoiRect` 的返回值即"是否支持 ROI 编辑"的能力声明，**必须与是否覆写 `setRoiRect` 一致**；返回 `true` 时必须写回 `out`，且 `out` 可能为 `nullptr`，需判空。
2. 坐标语义：**以该工具图像输入终端所承载图像的左上角为原点、单位为像素**，与 `GetTerminals` 中第一个 `PinType::Image` 输入终端的 `cv::Mat` 尺寸一致（不是显示控件的视口/场景坐标）。
3. `setRoiRect` 由宿主在用户拖拽结束或边界裁剪后调用，工具须**原样保存**、不做异步延迟；实现应保持轻量（仅赋值）。
4. ROI 必须纳入参数持久化：`SaveParamsToJson`/`LoadParamsFromJson` 成对读写同一组字段（`ImageShotTool` 用 `x/y/width/height`），否则工程存取后 ROI 丢失。
5. ROI 类工具不在界面程序集注册参数界面：双击节点的入口已被 ROI 编辑占用，参数对话框不可达，不要保留不可达控件代码。

### 8.2 宿主联动时序

宿主（`VisionFrame::onNodeEditRequested` + `ImageDisplayWidget`）在节点被双击时：

1. 调 `getRoiRect(&probe)` 探测是否支持 ROI 编辑；不支持则先退出可能残留的 ROI 编辑，再走原有参数对话框流程。
2. 支持则从 `GetTerminals` 取**第一个 `PinType::Image` 输入终端**（不硬编码终端名），把图像显示面板切到该终端的上游输出（`showNodeInput`）。
3. 若该输入终端未连线，或上游输出尚无可显示图像（任务未运行），提示用户后放弃进入。
4. `enterRoiEdit`：把工具已有 ROI（经边界裁剪后）画到视图并开启视图的 ROI 拖拽；工具尚未有 ROI 时给出默认 ROI（图像中央 1/3）。
5. 用户拖拽绘制 / 拖动移动 / 拖手柄缩放结束时，视图发 `roiChanged` → 宿主裁剪到图像范围 → `setRoiRect` 写回工具；**越界部分被裁剪后同时回写视图**，保证"画面所见 = 工具所得"，避免工具因越界静默返回 `ToolError`。
6. 再次双击同一节点退出编辑；显示节点被手动切换、任务切换、节点被删除、上游图像尺寸变化时，宿主自动解除绑定或重新裁剪。
7. 退出时视图清除 ROI 图元，但**工具保留 ROI 值**，下次进入自动恢复。

> 约定：宿主负责把 ROI 约束在图像范围内，工具侧可假定 `setRoiRect` 收到的值合法；但 `execute()` 仍须自行校验范围（宿主之外的调用方不受此保证）。

### 8.3 视图控件复用

`RoiImageViewWidget`（`FrameImageView`，对外头 `RoiImageViewWidget.h`）提供可复用的 ROI 显示视图：

- `setRoiEditEnabled(bool)`：关闭时行为与普通 `ImageViewWidget` 完全一致（只读显示平移/缩放），因此宿主显示面板可统一改用该控件而不影响原有交互。
- `setRoi(QRectF)` / `roiRect()` / `clearRoi()`：像素坐标读写；`roiChanged(QRectF)` 在交互结束时发出。
- `RectRoiItem` 假定置于场景原点，故 `rect()` 即图像像素坐标（宿主通过 `imageRect()` 提供边界约束）。

### 8.4 图形契约（v7 起，v8 支持多图形）

工具内的可编辑图形（ROI / 卡尺 / 3D 模板框等）统一用图形类承载，图形数据类在零 Qt 的
`Frame2DGraphic.dll` / `Frame3DGraphic.dll`（基类 `Frame2DGraphicBase` / `Frame3DGraphicBase`，
工厂按名称取：`Frame2DGraphicFactory::create("RotatedRect")`）。工具程序集只链接这两个数据 DLL。

```cpp
// FrameToolBase 新增（前向声明基类，不 include 图形头）
virtual int  get2DGraphicCount() const { return 0; }
virtual Frame2DGraphicBase* get2DGraphicBase(int index) const;     // 非拥有；越界 nullptr
virtual void set2DGraphicBase(int index, Frame2DGraphicBase* g);   // 接管所有权；index<0 追加；nullptr 删除
virtual int  get2DResultGraphicCount() const { return 0; }
virtual Frame2DGraphicBase* get2DResultGraphicBase(int index) const; // 只读结果（边点/拟合线/标签）
// 3D 同形：get3DGraphicCount / get3DGraphicBase / set3DGraphicBase / get3DResultGraphicCount / get3DResultGraphicBase
```

要点：
1. `getXxxGraphicCount()==0` 表示不支持图形编辑；旧 `getRoiRect/setRoiRect` 保留兼容（宿主探测顺序：新契约 → 旧契约）。
2. 图形对象由工具持有（`unique_ptr<FrameXxxGraphicBase>`），界面拿到非拥有指针后直接改其属性（`setNumber/getNumber` 等）并据此重绘；类型切换/新建通过 `setXxxGraphicBase` 接管所有权完成。图形对象由图形 DLL 的工厂创建，虚析构导出，跨 DLL 释放安全。
3. 图形必须纳入 `SaveParamsToJson/LoadParamsFromJson`（工具序列化自持 `graphic->toJson()` 字符串字段），否则工程存取丢失。
4. 工具程序集不链接界面 DLL：界面只能调用工具头里的**内联**方法（如 `PointCloudRegistrationTool::alignBoxToCloud` 内联实现）。
5. 终端优先规则：凡可由上游数据替代界面输入的终端（如 3D 模板匹配的 `Template`）声明为 `isInput=true, optional=true, visibleByDefault=false`（进终端树、默认不显示，使用者手动添加）；终端有输入时优先于界面参数，面板应同步显示来源。
6. 卡尺类工具（`LineFindTool / CircleFindTool / EdgeFindTool`）共用 `CaliperCore`（纯 OpenCV），搜索区/卡齿/极性/阈值都在直线/圆弧卡尺图形的属性里；旧工程 ROI 字段在 `LoadParamsFromJson` 里迁移为默认卡尺图形。
7. 多图形：`get3DGraphicCount()` 可返回多个可编辑图形（如 3D 模板匹配 0=模板框、1=搜索区域框，按开关动态出现；截面 0=轮廓区域矩形 `Rect`；平面拟合 Area=区域矩形、Points=采样点 `Marker`），`get3DResultGraphicCount()` 可返回多个只读结果图形（如 3D 模板匹配 0~2=位姿坐标轴、3=位姿标签、4=结果边界框；平面拟合 Plane+Label；截面 Plane+Label）；宿主统一遍历 `0..count-1`，越界返回 `nullptr`。3D 图形类型名见 `Frame3DGraphicFactory::typeNames()`（`Box/Rect/LineCaliper3D/Marker/Segment/Polyline/Label/Plane/Sphere/Cylinder`），`GraphicPropertyPage::setSupportedTypes()` 按当前图形集合去重显示。

---

## 9. 插件加载契约（宿主侧）

宿主 `ToolPluginManager::loadAll()` 的行为（`VisionFrame/NodeEditor/ToolPluginManager.h/.cpp`）：

1. **调用时机**：必须在应用对象（`QApplication` / `QCoreApplication`）构造之后调用。
2. **扫描目录**：`<exe所在目录>/Bin/plugins/`（exe 路径经 `QCoreApplication::applicationDirPath()` 解析）。
3. **文件过滤**（按平台）：

   | 平台 | 候选文件 |
   |---|---|
   | Windows | `*.dll` |
   | Linux | `*.so` |
   | macOS | `*.dylib`、`*.so` |

4. **加载方式**：`QLibrary` 依次 resolve `vfPluginApiVersion` 与注册函数，按符号判定类型：
   - 有 `vfRegisterTools` → 工具程序集，调 `vfRegisterTools(&ToolFactory::instance())`
   - 有 `vfRegisterEditors` → 界面程序集，调 `vfRegisterEditors(&ToolEditorFactory::instance())`
   - 两者都没有 → 判定为非法库并记日志跳过
5. **版本校验**：`vfPluginApiVersion() != VF_PLUGIN_API_VERSION` 时拒绝注册。
6. **界面程序集开关**：`loadAll(bool loadUi = true)`；`--headless` 传 `false` 时界面程序集不注册
   （日志 `ui plugin skipped`，模块随即卸载），保证边缘部署不需要 Qt Widgets。
7. **结果**：返回成功注册的程序集数量（工具 + 界面）；单个失败不影响其它。

---

## 10. 工程文件格式契约（.vfproj）

工程文件为**UTF-8 JSON**（`ProjectConfig::saveProject/loadProject`），缺省扩展名自动补 `.vfproj`。

顶层结构：

```json
{
  "version": 1,
  "projectName": "示例工程",
  "tasks": [
    {
      "taskName": "Task1",
      "graph": {
        "nodes": [
          {
            "id": "节点唯一id（缺省时自动生成UUID）",
            "type": "ImageSourceTool",
            "title": "图像源",
            "x": 100.0,
            "y": 200.0,
            "params": { "path": "/tmp/in.png" }
          }
        ],
        "edges": [
          {
            "id": "边唯一id",
            "fromNode": "源节点id",
            "fromPin": "OutputImage",
            "toNode": "目标节点id",
            "toPin": "InputImage"
          }
        ]
      }
    }
  ]
}
```

反序列化规则（`TaskGraph::fromJson`）：

- `type` 经 `ToolFactory::create` 创建工具实例；`params` 传给 `LoadParamsFromJson`。**未注册的 typeId 将产生空工具节点**，因此插件必须先于工程加载注册。
- **文件路径参数**（键名 `imagePath` / `savePath` / `path` / `templatePath` / `sourcePath` / `scriptPath` / `trainVisionDataPath` / `depthPath` / `colorPath`，`depthPath`/`colorPath` 为 v10 新增，对应 `DepthImageSourceTool` 的深度图/对齐彩色图）：工程文件里存**相对软件目录**（`VisionFrame.exe` 所在目录）的写法，如 `Examples/images/a.png`、`Examples/out/b.png`；宿主在 `TaskGraph::fromJson` 里按软件目录拼成绝对路径后交给工具，`TaskGraph::toJson` 保存时再转回相对（不在软件目录下的绝对路径原样保留）。**工具本体只接收绝对路径，不做相对路径解析**；界面层统一用 `FrameToolRegistry/AppPath.h`（`vfpath::toAbsolute / toRelative`）。写文件工具可调 `FrameToolBase::ensureParentDir` 自动创建父目录。
- `edges` 的 `fromPin`/`toPin` 与工具 `GetTerminals` 声明的终端名对应。
- `version` 当前固定为 `1`。

### 10.1 `ui` 节点（工程级 UI 布局，v2）

工程文件可带一个 `ui` 节点（工具的算法参数不放这里，这里是「工程级界面状态」）：

```json
{
  "version": 2,
  "mainWindow": { "geometry": "<b64>", "state": "<b64>" },
  "displays": { "columns": 2, "active": 0, "cards": [
      { "recordPath": "Block.图像源.OutputImage", "kind": "image|cloud",
        "camera": { "position": [x,y,z], "target": [x,y,z], "up": [0,0,1] },
        "view":   { "zoom": 1.0, "panX": 0, "panY": 0 } } ] },
  "pointCloudDefaults": { "colorMode": 2, "colorLow": 0, "colorHigh": 1, "displayMode": 0,
                          "lodThreshold": 1.2, "pointSize": 2, "showResult3D": true },
  "toolDialogs": { "<typeId>": { "w": 980, "h": 720, "x": 0, "y": 0 } }
}
```

- `cards[].recordPath` 指向 `RecordStore` 的记录 path（与显示下拉是同一条记录、同一个 `FRecordPtr`）。
- 显示偏好**不进进程级静态**：会话级 `UiPrefs`（随工程切换整体替换）持有 `pointCloudDefaults`，
  新旧画布/设置弹窗都读写它。
- `version` 缺省或为 `1` 的老工程一律落默认：`displays` 忽略（1 窗 1 列）、
  `pointCloudDefaults` 由旧 `pointCloud` 字段读、窗口几何无则用默认。

---

## 11. 跨平台与部署约定

### 11.1 目录布局（Windows 与 Linux 一致）

```
<App>/
├── VisionFrame(.exe)          # 宿主（GUI / --headless 同一二进制）
├── Qt5*.dll / libQt5*.so.5    # Qt 运行时（Linux 由 RPATH + 系统包解析）
├── FrameToolRegistry.dll      # 注册表锚点（宿主与插件共用同一实例）
├── FrameToolBase.dll / FrameCameraBase.dll / FrameLog.dll / FrameImageView.dll
├── Bin/
│   └── plugins/               # ★ 插件目录（扫描入口）
│       ├── FrameImageTools.dll(.so)     # 工具程序集（Qt Core + OpenCV，无界面）
│       ├── FrameImageToolsUI.dll(.so)   # 界面程序集（Qt Widgets，可选）
│       └── ...
└── logs/                      # 运行日志与崩溃转储
```

**无界面部署**：只需拷 `FrameImageTools.dll` 与工具链依赖（FrameToolBase / FrameToolRegistry /
Qt5Core / OpenCV），不拷 `FrameImageToolsUI.dll`、`FrameImageView.dll`、`Qt5Widgets.dll`、`Qt5Gui.dll`。
本机实测依赖（`dumpbin /dependents`）：

| 程序集 | 依赖 |
|---|---|
| `FrameImageTools.dll` | FrameToolBase、FrameToolRegistry、Qt5Core、opencv_world |
| `FrameImageToolsUI.dll` | FrameToolRegistry、FrameImageView、Qt5Widgets、Qt5Gui、Qt5Core、opencv_world |

注意界面程序集**不依赖**工具程序集：两者是头文件级耦合，装载顺序无关。

### 11.2 跨平台符号导出

公共接口宏统一采用条件定义（以 `FARMETOOLBASE_API` 为例，各库同构）：

```cpp
#if defined(_WIN32)
  #ifdef FARMETOOLBASE_EXPORTS
  #define FARMETOOLBASE_API __declspec(dllexport)
  #else
  #define FARMETOOLBASE_API __declspec(dllimport)
  #endif
#else
  #define FARMETOOLBASE_API __attribute__((visibility("default")))
#endif
```

### 11.3 Linux 运行时解析

- 可执行文件与动态库设置 RPATH：`$ORIGIN;$ORIGIN/Bin;$ORIGIN/..`，保证 `App/`、`App/Bin/`、`App/Bin/plugins/` 三层都能相互找到依赖库。
- 插件在 Linux 下为 LIBRARY 产物，CMake 已同时设置 `RUNTIME` 与 `LIBRARY_OUTPUT_DIRECTORY` 指向 `App/Bin/plugins/`。

### 11.4 无头运行（边缘部署）

```bash
VisionFrame --headless /path/to/project.vfproj
```

- 无 GUI，使用 `QCoreApplication`；加载流程与 GUI 完全一致（loadAll → loadProject → StartAllTasks）。
- `SIGINT`/`SIGTERM` 触发优雅停止（StopAllTasks 后退出）。
- 退出码：`0` 正常；`1` 缺少工程路径参数；`2` 工程加载失败。
- 常驻部署参考 `deploy/visionframe-headless.service`（systemd 模板）。

---

## 12. 新工具接入清单（Checklist）

新增一个工具（以 `MyTool` 为例）需要完成：

**工具程序集部分（必须，无 UI 依赖）**
- [ ] `MyTool.h/.cpp`：继承 `FrameToolBase`，实现 4 个纯虚函数；终端工具另实现 `GetTerminals` + `execute(in,out)`；有参数则成对实现 `SaveParamsToJson/LoadParamsFromJson`
- [ ] 参数字段访问器写成头文件内联（`int foo() const { return m_foo; }`），界面程序集才能只靠头文件调用
- [ ] `MyTool.cpp` 末尾一行自注册：`VF_REGISTER_TOOL(MyTool, "MyTool", "显示名", "分类")`（typeId 全局唯一且稳定）
- [ ] （可选）ROI 类工具：成对覆写 `getRoiRect/setRoiRect`、ROI 字段纳入 JSON 持久化、界面程序集不注册参数界面，详见第 8 节
- [ ] 模块 `CMakeLists.txt`：只链接 `FarmeToolBase / FrameToolRegistry / FrameLog / Qt5::Core / OpenCV`，**不得链接 Qt5::Widgets**
- [ ] 模块 `CMakeLists.txt`：工具对外头加入 `FIT_PUBLIC_HEADERS`（同步到 `Include/include`，供第三方插件开发引用）

**界面程序集部分（可选，需要参数对话框时）**
- [ ] `MyToolWidget.h/.cpp/.ui`：`public QWidget, public IFrameToolEditor` + `widget()` 返回 `this`，构造入参 `MyTool*` 并完成双向绑定，`changed()` 信号 + `m_updating` 抑制
- [ ] 控件 `.cpp` 末尾：`VF_REGISTER_TOOL_EDITOR("MyTool", MyTool, MyToolWidget);`（typeId 与工具侧一致）
- [ ] 界面模块 `CMakeLists.txt`：include 工具目录（只 include 头，**不 link 工具 DLL**）+ Qt5::Widgets + OpenCV
- [ ] 界面 DLL 内有一处 `VF_UI_PLUGIN_EXPORT_MAIN()`，输出到 `App/Bin/plugins/`

**验证**
- [ ] 构建后日志 `tool plugins loaded: N, tools: M [...]` 里能看到新 typeId
- [ ] GUI 日志 `ui plugins loaded: K, editors: J` 计数增加，双击节点弹出参数对话框
- [ ] `--headless` 日志出现 `ui plugin skipped: ...`，任务照常执行
- [ ] 若工具出现在示例工程中，同步核对 `.vfproj` 的 `type` 与终端名
