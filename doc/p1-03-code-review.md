# P1-03 代码评审报告 · 3D 工具深度图输入 + 终端/记录键 VP 改名

- **评审人**：严过关（code-reviewer）
- **评审时间**：2027-01-03
- **评审对象**：P1-03 三条开发线（Dev A 工具层 / Dev B 界面层 / Dev C 数据·示例·文档）的工作树改动（**未提交**）
- **结论**：🔴 **不通过（退回修复后复评）** — 阻塞项 **4 条**（Dev A 3 条、Dev C 1 条），改动量约 20 行，不涉及算法与契约变更；其余契约项、示例与文档均通过。

---

## 一、评审范围与方法

### 1.1 评审范围（源码/头/工程/文档，`.lib/.exp` 二进制与 `build/`、`out/` 日志忽略）

| 线 | 文件 |
|---|---|
| Dev A | `FrameToolRegistry/FrameToolPlugin.h`；`FramePointTools/{CloudUtil,PointCloudPlaneFitTool,PointCloudHeightTool,PointCloudVolumeTool,PointCloudSectionTool,PointCloudRegistrationTool}.{h,cpp}`；新增 `FramePointTools/{PointCloudToRangeTool,DepthImageSourceTool}.{h,cpp}`；`FramePointTools/CMakeLists.txt`；`Include/include/*`（7 个公开头） |
| Dev B | `FramePointToolsUI/PointCloudToolWidget.{h,cpp}` |
| Dev C | `App/Examples/03_3D点云检测/{07,08,09,14}.vfproj`；`App/Examples/data3d/generate_examples.py` + 7 个新数据文件；`App/Examples/README.md`；`README.md`；`VisionFrame/Graph/TaskGraph.cpp`；`doc/{plugin-contract,progress-handoff,prd-update-remaining,update-plan-vtk-record}.md` |

### 1.2 方法

1. 逐条对照 `doc/p1-03-task-cards.md`（§0 冻结口径、§2.1/§2.2/§2.3、各卡验收、§5、§6）与 `doc/p1-03-contract-addendum.md`（双输入口径、四分支解析、7 条文案、A14 取证口径）核对实现。
2. `git status --short` / `git diff` 逐文件看改动（含新增文件全文阅读）。
3. grep 核对：7 条冻结文案逐字、旧终端名残留（`NumUsedPixels`/`"Profile"`/`in.find("Input")`/`fetchInput("Input"`）、临时调试代码（`TEMP-VERIFY`/`VFL_`）、`VF_PLUGIN_API_VERSION = 9` 在 `doc/` 的残留、`FString` 载荷的使用面。
4. 用 python 解析 4 个 `.vfproj`（节点/边/参数），核对 07/08/09 的改动条数与 14 的 37 节点/61 边、每节点参数键、`PlaneOffset` 边与 format 串。
5. 用 python 手写 PNG 解码器复核新生成数据（尺寸/位深/有效像素/点数）。
6. 对已有构建产物做二进制依赖抽查（`FramePointTools.dll`/`FrameImageTools.dll` 无 `Qt5Widgets`/`Qt5Gui`/`vtk` 字符串）。
7. **未做**（属 U-011 门禁）：全量 `--clean-first` 构建、`RangeImageTest`/`PortConfigTest`、headless 跑 06/07/08/09/10/14、`dumpbin` 正式输出、A14 数值实测。

---

## 二、阻塞项（必须修复才能通过）

### B1（Dev A · 高危 · 功能缺陷）`Result` / `TrainRegion` 的终端载荷写成了 `FString`，宿主与界面读不到

| 位置 | 现有代码 |
|---|---|
| `FramePointTools/PointCloudHeightTool.cpp:331` | `out["Result"] = FString::fromStdString(FJsonDocument(ro).toJson(FJsonDocument::Compact).toStdString());` |
| `FramePointTools/PointCloudVolumeTool.cpp:222` | 同上（`out["Result"] = FString::fromStdString(...)`） |
| `FramePointTools/PointCloudRegistrationTool.cpp:879` | `out["TrainRegion"] = FString::fromStdString(...)` |

