# P1-03 功能单元任务卡 · VisionFrame（3D 工具深度图输入 + 终端/记录键 VP 改名）

> 版本：2027-01-02（待开发认领）；**2027-01-03 按 `doc/p1-03-contract-addendum.md` 附录 A 修订（5 主工具改「双输入」，见 §0.3）**。本文只做拆分，不含实现。
> 口径来源：team-lead 8 条已冻结决策（见 §0）+ 附录 A（双输入裁定，与原卡冲突处以附录为准）；如与 `doc/progress-handoff.md` §3 不一致，以本文 §0 为准。
> 读法：先看 §1 批次表 + §2 接口冻结清单（**开发看卡前必须先照抄的名字都在这里**），
> 再按自己的槽位（Dev A / B / C）取 §4 的卡开工；§5 门禁是交付判据，§6 是本批显式假设与返工点。

---

## 0. 本批冻结口径（开发不得偏离）

1. **不做旧工程兼容**：终端/记录键直接改名，不写加载器旧名→新名映射，完成后重新生成示例工程。
2. **改名映射**（仅 5 主工具）：
   | 工具 | 改名前 | 改名后 | 类型 |
   |---|---|---|---|
   | 全部 5 主工具 | `Input` | `InputImage` | `RangeImage`，必填 |
   | 全部 5 主工具 | — | 新增 `ColorImage` | `Image`，可选、`visibleByDefault=false` |
   | `PointCloudSectionTool` | `Profile` | `OutputProfile` | `PointCloud` |
   | `PointCloudHeightTool` / `PointCloudVolumeTool` | `NumUsedPixels` | `UsedPixels` | `Int` |
   | 高度 / 体积 | — | 新增 `Result` | `String`（JSON），`visibleByDefault=false`，追加在所有输出末尾 |
   | `PointCloudRegistrationTool` | `TrainVisionData`（输入） | **不改** | `PointCloud`，可选、默认隐藏 |
   | `PointCloudRegistrationTool` | — | 新增 `TrainImage` / `TrainRegion`（输出） | `PointCloud` / `String`，均 `visibleByDefault=false` |
   `Output` / `CuttingPlane` / 算子终端 / `NormalX..Rotation` / `Score..Accepted` / `Result{i}.*` **一律不变**。
3. **点云输入路径（双输入，2027-01-03 裁定覆盖单输入口径）**：5 主工具为**双输入**：`InputImage`(RangeImage) 为深度图主输入，
   `InputCloud`(PointCloud) 为显式直连点云入口（§2.1/§2.2）；`PointCloudToRangeTool` 保留在批内，供 14 对照路与 P1-02 使用
   （它是**转换器**，不是点云进 5 主工具的唯一通路——单层深度图 + 任一每像素竞争策略都表达不了多层遮挡点云，
   实测见 `doc/p1-03-contract-addendum.md` §1）。该工具本批为**基础版**：ScaleOffset 栅格化、
   同像素 MinZ（= `FRangeImage::fromPointCloud` 默认策略，本批不做 FarthestZ/MeanZ 参数）、显式 `xScale/yScale/xOffset/yOffset/zScale/zOffset/invalidRaw`、
   不隐式猜尺度。FarthestZ/MeanZ、`RangeToPointCloudTool`、`DepthToCloudTool` 改造属 **P1-02**，本批不做。
4. **深度图源（本批最小版）**：新增 `DepthImageSourceTool`（中文名「深度图读取」，分类 3D）读 16U/32F 单通道 PNG（`IMREAD_UNCHANGED`）
   生成 `FRangeImage`；参数全显式；`GetTerminals` 随 `colorPath` 变化（配置了彩色图才声明 `ColorImage` 输出）。
   sidecar `_depth.json` / 对齐 `_color/_gray` 自动配对 / TIFF / 缺参强制填写属 **P1-06**，本批不做。
5. **算法口径**：深度图输入在工具边界用 `FRangeImage::toPointCloud()` 转 `FPointCloudPtr`，再复用现有 5 主工具的点云核心；
   未标定 / 空图 / `ColorImage` 尺寸不匹配 → `ToolResult::ToolError` + 中文 `m_lastError`；不隐式猜尺度。
6. **契约版本**：`VF_PLUGIN_API_VERSION` **9 → 10**（`FrameToolRegistry/FrameToolPlugin.h:41`），同步 `doc/plugin-contract.md` 变更记录。
7. **四条铁律**：简洁为荣；注释只在关键处（中文讲为什么）；契约冻结；交付必须落盘。
   工具/算法程序集零 Qt Widgets、零 VTK；不 force push；推送证书问题用 `GIT_SSL_NO_VERIFY=true git push origin master`；
   提交前 `git checkout -- Include/lib/` 还原二进制噪音；`.vscode` 不入库。

---

## 1. 批次总览

| 批次 | 说明 | 单元数 | 可否并行 | 前置批次 |
|---|---|---|---|---|
| **Batch 0** | 接口冻结与骨架（两个新工具头 + CloudUtil 适配签名 + 版本 bump + CMake 挂上） | 1（U-001） | 单卡，先落 | 无 |
| **Batch 1** | 3 条并行开发线（A 工具层 / B 界面层 / C 数据·示例·文档） | 9（U-002~U-010） | 线间并行；线内按卡号顺序 | Batch 0（U-001）；B/C 的**命名约定**已由 §2 冻结，可先开工 |
| **Batch 2** | 集成收口 + 基线重建 + 全量门禁 | 1（U-011） | 单卡 | Batch 1 全部 |

## 2. 接口冻结清单（开发照抄，不要重新设计）

### 2.1 5 主工具终端表（顺序即 `GetTerminals` 追加顺序）

| 工具 typeId | 输入终端（顺序） | 输出终端（改/增部分） |
|---|---|---|
| `PointCloudPlaneFitTool` | `InputImage`(RangeImage,必填) → `InputCloud`(PointCloud,可选,可见) → `ColorImage`(Image,可选,隐藏) | 不变：`Plane`/`ResidualsRMS`/`NumberOfPointsUsedInEstimation` + 隐藏 `NormalX,NormalY,NormalZ,PlaneOffset,Tilt,Rotation` |
| `PointCloudHeightTool` | `InputImage` → `InputCloud` → `ColorImage` → `BasePlane`(Plane,必填) | `Output`(PointCloud) → …原样… → `UsedPixels`(Int，原 `NumUsedPixels`) → **末尾追加 `Result`(String,隐藏)** |
| `PointCloudVolumeTool` | 同高度（`InputImage` → `InputCloud` → `ColorImage` → `BasePlane`） | `Output` → `Volume` → `NumRegionBoundingBoxPixels`/`NumCarePixels`/`NumVisibleCarePixels`/`UsedPixels` → **末尾追加 `Result`(String,隐藏)** |
| `PointCloudSectionTool` | `InputImage` → `InputCloud` → `ColorImage` → `InputProfile`(PointCloud,可选,隐藏) | `Output` → **`OutputProfile`**(原 `Profile`) → `CuttingPlane` → 算子终端(`<名>`/`<名>.Y`/`<名>.Status`) |
| `PointCloudRegistrationTool` | `InputImage` → `InputCloud` → `ColorImage` → `TrainVisionData`(PointCloud,可选,隐藏，不变) | `Output` → `Score`/`Coverage`/`Clutter`/`ID`/`PoseX..Rz`/`Accepted` → `Result{i}.*`（仅 `numberToFind>1`） → **末尾追加 `TrainImage`(PointCloud,隐藏)、`TrainRegion`(String,隐藏)** |