**依据**：`NodeData = std::any`（`FarmeToolBase/FrameToolBase.h:65`）。任何消费者都是按 `std::string` 取值：
`FramePointToolsUI/PointCloudToolWidget.cpp:419`（`regFormatValue`）、`:3873`（`refreshSummary`）、
`VisionFrame/BlockTerminalPanel.cpp:69`、`VisionFrame/NodeEditor/EditorToolHost.cpp:45`、`VisionFrame/NodeEditor/NodeGraphicsItem.cpp:109`。
`FString` 不是 `std::string` 的别名（`FarmeToolBase/FJson.h:63` 是独立类，只有 `operator std::string()` 转换），
`std::any_cast<std::string>(&FString载荷)` **返回 nullptr**；全仓 `VisionFrame/`、`FramePointToolsUI/`、`FrameToolRegistry/` 内 grep `FString` 命中为 **0**，没有任何一处会把 `FString` 载荷转成 `std::string`。
`RecordStore` 直接存原 `NodeData`（`FrameToolRegistry/RecordStore.cpp:131/176`），不做转换。
同类型终端的既有写法全是 `std::string`：`FrameImageTools/FormatTool.cpp:285`（`out["Text"] = m_lastText`）、`FrameCommTools/CommReceiveTool.cpp:95`。

**后果**：`Result`（高度/体积）与 `TrainRegion`（PatMax）三个记录键在结果页/终端页/记录树里一律显示为空/「—」，
`U-005 验收「Result 行文本为合法 JSON」`、`§5.2.1 记录键`、A14「值与该终端同源」全部落空，且 U-011 也没法用它取证。

**修复（3 行）**：外层终端载荷直接写 `std::string`：
`out["Result"] = FJsonDocument(ro).toJson(FJsonDocument::Compact).toStdString();`（`TrainRegion` 同）。
⚠️ **JSON 内部的字符串值仍需 `FString`**，`PointCloudHeightTool.cpp:324` 的 `ro["Histogram"] = FString::fromStdString(histStr)` 是**对的**，不要一起改掉。

---

### B2（Dev A · 中等 · 范围外残留）临时调试日志与临时 include 未清理

| 位置 | 内容 |
|---|---|
| `FramePointTools/PointCloudRegistrationTool.cpp:2` | `#include "FrameLog.h" // TEMP-VERIFY` |
| `FramePointTools/PointCloudRegistrationTool.cpp:845-848` | `VFL_INFO("fpt-tmp") << "reg pose=" << ... << " conv=" << ...; // TEMP-VERIFY` |

**依据**：任务卡 §2.4/§6 的交付要求与本次评审重点第 5 条（"特别检查 Dev A 提到的临时 Result 打印是否清理干净"）；
`grep -rn "TEMP-VERIFY\|fpt-tmp"` 全仓仅此 2 处；`FramePointTools/` 其余 24 个工具均不 include `FrameLog.h`
（`FrameLog` 已在 `FramePointTools/CMakeLists.txt:78` 正常链接，删掉该 include 不影响构建）。
**后果**：每次 PatMax 成功运行都往日志写一条 `fpt-tmp` 通道记录（连跑 3~5 次的验收/取证日志会被污染）。
**修复**：删掉第 2 行 include 与 845-848 的 4 行日志；不要保留 `// TEMP-VERIFY` 注记。

---

### B3（Dev A · 中等 · 契约表述错误）公开头文件里的输入口径写成与冻结契约**相反**的方向

| 位置（含 `Include/include/` 同名副本，共 5+5 处） | 现有措辞 |
|---|---|
| `FramePointTools/PointCloudHeightTool.h:12`、`PointCloudPlaneFitTool.h:13`、`PointCloudRegistrationTool.h:15`、`PointCloudSectionTool.h:18`、`PointCloudVolumeTool.h:12` | `InputCloud(PointCloud，可选，直连点云，**接了就不看 InputImage**)` |
| `FramePointTools/PointCloudToRangeTool.h:10-11`（+ `Include/include/PointCloudToRangeTool.h`） | 「**本批是 5 主工具唯一的点云入口**：点云先栅格化成 RangeImage，再由主工具边界换算回点云，保证『深度图驱动』与『点云驱动』两条路走同一套栅格语义」 |

**依据**：
- 「接了就不看 InputImage」= `InputCloud` 优先，与冻结口径 **正好相反**：附录 A §2.2 与 `doc/plugin-contract.md` §4.2.1 第 4 条是
  「`InputImage` 与 `InputCloud` 同时连接 → **报错**（文案 #1，判定在前）；只有 `InputImage` → 走深度图且**不回退** `InputCloud`；只有 `InputCloud` → 直连」。
- `PointCloudToRangeTool.h` 的「唯一的点云入口」是 2027-01-03 双输入裁定**已作废**的单输入口径（附录 A §3 明确改写 U-003 目标为「点云→深度图转换器（14 对照路 + P1-02 用）」；task-cards §0.3 已同步）。
**后果**：这两个头是**对外发布**（`FPT_PUBLIC_HEADERS` → `Include/include`），插件作者/后续维护者会按错的口径写代码。
**修复**：把 5 处改为「`InputCloud`(PointCloud，可选，与 `InputImage` **互斥**，只能连一路；只连它时直接按点云算——不投影/不栅格/不猜尺度；两路同时连接返回 `ToolError`)」；
`PointCloudToRangeTool.h` 头注释改为「点云 → 深度图的**转换器**（14 示例对照路 + P1-02 使用），不是 5 主工具点云输入的唯一通路（点云可直连 `InputCloud`）」。
改完**重新构建**让 POST_BUILD 同步到 `Include/include/`（当前 7 个公开头与 `Include/include/` 逐字节一致，修复后要保持一致）。

---

### B4（Dev C · 中等 · 文档口径回退）`doc/progress-handoff.md:46` 仍是已作废的「细栅格转换」口径

```
> **P1-03 后的基线重测**：07/08/09 已改为「点云 → `PointCloudToRangeTool`（细栅格）→ 5 主工具」，判据见 ...
```

**依据**：与**同一个文件** §0「示例 `07/08/09` 点云直连 `InputCloud`（基线=原值）」、附录 A §3（U-008 修订）冲突；
附录 A §5 与 task-cards U-009 要求清掉「点云必须经转换节点」的旧措辞（本行正是该措辞的残留，且写在了新增段落里）。
另：该句的判据（`07 rms/高度/体积 ≤0.2 mm`）也不对——07/08/09 是**逐值保持原基线**判定，不是"≤0.2 mm 偏差"。
**修复**：改为「07/08/09 走 `InputCloud` 直连（不经栅格，基线按原值逐值判定）；14 两支路进 `InputImage`，按 §5.3 A14 阈值判定；数值均由 U-011 实测回填」。

---

## 三、重要问题（不阻塞合并，但建议本批一并处理）

| # | 位置 | 问题 | 建议 |
|---|---|---|---|
| I1 | `doc/3d-tools-plan.md:40-41` | 仍写 5 主工具输入 `Input`、输出 `NumUsedPixels`（旧口径） | 该文件按 U-009「不在范围」属 **P2-05 尾巴**，本批不判缺陷；但会在 P2-05 清单里明确记一笔（避免下轮再被当成本批漏改） |
| I2 | `FramePointTools/CloudUtil.cpp:137` | `if (ic != in.end() && fetchImage(ic->second, &color) && 尺寸不符)` —— `ColorImage` 键在但载荷为空/非 `cv::Mat` 时**静默放过** | 契约只冻结了"尺寸不符即报错"，但 §4.2.1 第 3 条的措辞是"不静默忽略"；建议补一条注释说明"空彩色图视为未连接"，或键在且取不到时给 `ColorImage 没有图像数据` 的中文原因（需先与 solution-architect 确认文案，别造新冻结文案） |
| I3 | `PointCloudToolWidget.cpp:316-330` / `PointCloudToRangeTool.cpp:88-92` / `DepthImageSourceTool.cpp:128-129` | 「数非 NaN 像素」同一小循环写了三份 | 工具侧两处可共用一个 `CloudUtil` 内的 `countValid(const FRangeImage&)`（内部头，不进 `Include/include`）；UI 不链接工具 DLL，保留本地循环并在注释里写明"不能与工具侧共用（跨程序集不链接）"即可 |
| I4 | `PointCloudHeightTool.cpp:314` | 两条注释被拼到同一行（中间一大段空格）：`…值与该终端同源。        // 键集合以 GetTerminals 为准…` | 拆成两行 |
| I5 | `PointCloudToolWidget.cpp:721,1431` | 面板把 `xScale/yScale` 限成 `0.0..1.0` | 工具注释与实现对**负尺度（轴翻转）是合法的**（`PointCloudToRangeTool.cpp:55`）；面板改 `-1.0..1.0` 才能表达 |
| I6 | `PointCloudToolWidget.cpp:1410` | 深度图/彩图对话框过滤器含 `*.tif *.tiff` | TIFF 明确属 **P1-06**；建议先收窄到 `*.png *.bmp`（或注释里写"TIFF 待 P1-06"，避免用户选了 TIFF 才发现本批不支持） |