补充：`ColorImage` 统一固定 `optional=true, visibleByDefault=false`（契约 §8.4.5 的"可由上游数据替代的终端默认隐藏"规则）；
`InputCloud` 统一固定 `optional=true, visibleByDefault=true`（与 `InputImage` **互斥取值**：只连 `InputImage` 就按深度图算，
只连 `InputCloud` 就按点云算、不投影不猜尺度，**两路同时连接直接报错**，两者都没连也报错，解析规则与 7 条错误文案见 §2.3）；
`Result` 的 JSON 键 = 该工具**除 `Output`(点云) 与 `Result` 自身以外**的全部输出终端名，值与该终端写入值同源
（高度 15 个：`Minimum/Maximum/Mean/Median/LowTail/HighTail/MeanPlusStdDevMult/StdDevMult/Histogram/
HistogramHeightFromBinOffset/HistogramHeightFromBinScale/NumRegionBoundingBoxPixels/NumCarePixels/NumVisibleCarePixels/UsedPixels`；
体积 5 个：`Volume` + 4 个像素计数）；
`TrainImage` = 本次训练实际使用的点云（**裁剪前**的 `trainSrc`）；`TrainRegion` = JSON 文本
`{"trainRegionShape":0,"trainBox":"<m_trainBox->toJson()>"}`（`shape==1` 即整图时省略 `trainBox` 键），键名与参数键保持一致；
`usage`（Current/LastRun/OutputNew）由 `RecordStore` 按运行模式决定，工具不额外控制。

### 2.2 两个新工具（名称/终端/JSON 键/注册）

| 项 | `PointCloudToRangeTool` | `DepthImageSourceTool` |
|---|---|---|
| 中文名 / 分类 / 图标 | 「点云转深度图」/ `3D` / `cloud-height` | 「深度图读取」/ `3D` / `cloud-depth` |
| 输入终端 | `Input`(PointCloud,必填) | 无 |
| 输出终端 | `OutputImage`(RangeImage) → 隐藏 `Width`/`Height`/`ValidPixels`(Int) | `OutputImage`(RangeImage) → `ColorImage`(Image,隐藏，**仅 `colorPath` 非空时声明**) → 隐藏 `ValidPixels`(Int) |
| JSON 参数键 | `xScale`,`yScale`,`xOffset`,`yOffset`,`zScale`,`zOffset`,`invalidRaw`,`coordinateSpace`,`width`,`height` | `depthPath`,`colorPath`,`model`(0=ScaleOffset,1=Pinhole),`xScale`,`yScale`,`xOffset`,`yOffset`,`fx`,`fy`,`cx`,`cy`,`zScale`,`zOffset`,`invalidRaw`,`coordinateSpace` |
| 参数访问器 | 头文件**内联** getter/setter（界面程序集只 include 头） | 同 |
| 注册 | `.cpp` 末尾 `VF_REGISTER_TOOL_ICON(PointCloudToRangeTool, "PointCloudToRangeTool", "点云转深度图", "3D", "cloud-height")` | `.cpp` 末尾 `VF_REGISTER_TOOL_ICON(DepthImageSourceTool, "DepthImageSourceTool", "深度图读取", "3D", "cloud-depth")` |

图标复用现有资源（`VisionFrame/icons.qrc` 已有），本批不新增 svg。

### 2.3 `FramePointTools/CloudUtil.h` 追加签名（内部头，不进 `Include/include`）

```cpp
#include <map>
#include "RangeImage.h"
namespace cloudutil {
// 终端取值（类型不符/空返回 false）
bool fetchRange(const NodeData& data, FRangeImagePtr* out);
bool fetchImage(const NodeData& data, cv::Mat* out);
// 5 主工具统一输入入口：InputImage(RangeImage) 优先，其次 InputCloud(PointCloud) 直连。
//   两键都在（`in` 里"有键且有值"才算连了）→ false，**先判**同时连接（文案 #1）；
//   只有 InputImage → toPointCloud()，且（含 ColorImage 时）校验同宽高，不回退 InputCloud；
//   只有 InputCloud → 直接作 FPointCloudPtr（不投影/不栅格/不猜尺度）；
//   两者皆无 → false（文案 #7）。
// 失败返回 false 并写中文原因（调用方直接 m_lastError = err）。
bool inputCloudFromRange(const std::map<std::string, NodeData>& in,
                         FPointCloudPtr* out, std::string* err);
}
```

冻结的错误文案（自测/门禁 grep 用）：
1) `InputImage 与 InputCloud 同时连接，请只连接一路`（新增，两路同时连 → `ToolError`，**判定排最前**）/
2) `输入终端 InputImage 没有深度图数据` / 3) `输入深度图无法换算为点云：<FRangeImage 给出的原因>` /
4) `ColorImage 与深度图尺寸不一致（%d×%d ≠ %d×%d）` / 5) `输入深度图换算后点云为空` /
6) `输入终端 InputCloud 没有点云数据`（新增）/ 7) `缺少输入：InputImage（深度图）或 InputCloud（点云）均未连接`（新增）。
`ColorImage` 尺寸校验**只在 `InputImage` 路径**做（`InputCloud` 路径无像素尺寸，不校验不参与）。
「两键都在」的判定依据是 `in` 里有该键且带值（宿主只为「有连线且上游产出值」的输入写键，`TaskItem.cpp:190-211/407-419`），
所以单路工程与 14 两支路都不受影响；面板 `fetchMainInputCloud` 的回落只为预览取值，不重复判同时连接。

### 2.4 文件所有权（互斥，禁止跨线改文件）

| 路径 | 唯一负责人 |
|---|---|
| `FrameToolRegistry/FrameToolPlugin.h`、`FramePointTools/**`（含 `CMakeLists.txt`） | **Dev A** |
| `FramePointToolsUI/**`（含 `CMakeLists.txt`、`.ui`） | **Dev B** |
| `App/Examples/**`、`README.md`、`doc/**`、`VisionFrame/Graph/TaskGraph.cpp` | **Dev C** |
| `tests/**` | 本批不改（只跑，见 §5） |

> 需要别人文件的改动：发消息让对方改，自己不动手。构建目录 `build/Release` 是共享的：**同一时刻只允许一位开发构建**
> （MSBuild 会抢同一输出目录）；约定"谁改完谁构建"，构建前 `env -u https_proxy -u http_proxy -u HTTPS_PROXY -u HTTP_PROXY`。

---

## 3. 依赖关系图

```
U-001(Batch0, A: 头+骨架+版本+CMake)
   ├─► U-002(A: 5 主工具终端/execute)
   │        └─► U-003(A: PointCloudToRangeTool 实现) ─┐
   │        └─► U-004(A: DepthImageSourceTool 实现) ──┤
   ├─► U-005(B: 面板适配：终端名/预览/记录下拉/格式化)    ├─► U-011(Batch2 集成收口, A)
   │        └─► U-006(B: 新工具参数页 + 编辑器注册 + UI CMake) ─┤
   ├─► U-007(C: generate_examples.py 深度 PNG + 可见面云)      │
   │        └─► U-008(C: 07/08/09 改名+插转换、新增 14、README)┤
   ├─► U-009(C: 契约/进度/需求文档同步)                        │
   └─► U-010(C: TaskGraph 路径键 depthPath/colorPath) ─────────┘
```

---

## 4. 任务卡

### 【U-001】Batch 0 · 接口冻结与骨架（Dev A · Batch 0 · 依赖：无）