---

## 四、观察项（不判缺陷，仅备案）

1. **14 支路 B（PatMax）在「可见面」数据上不稳定**：true — 属已知开放项，主理人已另派 R4 实验处理；本报告不据此扣分。`fmtBd/fmtBc` 已按 "区间比区间" 设计（只输出 pose/rz/score，无字节比对依赖）。
2. **`tests/**` 本批未改**（`git status` 无 `tests/` 改动，`grep` 也无旧终端名引用）——符合"本批只跑不改"。
3. **`Include/lib/*.lib/.exp` 有二进制改动**（构建产物噪音）——按 §0.7 铁律，提交前需 `git checkout -- Include/lib/` 还原（U-011 动作，不是缺陷）。
4. **单点误连时的行为**：`in` 里"有键且有值"才算连了（`VisionFrame/TaskItem.cpp:190-211` 只在上游产出值时才写键），所以"两路都连但其中一路上游失败"时不会触发文案 #1，而会走另一路——这是附录 A §2.2 明确接受的判定，已备案。
5. `App/Examples/data3d/*` 新数据用「逐像素最大 Z」生成可见面，并把 Z 下限截到 0（16 位无符号装不下负值，基准面噪声下沿 −0.41 mm）——脚本与 README 都写清了，深度路与点云路共用同一份截断值，因此双路只差 20 µm 量化误差；这是**合理的数据侧处置**，不判缺陷。

---

## 五、检查项核对

| 检查项 | 结果 |
|---|---|
| **接口契约一致性**（5 主工具终端顺序/类型、7 条文案逐字、`ColorImage` 只在 `InputImage` 路径校验） | ✅ 通过（详见 §6） |
| **两个新工具**（typeId/中文名/图标/终端/JSON 键/内联访问器/注册宏） | ✅ 通过 |
| **范围合规**（无跨线改文件、无超范围功能） | ⚠️ B2（`fpt-tmp` 调试残留）；文件所有权逐条核对合规（Dev A 只动 `FramePointTools/**`+`FrameToolPlugin.h`，Dev B 只动 `FramePointToolsUI/**`，Dev C 只动 `App/Examples/**`+`doc/**`+`TaskGraph.cpp`+两个 README） |
| **无重复实现** | ✅ 通过（`inputCloudFromRange` 单点改造，5 工具 `execute` 只各调一次；UI 用内联 `toPointCloud`，未链 `FramePointTools.dll`） |
| **简洁、无过度封装** | ✅ 通过（新工具无多余抽象；`rangeImageText`/`cloudFromNodeData`/`fetchMainInputCloud` 三个一次性 helper 都短且各有用处） |
| **注释规范（只在关键处、中文、讲为什么）** | ⚠️ B3（5 处公开头注释口径写反）+ I4（注释拼行） |
| **边界/异常处理** | ✅ 通过（详见 §6；`ColorImage` 空载荷 I2 为记录在案的边界） |
| **安全风险**（注入/越权/敏感信息） | ✅ 无（新增代码只做本地图像读取与坐标换算，无 SQL/网络/外部输入拼接；路径来自工程参数，与既有工具同模式） |
| **架构与依赖红线** | ✅ 通过（详见 §6） |
| **注释与文档口径一致** | ⚠️ B4（`progress-handoff.md:46`） |
| **旧终端名残留** | ✅ 0 处（源码/界面/13+14 个 `.vfproj`/README 逐条 grep） |
| **临时调试代码清理** | ❌ B2 |