- **目标**：把两个新工具的**头文件签名**、`CloudUtil` 适配签名、插件契约版本一次冻结并挂进构建，让 U-002~U-010 能并行编译自测。
- **输入**：本文 §2；`FramePointTools/CloudUtil.h/.cpp`、`DepthToCloudTool.*`（同构参考）、`CloudToHeightTool.*`（转换类参考）、`FramePointTools/CMakeLists.txt`、`FrameToolRegistry/FrameToolPlugin.h`、`FarmeToolBase/RangeImage.h`。
- **接口契约与冻结项**：§2.2 两个新工具的类名/终端/JSON 键/注册宏；§2.3 `CloudUtil` 三个函数；`VF_PLUGIN_API_VERSION 9→10`。
- **改动文件**：`FrameToolRegistry/FrameToolPlugin.h`（1 行版本）；`FramePointTools/CloudUtil.h/.cpp`（追加 3 个函数声明 + 最小实现，`inputCloudFromRange` 的完整错误文案在 U-002 收口）；**新建** `FramePointTools/PointCloudToRangeTool.h/.cpp`、`FramePointTools/DepthImageSourceTool.h/.cpp`；`FramePointTools/CMakeLists.txt`（源列表 + `_fp_point_headers` + `FPT_PUBLIC_HEADERS` 同步）。
- **实现要点**：头文件写全（枚举/参数字段/内联访问器/`GetTerminals`/`SaveParamsToJson`/`LoadParamsFromJson`/`execute` 声明 + 类头注释按 VP 字段说明）；两个 `.cpp` 先给出可编译骨架（`execute` 返回 `ToolError` 并写 `m_lastError = "未实现"`），U-003/U-004 填实现；`PointCloudToolBase` 提供 `m_lastError/LastError()`，新工具继承它；`fromPointCloud` 会 `*this = FRangeImage()` 重置对象，`zScale/zOffset` 必须在调用后写（写进 `.cpp` 注释）。
- **自测方法**：见 §5.1 全量构建 + `dumpbin` 依赖；`grep -n "VF_PLUGIN_API_VERSION" FrameToolRegistry/FrameToolPlugin.h` 应为 10；`ls Include/include/{PointCloudToRangeTool,DepthImageSourceTool}.h` 应存在。
- **验收标准**：全量 Release 0 error；两个新 typeId 出现在 `logs/` 启动日志 `tools: [...]` 列表；`FramePointTools.dll` 依赖仍无 `Qt5Gui/Qt5Widgets/vtk*`；`Include/include` 同步到位（POST_BUILD 拷贝）。
- **不在范围**：任何算法实现（U-003/U-004）；`doc/plugin-contract.md` 正文（U-009）。

### 【U-002】5 主工具：终端改名 + RangeImage 输入适配（Dev A · Batch 1 · 依赖：U-001）

- **目标**：5 个主工具的终端/输出键切到 VP 口径，输入统一走 `InputImage`(RangeImage) → 点云。
- **输入**：§2.1、§2.3；`PointCloudPlaneFitTool/Height/Volume/Section/Registration` 的 `.h/.cpp`（重点 `GetTerminals` 与 `execute` 取输入段：PlaneFit.cpp:48/101、Height.cpp:31/95、Volume.cpp:22/74、Section.cpp:131/208、Registration.cpp:147/254）。
- **接口契约与冻结项**：§2.1 全表（含 2027-01-03 双输入修订）；错误文案 §2.3（7 条）；`ColorImage` 只做尺寸校验（本批不参与计算，且只在 `InputImage` 路径）；`BasePlane` 仍必填不变。
- **改动文件**：上述 5 工具的 `.cpp`（`GetTerminals`/`execute`/`SaveParamsToJson` 的 `out` 键）+ 5 个 `.h`（仅类头注释里的终端说明，不动参数成员）。
- **实现要点**：① `GetTerminals` 按 §2.1 顺序声明；② `execute` 开头原 `in.find("Input")` 段整体换成
  `FPointCloudPtr src; std::string err; if (!cloudutil::inputCloudFromRange(in, &src, &err)) { m_lastError = err; return ToolResult::ToolError; }`；
  ③ 高度/体积在写完所有输出后组装 `out["Result"] = ResultJson(...)`（`FJsonObject` + `FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString()`，字符串值用 `FString(...)` 包一层，与 `SaveParamsToJson` 用法一致）；④ 截面 `out["Profile"]`→`out["OutputProfile"]`；⑤ PatMax 在既有成功分支补 `out["TrainImage"]`/`out["TrainRegion"]`（`trainSrc` 与 `m_trainBox` 在作用域内已可用）；⑥ `trainFromInput=true` 时 `rawInput` 可能是深度图换算出的点云、也可能是 `InputCloud` 直连的点云，行为不变，注释里写明；
  ⑦ **（2027-01-03 收入）** 5 个 `GetTerminals` 在 `InputImage` 之后、`ColorImage` 之前插 `InputCloud`(PointCloud，`optional=true, visibleByDefault=true`)；
   `execute` 侧不改（仍单点调 `inputCloudFromRange`），由 `CloudUtil.cpp` 内按 §2.2/§2.3 实现**四分支**：
   **两键都在 → 先报 §2.3 #1**（`InputImage 与 InputCloud 同时连接，请只连接一路`）、只有 `InputImage`、只有 `InputCloud`、两者皆无（#7）。
   该判定必须写在 `InputImage` 分支**之前**，否则永远不命中。
- **自测方法**：见 §5.1 构建；`grep -rn "\"NumUsedPixels\"\|\"Profile\"\|in.find(\"Input\")" FramePointTools/PointCloud{PlaneFit,Height,Volume,Section,Registration}Tool.cpp` 应无输出（Section 的 `InputProfile` 不算命中）；headless 跑 07/08/09（U-008 落盘后）看 `App/Examples/out/*.png`。
- **验收标准**：0 error；改名的 8 条边在示例里已同步（与 U-008 对齐）；`Result` JSON 可用 `python -c "import json;..."` 解析（GUI 终端页或临时 headless 打印均可）；未标定/缺 `InputImage`/`ColorImage` 尺寸不符三种错例返回 `ToolError` 且日志带 §2.3 文案。
- **不在范围**：图形契约、参数键、`PROFILE` 区域语义、任何像素域算法优化（留后续）。

### 【U-003】`PointCloudToRangeTool` 基础版实现（Dev A · Batch 1 · 依赖：U-001）

- **目标**：点云 → `FRangeImage`（ScaleOffset 栅格、同像素 MinZ、全显式尺度）；**定位改为「点云转深度图转换器」**（14 示例对照路 + P1-02 使用）——不是 5 主工具点云输入的唯一通路（点云可直连 `InputCloud`，见 §0.3 双输入裁定）。
- **输入**：§2.2；`FarmeToolBase/RangeImage.h`（`fromPointCloud`/`Options` 已实现并已单测）；`CloudToHeightTool.cpp`（参数/终端写法参考）。
- **接口契约与冻结项**：§2.2 终端与 JSON 键；**不做隐式尺度推断**（`xScale/yScale==0` 直接报错）；`width/height<=0` 表示按投影上界自动推导；输出顺序 `OutputImage,Width,Height,ValidPixels`。
- **改动文件**：`FramePointTools/PointCloudToRangeTool.cpp`（`execute`/`SaveParamsToJson`/`LoadParamsFromJson`），`.h` 若需补内联访问器可改（属 Dev A）。
- **实现要点**：取 `Input`(PointCloud)；`FRangeImage::Options o{...}` 填 `width/height/xScale/yScale/xOffset/yOffset/invalidRaw/coordinateSpace`（`conflict` 保持默认 `MinZ`）；调 `fromPointCloud(*cloud, o)`；**随后**写 `img.zScale = m_zScale; img.zOffset = m_zOffset;`（`fromPointCloud` 开头会整体重置对象）；`img.empty()` → `ToolError`（文案：`点云投影后深度图为空（检查 xScale/yScale 与点云坐标范围）`）；写 `OutputImage` + `Width/Height/ValidPixels`（`ValidPixels` = 非 NaN 像素数）。注释说明"同像素取最小 Z 是相机视线最近可见面，故障/重叠点由调用方用更细栅格规避"。
- **自测方法**：headless 14 示例（对照路的 `cvtA`/`cvtB` 节点）看 `out/14_cloud_*.png` 与「Format 结果」；临时把 `xScale` 设 0 跑一次，日志应出现报错文案。
- **验收标准**（2027-01-03 修订，替代原「07 `ValidPixels≈34122`」一条）：14 对照路 `step_plate_visible.xyz`(25921 点) 经 `xScale=yScale=1.25e-3, xOffset=yOffset=-0.1` 得 `Width=Height=161`、`ValidPixels=25921`；`part_visible.xyz` 锚点已随 R4 删除（历史实测 110×71/2618，见 U-007 交付记录），14 支路 B 改用 `part_moved.xyz`(8862 点) 经 `5e-5/-0.06` 转换：**工具实测（终端原值）`2728×1748`、`ValidPixels=8459`**。历史注记：生成器栅格化内存数组时与工具差 4~338 像素（save_xyz 的 %.6f µm 舍入改变边界 MinZ 竞争赢家，评审 P2① 发现）；P2① 后生成器改用落盘文本读回栅格化，PNG 有效像素与工具实测**完全相等（8459=8459）**，两路真正逐点同源；`xScale=0` 报错。
- **不在范围**：FarthestZ/MeanZ 参数、Pinhole 投影、从深度图反查、写盘。