---

## 六、通过项摘要（逐条核查结果，附文件:行号）

### 6.1 5 主工具终端契约

| 工具 | `GetTerminals` 输入顺序（实测） | 结论 |
|---|---|---|
| `PointCloudPlaneFitTool` | `InputImage`(RangeImage, `optional=false`) → `InputCloud`(PointCloud, `optional=true`, 可见) → `ColorImage`(Image, `optional=true, visibleByDefault=false`) — `PlaneFitTool.cpp:51-72` | ✅ 与 §2.1 + 附录 A §2.1 一致 |
| `PointCloudHeightTool` | 同上顺序 + `BasePlane`(Plane, 必填) — `HeightTool.cpp:34-62` | ✅ |
| `PointCloudVolumeTool` | 同上 + `BasePlane` — `VolumeTool.cpp:25-53`（diff 见 `:26-49`） | ✅ |
| `PointCloudSectionTool` | `InputImage` → `InputCloud` → `ColorImage` → `InputProfile`(可选, 隐藏) — `SectionTool.cpp:134-158` | ✅ |
| `PointCloudRegistrationTool` | `InputImage` → `InputCloud` → `ColorImage` → `TrainVisionData` — `RegistrationTool.cpp:150-176` | ✅ |

- 输出：`UsedPixels`（高度 `HeightTool.cpp:90`、体积 `VolumeTool.cpp:69`）、`OutputProfile`（`SectionTool.cpp:172`，输出键 `:1148`）、
  `Result` 追加在所有输出**末尾**且 `visibleByDefault=false`（`HeightTool.cpp:99-105`、`VolumeTool.cpp:77-83`）、
  `TrainImage`/`TrainRegion` 追加在 `Result{i}.*` 之后（`RegistrationTool.cpp:245-260`）。✅
- `Result` JSON 键集合：高度 **15** 个（`HeightTool.cpp:316-330`，逐键核对与输出终端表一致）、体积 **5** 个（`VolumeTool.cpp:217-221`），
  值与终端同源（共用同一批局部变量 `minH/…/numUsed/regionBoxInt/histStr`）。✅
- `TrainImage` = **裁剪前**的 `trainSrc`（`RegistrationTool.cpp:871`；裁剪写进新对象 `modelCloud`，`:363-372`，不会把 `trainSrc` 改掉）✅；
  `TrainRegion` = `{"trainRegionShape":n[,"trainBox":"…"]}`，`trainRegionShape==1`（`WholeImage`）时省略 `trainBox`（`:875-878`）✅ 与 §2.1 逐字一致。

### 6.2 `cloudutil::inputCloudFromRange` 四分支与 7 条文案

| 分支 | 实现（`FramePointTools/CloudUtil.cpp`） | 文案逐字核对 |
|---|---|---|
| 两键都在（**先判**） | `:124-125`（判定在 `InputImage` 分支**之前**） | #1 `InputImage 与 InputCloud 同时连接，请只连接一路` ✅ |
| 只有 `InputImage` → `fetchRange` 失败 | `:130-132` | #2 `输入终端 InputImage 没有深度图数据` ✅ |
| ↳ `ColorImage` 同宽高校验（**仅此路径**） | `:135-143`；`InputCloud` 分支（`:158-166`）不校验、不使用 | #4 `ColorImage 与深度图尺寸不一致（%d×%d ≠ %d×%d）` ✅ |
| ↳ `toPointCloud` 失败 | `:146-149`（原因原样拼接，**不回退** `InputCloud`） | #3 `输入深度图无法换算为点云：<原因>` ✅ |
| ↳ 换算后点云为空 | `:150-151` | #5 `输入深度图换算后点云为空` ✅ |
| 只有 `InputCloud` | `:158-166`（`fetchCloud` → 直连，不投影/不栅格/不猜尺度） | #6 `输入终端 InputCloud 没有点云数据` ✅ |
| 两者皆无 | `:168` | #7 `缺少输入：InputImage（深度图）或 InputCloud（点云）均未连接` ✅ |