### 【U-004】`DepthImageSourceTool` 最小版实现（Dev A · Batch 1 · 依赖：U-001）

- **目标**：把 16U/32F 单通道 PNG 读成 `FRangeImage`（全显式参数、不静默猜），并可选带出对齐彩色图。
- **输入**：§2.2；`doc/range-image-format.md` §2/§5；`ImageSourceTool.cpp`（读图/参数写法参考）。
- **接口契约与冻结项**：参数键与终端同 §2.2；`model` 枚举 `0=ScaleOffset,1=Pinhole`；8U/16U 必须有 `zScale!=0`；ScaleOffset 必须有 `xScale&&yScale`，Pinhole 必须有 `fx&&fy`，否则 `ToolError`（`深度图未填写尺度/内参（本工具不做隐式推断）`）；`colorPath` 非空才声明 `ColorImage` 输出。
- **改动文件**：`FramePointTools/DepthImageSourceTool.cpp`、`.h`（内联访问器 + `GetTerminals` 声明）。
- **实现要点**：`cv::imread(path, cv::IMREAD_UNCHANGED)`（16 位必须走 `UNCHANGED`）；分支：`CV_32F`→`depth=值`(NaN 保留)、`CV_16U/CV_8U`→`raw==invalidRaw ? NaN : raw*zScale+zOffset`；其它类型/多通道 → `ToolError`；`frameId` 每次成功读取自增；`timestamp` 本批置 0（P1-06 与 sidecar 一起做）；彩色图 `cv::imread(colorPath, cv::IMREAD_COLOR)`，失败或尺寸不符 → `ToolError`（文案同 §2.3 尺寸格式）；`ValidPixels` 输出。`GetTerminals` **只依赖已加载参数**（契约 §7.3.6），面板改 `colorPath` 后必须 `notifyPortsChanged()`（U-006 负责调）。
- **自测方法**：headless 14 示例；把 `depthPath` 指向彩色 JPG 跑一次应报错。
- **验收标准**：14 示例深度支路跑通且 `ValidPixels` 与 PNG 有效像素数一致；`colorPath` 为空时 `GetTerminals` 不含 `ColorImage`，非空时含；未标定（xScale=0）返回 `ToolError`。
- **不在范围**：sidecar、TIFF、自动配对、多帧序列、2D/3D 显示（P1-05/P1-06）。

### 【U-005】面板适配：终端名 / 记录下拉 / 结果页 / 深度图预览（Dev B · Batch 1 · 依赖：可立即开工）

- **目标**：5 主工具面板在改名后仍然"能用、能看"，且不把深度图显示做重（重活留 P1-05）。
- **输入**：§2.1；`FramePointToolsUI/PointCloudToolWidget.cpp`（硬编码点：`1378`、`1847`、`1878` 三处 `"Input"`；`refreshRecordCombo` 的 `PinType` 过滤；`refreshResultPreview` 的 `"Output"` 优先逻辑；`3915/3917`）。
- **接口契约与冻结项**：只 include 工具头 + `FarmeToolBase/RangeImage.h`（`toPointCloud` 是 inline，**不得链接 FramePointTools.dll**）；不新增跨程序集调用。
- **改动文件**：`FramePointToolsUI/PointCloudToolWidget.cpp`（+ `.h` 若加私有 helper）。
- **实现要点**：① 三处 `fetchInput("Input", …)` 改 `InputImage`，并在拿到 `FRangeImagePtr` 时用 `img->toPointCloud(&cloud)`（inline）取点云再算包围盒/中心；② `refreshRecordCombo` 的 `PinType` 过滤加入 `PinType::RangeImage`（`isCloud` 标志扩成三态：cloud / image / range）；③ `updateDisplay`：选中 RangeImage 记录时 `toPointCloud()` 后送 `m_cloudView`，未标定时在状态条提示（不崩、不空窗体）；④ `refreshResultPreview` 的输入兜底 pass 也接受 `RangeImage`（同法转云）；⑤ `regFormatValue` 增加 `FRangeImagePtr` 分支：`"%1×%2 深度图 · 有效 %3"`（未标定追加 `" · 未标定"`）；⑥ 结果页/终端页表格本来按 `GetTerminals()` 驱动，无需改名；`refreshRegistrationResult`（`PoseX/Score/Accepted`）不动。
   **（2027-01-03 收入）** 取输入已落地为 `fetchMainInputCloud`（`InputImage` 优先 → 回落 `InputCloud`，`PointCloudToolWidget.cpp:375`），**保留不回退**——该回落只用于面板预览/采样点/原点/训练（面板可能两路都探）；
   工具侧按 §2.3 是**互斥**口径（两路同时连接 → `ToolError` + `InputImage 与 InputCloud 同时连接，请只连接一路`），二者不再等价，面板不必跟着改。
- **自测方法**：GUI 打开 07/09 工程，双击平面估计器节点：显示窗口应能看到点云（来自 `InputImage`）、结果页能列出 `UsedPixels`/`Result`、终端页显示深度图摘要。
- **验收标准**：`grep -n 'fetchInput("Input"' FramePointToolsUI/PointCloudToolWidget.cpp` 无输出；07/08/09 GUI 打开无空白显示窗口、无崩溃；`Result` 在结果页可见且 `Result` 行文本为合法 JSON。
- **不在范围**：深度图 2D 灰/伪彩、对齐彩色叠加、伪彩色带（P1-05）；`ui` 工程布局。

### 【U-006】两个新工具的参数页 + 编辑器注册 + UI 构建（Dev B · Batch 1 · 依赖：U-005 同文件，顺序做）