- 5 个工具 `execute` 都是单点调用 `inputCloudFromRange` + `m_lastError = err`（`PlaneFitTool.cpp:118-124`、`HeightTool.cpp:119-125`、
  `VolumeTool.cpp:99-105`、`SectionTool.cpp:225-231`、`RegistrationTool.cpp:291-297`），无第二处取输入逻辑。✅
- `CloudUtil.h` 注释与 `plugin-contract.md` §4.2.1 一致（含四分支与 7 条文案清单）✅；`CloudUtil.h` **未**进 `Include/include`（内部头）✅。
- 无遗留 `in.find("Input")`：grep 命中的 13 处全在**其它**点云工具（`CloudToHeight`/`Transform`/`Save` 等，未改名），5 主工具 0 命中 ✅。

### 6.3 两个新工具

| 项 | `PointCloudToRangeTool` | `DepthImageSourceTool` |
|---|---|---|
| typeId/中文名/分类/图标 | `PointCloudToRangeTool.cpp:135` `VF_REGISTER_TOOL_ICON(…, "PointCloudToRangeTool", "点云转深度图", "3D", "cloud-height")` ✅ | `DepthImageSourceTool.cpp:206` `…, "DepthImageSourceTool", "深度图读取", "3D", "cloud-depth"` ✅（两个图标都在 `VisionFrame/icons.qrc:38-39`，本批未新增 svg）✅ |
| 终端 | `Input`(PointCloud,必填) → `OutputImage`(RangeImage) → 隐藏 `Width/Height/ValidPixels`（`.cpp:11-35`）✅ | `OutputImage`(RangeImage) → `ColorImage`(Image, 隐藏, **仅 `colorPath` 非空声明**，`:24-33`) → 隐藏 `ValidPixels`（`:35-41`）✅ |
| JSON 键（逐字逐序） | `xScale,yScale,xOffset,yOffset,zScale,zOffset,invalidRaw,coordinateSpace,width,height`（`:104-118` / `:120-133`）✅ | `depthPath,colorPath,model,xScale,yScale,xOffset,yOffset,fx,fy,cx,cy,zScale,zOffset,invalidRaw,coordinateSpace`（`:165-204`）✅ |
| 访问器 | 头内联 getter/setter，界面只 include 头（`.h:37-47`）✅ | `.h:41-58` ✅ |
| 关键顺序 | `fromPointCloud(*src, o)` 之后写 `img.zScale/zOffset`（`.cpp:75-78`，并有"重置对象"注释）✅ | — |
| 数值规则 | `xScale/yScale==0` 直接报错（`:56-60`）、`img.empty()` 文案与卡片逐字一致（`:80-84`）、`ValidPixels`=非 NaN 计数（`:88-92`）✅ | `IMREAD_UNCHANGED`（`:67`）、32F 直取/16U-8U 换算 + `invalidRaw→NaN`（`:111-131`）、非单通道或非 8U/16U/32F 报错（`:74-79`）、缺尺度/内参报错（`:81-88` 文案与卡片一致）、`frameId` 成功时自增（`:152`）、`timestamp` 恒 0（`:108`）、`GetTerminals` **只依赖 `m_colorPath`**（`:25`）✅ |
| 死代码/未用参数 | — | `(void)in;`（`:51`）✅ 无未用告警隐患 |

`FPT_PUBLIC_HEADERS` = `PointCloudToolBase.h` + `_fp_point_headers`（已含两个新头，`FramePointTools/CMakeLists.txt:18-19,98-109`），
源列表同步（`:49-50`）；`Include/include/{PointCloudToRangeTool,DepthImageSourceTool}.h` 已存在且与源**逐字节一致**（7 个公开头都比对过）✅。

### 6.4 界面层（`PointCloudToolWidget`）

- 旧终端名残留：`grep 'fetchInput("Input"'` → **0 命中**；`grep 'NumUsedPixels\|"Profile"\|"Input"'` 在该文件 → **0 命中** ✅（U-005 验收条）。
- 未链 `FramePointTools.dll`：`FramePointToolsUI/CMakeLists.txt:35-41` 只 `FrameToolRegistry/FarmeToolBase/FrameLog/FrameImageView` + Qt + OpenCV，
  工具目录只在 `target_include_directories`（`:22`）；界面用的都是**头内联**成员（`toPointCloud`/`xScale()`/…）✅。