- **目标**：`PointCloudToRangeTool` / `DepthImageSourceTool` 在面板里可编辑、可执行，并随 `colorPath` 变化触发终端重建。
- **输入**：§2.2 参数键；`PointCloudToolWidget.cpp` 的 `Kind` 枚举/`kindOf`/`buildDynamicPages`/`setupPages`/`dynamic form` 机制（`fsD/fsI/fsC/fsS/makeFormPage`）、`3959~3985` 编辑器注册块。
- **接口契约与冻结项**：参数键必须与 §2.2 **逐字一致**（否则 `.vfproj` 读写不上）；新 `Kind`：`RangeConvert`、`DepthSource`。
- **改动文件**：`FramePointToolsUI/PointCloudToolWidget.cpp/.h`、`FramePointToolsUI/CMakeLists.txt`（如需新增 include/源文件）。
- **实现要点**：`kindOf` 加两条；`setupPages` 给两个 Kind 各自 `makeFormPage([...])`（点云转深度图：xScale/yScale/xOffset/yOffset 双精度 + zScale/zOffset/invalidRaw/coordinateSpace/width/height；深度图读取：depthPath/colorPath 用路径控件 + `model` 下拉 + 两组尺度 + 内参 + invalidRaw + coordinateSpace，按 `model` 联动 enable）；`loadFromTool`/`applyFromWidgets` 接上新字段；注册块追加
  `vfplugin::addToolEditor<PointCloudToRangeTool, PointCloudToolWidget>("PointCloudToRangeTool")` 与 `addToolEditor<DepthImageSourceTool, PointCloudToolWidget>("DepthImageSourceTool")`；
  深度图读取页在 `colorPath` 变化后调用 `notifyPortsChanged()`（契约 §5.1/§7.3.6）。
- **自测方法**：GUI 新建工程放这两个工具 → 改 `colorPath` 保存 `.vfproj` → 文本里应出现 `colorPath` 且节点终端配置被重建；双击能打开面板、点「运行」不崩。
- **验收标准**：两个新 typeId 在 GUI 日志 `ui plugins loaded: K, editors: J` 计数 +2；`.vfproj` 往返（保存→重开）参数不丢；`notifyPortsChanged` 生效（改 `colorPath` 后节点终端集合变化）。
- **不在范围**：RangeImage 的 2D/3D 专用显示（P1-05）、参数页视觉统一（P1-07）。

### 【U-007】`generate_examples.py`：深度 PNG 与可见面点云（Dev C · Batch 1 · 依赖：无，可立即开工）

- **目标**：为示例提供"同场景同栅格"的 16 位深度 PNG（+ 对齐彩图）与可见面点云，供 14 示例做双路对照。
- **输入**：现 `App/Examples/data3d/generate_examples.py`（网格 `H=1.25e-3`、`JITTER/NOISE` 常量、`save_xyz`）。
- **接口契约与冻结项**：网格 `H=1.25mm`；**`zScale=2e-5`（20 µm/LSB）、`zOffset=0`、`invalidRaw=65535`**；无点像素写 `65535`；16 位单通道 PNG；彩色图为 8 位 BGR；文件名与目录固定为 `App/Examples/data3d/{step_plate_depth.png, step_plate_color.png, step_plate_visible.xyz, part_depth.png, part_color.png}`（2027-01-03 R4 修订：不再生成 `part_visible.xyz`/`part_template_visible.xyz`，14 支路 B 改用完整点云，part 深度图按转换器同口径（同像素取 z 最小、5e-5 细栅格，方案①）生成）；只依赖标准库 + numpy（**PNG 用 `zlib`+`struct` 手写，不引入 PIL**）。
- **改动文件**：`App/Examples/data3d/generate_examples.py`（新增函数与 `main()` 调用）；生成的数据文件随提交。
- **实现要点**：`visible_surface(pts, ...)`：按 `u=round((x-x0)/H)`, `v=round((y-y0)/H)` 取**每像素最大 Z**（= 相机在 +Z 侧看到的顶面）；`step_plate_*` 由 `make_plane_with_box` 场景生成（`x0=y0=-0.1`，宽高 161×161）；`part_*` 由 `part_moved` 生成（`x0=y0=-0.06`、`xScale=yScale=5e-5`，与转换器同口径取每像素最小 Z，宽高按投影上界推导并 `print` 出来）；彩图按高度做简单灰度/彩色编码即可（只为验证"对齐彩色"读取，必须是 161×161 / 同宽高的 8 位图）。脚本必须可重复运行、确定性（固定种子）。
- **自测方法**：`python App/Examples/data3d/generate_examples.py` 两次 → `git status` 无差异；`python -c` 读回 PNG 校验尺寸/位深（或用 `file` 命令）。
- **验收标准**：`step_plate_depth.png` 161×161 16 位；`step_plate_visible.xyz` = 25921 点（161×161 全有效）；`part_depth.png` 宽高与打印值一致（R4 后不再生成 `part_visible.xyz`，见 U-008 R4 交付记录）；已有 11 个 `.xyz` 文件字节不变（`git diff --stat` 只增不改）。
- **不在范围**：sidecar JSON、TIFF、`images/` 下 8 位深度图。

### 【U-008】示例工程：07/08/09 改名（点云直连 `InputCloud`）+ 新增 14 双支路（Dev C · Batch 1 · 依赖：U-007）

- **目标**：全部示例按新终端名可跑，并给出一条"深度图驱动"示例覆盖 5 主工具 + 双路对照。
- **输入**：§2.1/§2.2；`App/Examples/03_3D点云检测/07,08,09,10,06`；`App/Examples/README.md`；根 `README.md`。
- **接口契约与冻结项**（2027-01-03 按 `doc/p1-03-contract-addendum.md` 修订）：受影响边共 8 条（已核对）：`07` e2/e3/e4/e6、`08` e6、`09` e1 的 `toPin: Input`→**`InputCloud`**（点云直连，不插转换节点、不写细栅格），`07` f3c/f4b 的 `fromPin: NumUsedPixels`→`UsedPixels`；`06`/`10` **不含 5 主工具，不得改**（`10` 的 `Input` 属 `PointCloudTransformTool` 等，保持）。
- **改动文件**：`07_平面高度体积量测.vfproj`、`08_几何体与截面拟合.vfproj`、`09_3D模板匹配与比对.vfproj`、**新建** `14_深度图驱动3D检测.vfproj`、`App/Examples/README.md`、根 `README.md`（"十三个"→"十四个"）。
- **实现要点**（2027-01-03 修订：**不插转换节点、不写细栅格**，点云直连 `InputCloud`）：
  ① 07/08/09 的 8 条受影响边只改终端名（`toPin: Input`→`InputCloud`、`fromPin: NumUsedPixels`→`UsedPixels`），
  点云源/分割输出等 `fromNode`/`fromPin` 一律不动——`InputCloud` 语义就是改名前的 `Input`（给什么点云算什么，不投影、不栅格），
  因此 07/08/09 的基线逐值保持原值。`PointCloudToRangeTool` 只出现在 14 的对照路（批内唯一使用转换工具的示例）。
  ~~（原方案：插 `cvt1/cvt2/cvt3/cvtsec/cvtreg` + `xScale 1e-4/5e-5/1e-4` 细栅格——已作废，见 `doc/p1-03-contract-addendum.md` §1）~~
  ② 新增 `14_深度图驱动3D检测.vfproj`（`03_3D点云检测/`）：两支路一律进 `InputImage`（验证深度图输入与转换工具）。支路 A 台阶板 —— `DepthImageSourceTool`（`depthPath:Examples/data3d/step_plate_depth.png`、`colorPath:Examples/data3d/step_plate_color.png`、`model:0`、`xScale=yScale:1.25e-3`、`xOffset=yOffset:-0.1`、`zScale:2e-5`、`invalidRaw:65535`）→ 平面估计器（`fitMethod=1,regionShape=0`）→ 高度(基准面=Plane,`planeSide=1`)、体积(`minimumHeightThreshold=0.001`)、横截面（`profileCenterX=0,profileCenterY=0,profileSideXLength=0.2,profileSideYLength=0.01,profileRotation=0,operators=[ExtractLineSegment1,ExtractPoint1]`）；**对照路**：`PointCloudSourceTool(step_plate_visible.xyz)` → `PointCloudToRangeTool`（与上面**同栅格** `1.25e-3/-0.1`）→ 同样 4 个工具。支路 B PatMax —— `DepthImageSourceTool(part_depth.png/part_color.png)` → `PointCloudRegistrationTool`，**对照路** `PointCloudSourceTool(part_moved.xyz 完整点云)` → `PointCloudToRangeTool` → `PointCloudRegistrationTool`。（2027-01-03 R4 修订：PatMax 在可见面数据上命中 0%，两路弃用可见面口径——数据源/模板换 `part_moved.xyz`/`part_template.xyz`，模板与运行参数整组取 09 成熟参数，对照路转换用细栅格 `xScale=yScale=5e-5`、`xOffset=yOffset=-0.06`、`zScale=2e-5`。）两路结果各接 `FormatTool`+`ImageSaveTool` 到 `Examples/out/14_depth_*.png` 与 `out/14_cloud_*.png`，PatMax 输出点云 `PointCloudSaveTool` → `Examples/out/14_patmax_cloud.pcd`。路径全部写相对软件目录的写法。
  ③ `README.md` 表格补 14 行；`07/08/09` 基线**按原值保留**（改判据后应逐值不变），14 的数值由 U-011 实测回填（先写占位不写错数）。
- **自测方法**：§5.2 headless 逐个跑 07/08/09/14，看 `App/Examples/out/` 产物与文本图数值。
- **验收标准**：`grep -c '"fromPin": "NumUsedPixels"\|"fromPin": "Profile"' App/Examples/**/*.vfproj` 为 0；5 主工具的 `toPin ∈ {InputImage, InputCloud}`，且 **07/08/09 全为 `InputCloud`、14 全为 `InputImage`**；14 工程两路都跑通、`out/` 产物齐全；支路 B（PatMax）已按 §6-R4 裁定落地（弃用可见面数据），判据为**连跑 3 次**：**硬门禁 = score 全 1.000 + 平移差 ≤1.5 mm**，09 与 14 的 Rz 均 ∈ [17°,23°]（终裁，见 §5.3）。
- **不在范围**：11/12/13 等 2D/流程示例、`data3d/*.xyz` 原有文件的几何改动。
- **交付记录（Dev C，2027-01-02）**：`07` e2/e3/e4/e6 → `InputCloud`、`f3c/f4b` → `UsedPixels`；`08` e6 → `InputCloud`；`09` e1 → `InputCloud`（与 HEAD 相比正好 8 行差异）；`14_深度图驱动3D检测.vfproj` 37 节点 / **61 边**（支路 A 4 工具 ×2 路 + 支路 B PatMax ×2 路；`fmtAd0/fmtAc0` 于 2027-01-03 各补 1 条 `PlaneOffset` 边）;`App/Examples/README.md`、根 `README.md` 已更新（十四示例 / 55 工具 + 新增 3D 数据表行）。
- **交付记录（Dev C，2027-01-03 R4）**：支路 B 落地裁定——`srcB` 数据源 `part_visible.xyz`→`part_moved.xyz`（完整点云）、`cvtB` 栅格 `1.25e-3`→`5e-5`（`xOffset/yOffset` 保持 -0.06）、`regBd/regBc` 模板→`part_template.xyz` 且参数整组抄 09；生成器删 `part_visible.xyz`/`part_template_visible.xyz` 落盘并删除两个数据文件（step_plate 可见面保留，支路 A 不动）；README/根 README/doc 同步新验收口径。
  **方案①追加（同日）**：part 深度图改由生成器按转换器**同口径**生成（同像素取 z 最小、`xScale=yScale=5e-5`、原点 -0.06，float32 坐标 + `lround` 语义复刻），`dsB` 栅格同步改 `5e-5`；`part_depth.png/part_color.png` 变为 2728×1748（有效 8463）。临时接 `cvtB.Width/Height/ValidPixels` 出图仲裁：工具实测 **2728×1748 / 8459**（与脚本差 4 个 float32 边界点，取整路径差异非 bug），仲裁后临时节点已还原（37 节点/61 边不变）。**P2①追加（同日，评审通过后）**：评审重放发现栅格化输入是内存数组、工具栅格化的是磁盘 %.6f 文本（µm 舍入参与 MinZ 竞争，假同源）——生成器 part 场景改为落盘文本读回（loadtxt→float32，与 CloudIO strtof 同路径）再栅格化，PNG 有效像素 8463→**8459**，与工具实测完全相等；重验 3 次：score 全 1.000、平移差 0.85 mm、Bd Rz 稳态微移 21.1301→**21.1444**（差 1.14°≤1.2°）、Bc 19.3852 不变。（后注：该 ≤1.2° 点值判据已被终裁取代为 Rz ∈ [17°,23°]——后续实测证实 Rz 多盆地散布 ±3° 属 PatMax 固有，Bc 后续轮次也落到 21.97，见 §5.3 终裁块。）

### 【U-009】契约与进度文档同步（Dev C · Batch 1 · 依赖：无）

- **目标**：契约 v10 与三份项目文档的记账不留尾巴。
- **输入**：§0 全部；`doc/plugin-contract.md`（头部变更记录 + §4.2 + §5 + §5.2）、`doc/update-plan-vtk-record.md`（阶段 5 进度节 275~302、阶段 5B 303~312）、`doc/prd-update-remaining.md`（P1-03 / A14）、`doc/progress-handoff.md`。
- **改动文件**：上述 4 份文档（**不含** `App/Examples/README.md`，那是 U-008）。
- **实现要点**：`plugin-contract.md`：头部加"**v10 变更**"（终端改名表、`InputImage`(RangeImage) 主输入、`ColorImage` 可选输入、`Result`/`TrainImage`/`TrainRegion` 记录键、`PointCloudToRangeTool`/`DepthImageSourceTool` 两个新工具、RangeImage 由"仅数据结构"改为"5 主工具实际输入"）；§4.2 数据流补 RangeImage → 点云边界适配约定；§5.2 记录契约补 `Result` 与 PatMax `Train*` 键说明（usage 由运行模式决定）。`update-plan`：阶段 5 进度节末追加"P1-03 结案"，把 §2.6 对照表里 `CombinedGraphics` 之外的差异逐项标"已改/仍缺（CombinedGraphics 留 P0-11 尾巴）"；阶段 5B 进度写明"深度图落地范围 vs 仍缺（FarthestZ/MeanZ、RangeToPointCloud、DepthToCloud 改造、sidecar、显示）"。`prd`：P1-03 状态与 A14 勾选（数值待 U-011 回填，先写口径）。`progress-handoff`：§0 契约版本 v10、§2 表格 P1-03 行移出未完成/标注完成、§1 表加本批。
- **自测方法**：通读四份文件的一致性（版本号/终端名/数字互相不打架）。
- **验收标准**：`grep -n "VF_PLUGIN_API_VERSION = 9" doc/*.md` 为 0（**按「除 `doc/p1-03-task-cards.md` 外」计**：该文件第 244/335 行的 grep 命令原文会自命中）；四份文档都提到 `InputImage`/`Result`/v10；阶段 5B 进度明确列出本批**未做**项。
- **增补（2027-01-03）**：合并 `doc/p1-03-contract-addendum.md` §4（`plugin-contract.md` 4 处旧措辞）与 §5（其余文档），清掉「点云必须经转换节点」的旧措辞——`InputCloud` 直连入口要写进 v10 变更、§4.2.1（6 条文案 + 双输入解析优先级）、§5 连接规则第 7 条与 §5.2 说明。
- **不在范围**：`doc/3d-tools-plan.md` / `graphics-plan.md`（P2-05）。

### 【U-010】宿主路径键 `depthPath`/`colorPath`（Dev C · Batch 1 · 依赖：无）