- `fetchMainInputCloud`（`:375-392`）`InputImage` 优先 → 回落 `InputCloud`，只被面板预览/采样点/原点/训练调用（`:1556/:2022/:2052`），
  不参与工具侧互斥判定，符合附录 A §2.2 的"仅为预览取值"✅；工具侧互斥见 §6.2。
- 动态页/参数键/接线：`kindOf` 两条新 Kind（`:248-249`）、`buildDynamicPages`（`:718-738` `RangeConvert` / `buildDepthSourcePage` `:1388-1454`）、
  `setupPages`（`:2874-2879`）、`loadFromTool`（`:3229-3270`）、`applyFromWidgets`（`:3488-3527`，`RangeConvert` `:3488` / `DepthSource` `:3503`）——**14 个参数键与 §2.2 逐字一致**；
  `bindSignals`（`:3549-3550` 并入动态表单页 + `:3666-3667` 明确 break）、`updateDynEnable` 按 `model` 联动两组尺度/内参（`:2215-2222`）、
  `colorPath` 变化后 `notifyPortsChanged()`（`:3512`，与既有 `trainVisionDataPath` 同模式，`notifyPortsChanged` 只置标志+刷页，无重入）✅。
- `RangeImage` 预览：`rangeImageToCloud`（`:333-359`）`toPointCloud` 失败给中文原因，`>4M` 像素提示「深度图过大（%1×%2），暂不预览」（`:341-345`）
  → `updateDisplay` 经 `showStatus(rangeHint, true)` 落状态条（`:4066`），不崩不空窗 ✅；`refreshRecordCombo` 已把 `PinType::RangeImage`
  纳入记录候选并把 `isCloud` 三态化（`:3907/3919/3986-3995`），默认记录优先级「输出点云→输入点云→输出深度图→输入深度图→输出图像→输入图像」✅；
  `regFormatValue` 的 `FRangeImagePtr` 分支文案 `"%1×%2 深度图 · 有效 %3"` + 未标定追加 `" · 未标定"`（`:316-330`）✅；
  `refreshResultPreview` 输入兜底接受 `RangeImage`（`:4193-4226`）✅。
- 编辑器注册 +2：`:4284-4285` ✅。

### 6.5 架构 / 依赖红线

- `FramePointTools` 无 Qt/VTK：新文件只 include `RangeImage.h`/`FJson.h`/`FrameToolPlugin.h`/`opencv2/imgcodecs.hpp`；
  二进制抽查 `App/Bin/plugins/FramePointTools.dll`、`FrameImageTools.dll` grep `Qt5Widgets`/`Qt5Gui`/`vtk` 均 **0** ✅（正式 `dumpbin` 由 U-011 出）。
- 公共头进 `FramePointTools/CMakeLists.txt`（`_fp_point_headers` + 源列表）且 `Include/include` 已同步 ✅（见 §6.3）。
- `VisionFrame/Graph/TaskGraph.cpp:16` 追加 `"depthPath", "colorPath"` 两个键，未动 `convertPathParams` 逻辑 ✅（与 `plugin-contract.md` §10 表一致）。
- 契约版本：`FrameToolRegistry/FrameToolPlugin.h:47` = **10**；注释第 42-46 行写清 v10 变更；
  第 46 行"宿主按 `vfPluginApiVersion()` 严格比对"与实现一致（`VisionFrame/NodeEditor/ToolPluginManager.cpp:56-71` 确实 `ver != VF_PLUGIN_API_VERSION` 直接拒载）✅。
  `grep "VF_PLUGIN_API_VERSION = 9"` 在 `doc/*.md` **仅** `p1-03-task-cards.md`（U-009 验收已写明的例外 3 处：`:152/:260/:370`），其余 0 处 ✅。

### 6.6 工程与数据

- 07/08/09 与 HEAD 相比 **正好 8 行**差异：07 `e2/e3/e4/e6` → `InputCloud`、`f3c/f4b` → `UsedPixels`；08 `e6` → `InputCloud`；09 `e1` → `InputCloud`；
  **未插任何转换节点**、`06`/`10` 未动 ✅（`git diff` 逐行确认）。