- **目标**：示例里的相对路径能按软件目录解析（否则 14 找不到深度图）。
- **输入**：`VisionFrame/Graph/TaskGraph.cpp:14 kPathParamKeys[]`（现含 `trainVisionDataPath`）。
- **改动文件**：`VisionFrame/Graph/TaskGraph.cpp`（数组加 `"depthPath"`, `"colorPath"`）。
- **实现要点**：只加两个字符串键；不动 `convertPathParams` 逻辑；`doc/plugin-contract.md` §10 的路径键清单同步由 U-009 一并补（同一槽位，别漏）。
- **自测方法**：`build/Release/tests/PortConfigTest.exe`（该目标编译 `TaskGraph.cpp`）仍 34 项全过；headless 跑 14，日志无"文件不存在"报错。
- **验收标准**：PortConfigTest 34 项全过；打开 14 工程后 `depthPath` 为绝对路径、保存后回到相对写法。
- **不在范围**：其它工具路径键、`AppPath.h`。

### 【U-011】Batch 2 · 集成收口与全量门禁（Dev A 主，B/C 提供数据 · Batch 2 · 依赖：U-002~U-010）

- **目标**：一次性跑完 §5 全部门禁，实测并回填基线，产出可评审/可验收的证据。
- **输入**：Batch 1 全部产出；§5 命令清单。
- **动作**：① 按 §5.1 全量构建（`--clean-first` 一次，避免头文件改动漏编）；② 跑 `RangeImageTest`/`PortConfigTest`；③ headless 依次跑 06/07/08/09/10/14（含 2D 代表 05 作反向回归）；④ 实测基线填入 §5.3 表并让 Dev C 回填 README（消息通知，Dev C 改文件）；**07/08/09 按原基线原值判定**（双输入口径，不经栅格），**14 两支路必须实跑并留 `out/14_*`**（深度图路径只由 14 覆盖，不得靠 07/08/09 代证）；
   **按 §5.3 取证口径出数**：A 路（平面/高度/体积/截面）把相关 `FormatTool` 的 `decimals` 临时提到 ≥7 位（或读终端原值）后比对
   （或复制到 `build/tmp_u011/` 改 decimals 的临时副本，交付版不改）；**B 路（PatMax）每路连跑 3 次取区间再比区间**
   ——预算上等于 14 至少跑 **7 遍**（A 路 1 遍 + B 路 2×3 遍），别留到最后才排；报数时标明所用 decimals 与运行次数；
  ⑤ 依赖红线与旧名残留 grep；⑥ `git checkout -- Include/lib/` 还原二进制噪音，检查 `git status` 无 `.vscode`。
- **自测方法**：§5.1/§5.2 全部命令逐条执行并贴结果。
- **验收标准**：§5 的"Batch gate"全部满足；基线表无空项；`doc/` 与 `App/Examples/README.md` 数字与实测一致；A14 报数须满足 §5.3 取证口径（A 路 decimals ≥7 或终端原值、B 路区间比区间、禁字节比对，并标明 decimals / 运行次数）。
- **不在范围**：P1-02/P1-05/P1-06 的任何内容。

---

## 5. 验收与门禁（每张卡 DoD 的公共部分 + 批次闸门）

### 5.1 构建与单测（所有人，提交前必跑）

```bash
# 全量 Release（构建前必须清代理，否则 MSB6001）
env -u https_proxy -u http_proxy -u HTTPS_PROXY -u HTTP_PROXY \
  "D:/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe" \
  --build build/Release --config Release --parallel          # 全量收口时追加 --clean-first
build/Release/tests/RangeImageTest.exe                      # 期望：33 项 check 全过
build/Release/tests/PortConfigTest.exe                      # 期望：34 项全过
dumpbin /dependents App/Bin/plugins/FramePointTools.dll | grep -iE "Qt5Gui|Qt5Widgets|vtk"
dumpbin /dependents App/Bin/plugins/FrameImageTools.dll | grep -iE "Qt5Gui|Qt5Widgets|vtk"   # 均应无输出
# dumpbin 不在 PATH 时用等价的二进制 grep：
grep -c -a "Qt5Widgets" App/Bin/plugins/FramePointTools.dll    # 期望 0
```

### 5.2 headless 示例与产物

```bash
App/VisionFrame.exe --headless "App/Examples/03_3D点云检测/07_平面高度体积量测.vfproj"   # 同理 06/08/09/10/14
# 进程常驻：等 out/ 产物尺寸稳定后 taskkill //F //IM VisionFrame.exe
ls -l App/Examples/out/                 # 07/08/09 原产物齐全；14_depth_*.png / 14_cloud_*.png / 14_patmax_cloud.pcd
# 日志：App/logs/ 最新一份（看插件加载数、tool plugins loaded / ui plugins loaded / ui plugin skipped）
```

- 数值以 `out/*.png`（FormatTool 渲染的 ASCII 文本图）为准；GUI 可在「终端」页读全值（含 `Result` JSON）。
- **PatMax 随机性**：FPFH 随机采样，同工程连跑 3~5 次，记录 `Rz` 与位姿的**区间**而不是单值（历史复测 Rz 19.99~20.54°）。

### 5.3 基线对照表（U-011 实测回填，README 同步）

| 项 | 旧基线（点云直连） | 本批期望（双输入；07/08/09 直连 `InputCloud`，**基线=原值**） | 判据 |
|---|---|---|---|
| 07 平面 | `rms=0.00010`，NormalZ≈1 | 原值 | rms 偏差 ≤10%；NormalZ ≥0.9999 |
| 07 高度(全点云 h1) | `-0.0004 ~ 0.0304`，mean 0.0051 | 原值 | 各值偏差 ≤0.2 mm |
| 07 高度(台阶 h2) | `0.0022 ~ 0.0304`，`used=8201` | 原值（`UsedPixels`） | 偏差 ≤1% |
| 07 体积 | `v=0.000196`，`u=8201`，`c=34122` | 原值 | 相对差 ≤1% |
| 08 截面 | `rmse=0.00007`，`topU=0.0580` | 原值 | rmse 偏差 ≤20%（绝对值 ≤2e-5）、topU ≤0.5 mm |
| 09 位姿 | `(0.0298,-0.0103,0.0047)`，`Rz 20.0°±0.6°`，`score=1.0` | 原值 | score=1.0000、平移差 ≤1 mm、tz=0.0047、Rz ∈[17°,23°] 记录不逐值卡（终裁，见附录 §6:153） |
| 06/10/05 | 见 `App/Examples/README.md` | 不变（无 5 主工具参与） | 与 README 原值逐字一致 |
| **A14 双路一致性**（14 示例） | — | 见表下 | 阈值即验收线 |