- 5 主工具输入边分布：07/08/09 **全 `InputCloud`**、14 **全 `InputImage`**，每个节点只连一路（无同时连接）✅；
  `grep '"NumUsedPixels"\|"Profile"'` 在 `App/Examples/**/*.vfproj`（含 13 原示例 + 14）→ **0 命中** ✅。
- 14 示例：37 节点 / **61 边**（与 Dev C 交付记录一致），支路 A `dsA`/`srcA→cvtA` 同栅格（`1.25e-3/-0.1`）、支路 B `dsB`/`srcB→cvtB`（`1.25e-3/-0.06`）；
  `fmtAd0/fmtAc0` 有 `a22/b22` 两条 `PlaneOffset → V2` 边且 format 串为 `rms={0} nz={1} off={2}`（`decimals=5`，10 µm 步长对 0.2 mm 判据 20 级）✅；
  路径均为 `Examples/…` 相对写法（`depthPath`/`colorPath` 已进宿主路径键表）✅。
- 数据实测（手写 PNG 解码复核）：`step_plate_depth.png` 161×161 **16 位单通道**、有效像素 **25921**（= `step_plate_visible.xyz` 点数）；
  `part_depth.png` **110×71**、有效像素 **2618**（= `part_visible.xyz` 点数）；`part_color.png`/`step_plate_color.png` 8 位 RGB 与深度图同尺寸；
  `part_template_visible.xyz` 2665 点 ✅ —— 与 U-003 验收锚点（161×161/25921、110×71/2618）逐值一致。
- `generate_examples.py` 只依赖 `numpy` + 标准库 `zlib/struct`（PNG 手写，未引入 PIL）、固定种子可重复 ✅；
  `README.md` / `App/Examples/README.md` 的「十四个 / 55 个工具」（原 53 → +2）与注册数（58 total − 2 新 = 56，差值 3 与改前一致）自洽 ✅。
- `doc/plugin-contract.md` v10 六条变更 + §4.2 改写 + §4.2.1（7 条文案、双输入优先级、ColorImage 只在 InputImage 路径）+ §5 连接规则第 7 条 + §5.2.1 新记录键表 + §10 路径键，
  与代码逐条对得上 ✅；`update-plan-vtk-record.md` 阶段 5/5B 进度都写了"本批明确不做"清单（FarthestZ/MeanZ、RangeToPointCloud、DepthToCloud 改造、sidecar、TIFF、显示）✅；
  `prd-update-remaining.md` P1-03 行改口径 + A14 保留未勾并写明"待 U-011 回填"✅。

---

## 七、复评要求

1. **Dev A** 修复 B1（3 行）、B2（删 5 行）、B3（5 个头注释 + 2 处新工具/头注释，改完重新构建同步 `Include/include`）；
   顺手处理 I3（工具侧去重）、I4（注释拆行）。
2. **Dev C** 修复 B4（`doc/progress-handoff.md:46` 一行改写）。
3. **Dev B** 无阻塞项；I5/I6 可选（若改 I5，注意 `fsD` 的最小值参数）。
4. 复评方式：只看这 4 处 diff + `grep -c 'FString::fromStdString' FramePointTools/*.cpp` 的 3 处结果、`grep -rn "TEMP-VERIFY\|fpt-tmp"` 为 0、
   `diff` 7 个公开头与 `Include/include` 一致、`progress-handoff.md:46` 新措辞。**复评通过后**再进 U-011 的 Batch 2 全量门禁。
5. 提醒（不属评审结论）：U-011 取证时 `Result` 的 15/5 键数请用 `json.loads` 校验（B1 修好后才有值可读），
   且 `out/*.png` 逐字节相同不得作为 A14 通过依据（附录 A §6 已冻结）。

---

**最终结论：🔴 不通过（退回修复后复评）** —— 4 条阻塞项（B1/B2/B3 归 Dev A，B4 归 Dev C）；
除此之外，接口契约、两个新工具、界面层、架构红线、示例与数据、四份文档均符合冻结口径。