> **2027-01-03 修订（双输入）**：07/08/09 走 `InputCloud` 直连点云（不经栅格），**不再有二次换算**，按上表原基线原值判定；
> 14 两支路都进 `InputImage`，按下面 A14 阈值判定，且 U-011 必须实跑 14 两支路并留 `out/14_*`（不得靠 07/08/09 代证深度图路径）。
>
> **A14 取证口径（2027-01-03 冻结）**：14 的 `FormatTool` `decimals` 只有 4/5/6 位（高度 0.1 mm、rms 10 µm 步长），
> 压不住 A14 阈值，所以 **交付版 14 的 `decimals` 不改**；U-011 复核时把 `fmtAd*`/`fmtAc*` 临时提到 **≥7 位**
> 或**直接读终端原值**比对，并在报数时标明所用 decimals，**不得**以 `out/*.png` 逐字节相同作为通过依据。
> 「偏移差 ≤0.2 mm」的取证口已补进 14：`fmtAd0/fmtAc0` 的格式串为 `rms={0} nz={1} off={2}`，`off` 接 `fit*.PlaneOffset`
> （`decimals` 保持 5 = 10 µm 步长，对 0.2 mm 判据有 20 级）。
>
> **A14 支路 B（PatMax）**：R4 实测 PatMax 在可见面数据上命中 0%（训练/运行都只有顶面点，FPFH 特征弱），
> **已裁定（2027-01-03）弃用可见面数据**：两路模板均为 `part_template.xyz`（09 成熟参数），对照路数据源改
> `part_moved.xyz` 完整点云 → `PointCloudToRangeTool`（细栅格 `xScale=yScale=5e-5`）→ `InputImage`；
> part 深度图由生成器按转换器**同口径**生成（同像素取 z 最小、`5e-5`/`-0.06`，方案①裁定），两路数据同源、只差 16 位 z 量化（≤10 µm）。
> 两路仍是独立节点、各自 FPFH 随机采样，**单次运行必然不同**，判据按**连跑 3 次区间比区间**：
> **终裁（判据终版，依据见附录，以架构师终版为准）**：**硬门禁 = score 全 1.000 + 平移差 ≤1.5 mm**；
> Rz 改区间判据 **∈ [17°,23°]**（09 与 14 同口径）——Rz 点值判据已证伪：FPFH 随机采样 + RANSAC 多盆地散布 ±3° 属 PatMax 固有特性
> （实测 09 三遍 Rz 17.5104/18.2721/20.9023，14B Bd 21.0586 / Bc 21.9667，平移差 1.02 mm，均落区间内；16 位 z 量化只是次要因素）；
> **不得**字节比对。
> 支路 A 的字节相同仅作辅证。

A14 双路（同场景同栅格：深度 PNG 路 vs 可见面点云路）阈值：平面法向夹角 ≤0.1°、rms 差 ≤5e-5 m、偏移差 ≤0.2 mm；
高度 min/max/mean 差 ≤0.2 mm、`UsedPixels` 相对差 ≤1%；体积相对差 ≤2%；截面 rmse 差 ≤5e-5 m、顶点差 ≤1 mm。
PatMax（支路 B，终裁）：连跑 3 次——**硬门禁 = score 全 1.000 + 平移差 ≤1.5 mm**；09 与 14 的 Rz 均判 **∈ [17°,23°]**（点值判据证伪：FPFH 随机采样 + RANSAC 多盆地散布 ±3° 属算法固有，16 位 z 量化只是次要因素；实测见上方终裁块）。

### 5.4 批次闸门（Batch gate / 评审 / 独立验收）

1. **Batch 0 gate**：§5.1 构建 0 error + 两个新 typeId 出现在日志 + §2.2 头文件签名可被 `FramePointToolsUI` include（Dev B 能编过自己的分支）。
2. **Batch 1 gate（每卡）**：该卡「验收标准」逐条可判定通过 + §5.1（至少构建 + 无新告警/报错）+ 无跨线改文件（`git status` 只含本卡清单内的路径）。
3. **Batch 2 gate（收口）**：§5.1 全绿 + §5.2 六个工程跑通、`out/` 产物齐全 + §5.3 表无空项且达判据 + `grep -rn "NumUsedPixels\|\"Profile\"" App/Examples` 为 0 + `doc/` 四份同步。
4. **独立评审（code-reviewer）要跑/看**：`git diff --stat` 核对文件所有权；`grep` 旧终端名残留；`CloudUtil.inputCloudFromRange` 的错误分支是否都有中文原因；`FRangeImage::fromPointCloud` 后写 `zScale` 的顺序；`GetTerminals` 是否只依赖参数（`colorPath`）；新工具头是否都进 `FPT_PUBLIC_HEADERS` 且 `Include/include` 有拷贝。
5. **独立验收（qa-verifier）要跑**：§5.1 + §5.2 全部命令、§5.3 抽查数值（至少 07/08/09/14）、`dumpbin` 两条红线、`Include/lib` 是否误入库、PatMax 连跑 3 次记录区间。

---

## 6. 风险与假设（返工点与回退办法）

| 编号 | 假设/风险 | 处置与验证 |
|---|---|---|
| R1 | **示例点云含遮挡面**（`plane_with_box` 的底板铺满台阶下方、侧壁与顶面同像素）→ 栅格投影会把遮挡点/竖壁丢弃，07 体积/高度基线会**大幅漂移**（实测 MinZ 1e-4 丢 6.3% 点、高度 mean 0.0051→0.0041；5e-5 仍漂 0.4 mm；3e-5 才达标但要 179 MB/帧） | **已关闭（2027-01-03 双输入裁定，见 `doc/p1-03-contract-addendum.md`）**：5 主工具保留 `InputCloud` 直连点云入口，栅格化路径不再承载 07/08/09 回归，采样点/竞争策略问题与本批验收解耦；07/08/09 基线按原值判定，深度图路径由 14 两支路覆盖。残留项见附录 §6（14 支路 B 的常量一致性、PatMax 在可见面点云上的 R4 风险）；「两路同时连线的行为」已于 2027-01-03 冻结（两键都在 → `ToolError` + 文案 §2.3 #1），不再是残留风险 |
| R2 | 细栅格内存：07 自动推导出约 2013×2013（约 16 MB float/帧），08 约 2222×756 | 每帧一次性分配，两个示例并发不叠加；若 `--headless` 内存异常，改为显式给定 `width/height` 贴近包围盒 |
| R3 | `ColorImage` 默认隐藏，工程里的边/记录可能"看不见"该终端 | 本批不让 14 连 `ColorImage`（只在 `DepthImageSourceTool` 上配置 `colorPath` 让它出现在记录树）；用户需在终端页 Show 才显示。验证：`GetTerminals` 有/无 `colorPath` 两态各一次 |
| R4 | PatMax 在**可见面**数据上可能收敛不佳（训练/运行都只有顶面点，FPFH 特征变弱） | **已裁定（2027-01-03）**：实测命中 0%（score 0%，PatMax 两路均收不到可接受结果），采纳弃用可见面分支——14 支路 B 数据源改 `part_moved.xyz` 完整点云 → `PointCloudToRangeTool`（细栅格 `xScale=yScale=5e-5`）→ `InputImage`，模板/参数换 `part_template.xyz` + 09 成熟参数（**未**改 PatMax 默认值凑分）；判据终版：3 次连跑，硬门禁 = score 全 1.000 + 平移差 ≤1.5 mm，09 与 14 的 Rz 均 ∈ [17°,23°]（Rz 点值判据证伪：多盆地散布 ±3° 属 PatMax 固有，见 §5.3）。`part_visible.xyz`/`part_template_visible.xyz` 已从生成器与数据目录删除 |
| R5 | `Result` JSON 键集合事后被要求增删（VP 口径漂移） | 键集合 = 该工具其它输出终端名，单一事实来源；只要输出终端表稳定，`Result` 自动稳定。验收用 `json.loads` 校验可解析 + 键数 15/5 |
| R6 | 面板 `RangeImage` 预览把 `toPointCloud` 放进 UI 线程，大图卡顿 | 本批只作单帧预览；限制：仅当 `width*height ≤ 4M` 才转（超限提示"深度图过大，暂不预览"），2D/3D 正式显示随 P1-05 |
| R7 | 共享 `build/Release` 并发构建互相破坏 | §2.4 构建锁约定；`U-011` 用 `--clean-first` 兜底 |
| R8 | 契约版本 10 与 `doc/plugin-contract.md` 头部不一致会被评审打回 | U-001 改代码、U-009 改文档，两卡都写明互相 grep 校验（`VF_PLUGIN_API_VERSION = 9` 在 `doc/*.md` 中应为 0 处） |
