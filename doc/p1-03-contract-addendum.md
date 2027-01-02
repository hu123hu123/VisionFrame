# P1-03 契约变更附录 A · 5 主工具「双输入」口径（v10 附录）

> 落盘：solution-architect（高见远）· 2027-01-03 · 依据：主理人裁定 + R1 实测数据
> 效力：本附录**覆盖** `doc/p1-03-task-cards.md` §0.3 / §2.1(输入段) / §2.3 / §5.3 / §6-R1 中
> 「点云必须经 `PointCloudToRangeTool` 接入 `InputImage`」的**单输入**口径；其余冻结项（终端改名
> `OutputProfile`/`UsedPixels`/`Result`/`TrainImage`/`TrainRegion`、`VF_PLUGIN_API_VERSION = 10`、
> §2.2 两个新工具、§2.4 文件所有权、四条铁律）**一律不变**。与原卡冲突处以本附录为准。

---

## 1. 变更原因（R1 实测：单输入口径不成立）

单层深度图 + 任一每像素竞争策略都**表达不了多层遮挡点云**（`plane_with_box.xyz` 34122 点含竖直侧壁、
与被底板压住的台阶顶）：MinZ 把折叠点/被压点整片丢弃，MaxZ 同样丢竖壁。实测（MinZ，07 高度 mean 基线 0.0051）：

| MinZ 栅格 | 有效点 | 丢点 | 07 高度 mean | 判据 ≤0.2 mm | 单帧尺寸 / 内存 |
|---|---|---|---|---|---|
| 1e-4 | 31974 | −6.3% | 0.0041 | 不过 | 2013×2013 ≈ 16 MB |
| 5e-5 | 33381 | −2.2% | 0.0047 | 不过 | 4026×4026 ≈ 65 MB |
| 3e-5 | 达标 | ~0 | 达标 | 过 | 6681×6681 ≈ **179 MB** |

09 的 `part_moved.xyz` 1e-4 下 8862→7690，PatMax 基线同样受压。结论：靠"更细栅格"救不回来（内存不可接受，
且策略无关），**点云必须保留一条无栅格损失的直连入口**。

## 2. 冻结契约增量（覆盖 task-cards §2.1 的输入段）

### 2.1 5 主工具输入终端（顺序 = `GetTerminals` 追加顺序）

统一前缀：`InputImage`(RangeImage, `optional=false, visibleByDefault=true`) →
`InputCloud`(PointCloud, `optional=true, visibleByDefault=true`) →
`ColorImage`(Image, `optional=true, visibleByDefault=false`) → 其余原有输入（位置与可见性不变）：

| typeId | 输入终端（完整顺序） | 输出（本附录不改） |
|---|---|---|
| `PointCloudPlaneFitTool` | `InputImage` → `InputCloud` → `ColorImage` | 不变 |
| `PointCloudHeightTool` | `InputImage` → `InputCloud` → `ColorImage` → `BasePlane` | 不变（含 `UsedPixels`、末尾 `Result`） |
| `PointCloudVolumeTool` | 同高度 | 不变 |
| `PointCloudSectionTool` | `InputImage` → `InputCloud` → `ColorImage` → `InputProfile` | 不变（含 `OutputProfile`） |
| `PointCloudRegistrationTool` | `InputImage` → `InputCloud` → `ColorImage` → `TrainVisionData` | 不变（含 `TrainImage`/`TrainRegion`） |

`InputCloud` 与 `InputImage` 是**互斥取值的两路主输入**（不是可选附属），都默认可见；节点上由此默认显示
`InputImage`/`InputCloud` 两个输入引脚，`ColorImage` 仍默认隐藏（契约 §5.1 `isTerminalShown` 不变）。
`execute` 侧**无新调用点**：5 工具的 `inputCloudFromRange(in, &src, &err)` 调用一行不动（`CloudUtil.cpp:110` 单点改造）。

### 2.2 解析优先级（`cloudutil::inputCloudFromRange`，冻结）

| `in` 中的键 | 行为 |
|---|---|
| **`InputImage` 与 `InputCloud` 都在** | 返回 false + 文案 2.3#1（**不接受同时连接**；此判定**先于**下面两条） |
| **只有 `InputImage`** | `fetchRange` →（若含 `ColorImage`）同宽高校验 → `toPointCloud()` → 空判；四条冻结文案不变；**不回退** `InputCloud` |
| **只有 `InputCloud`** | `fetchCloud` → 直接作 `FPointCloudPtr` 返回（不投影、不栅格、不猜尺度）；`ColorImage` **不校验不参与**（点云无宽高） |
| 两者都无 | 返回 false + 文案见 2.3 第 7 条 |

判定依据是 `in` 里**是否有该键且带值**：宿主只为"有连线且上游确实产出了值"的输入写键
（`VisionFrame/TaskItem.cpp:190-211` 图内连线、`:407-419` runOnce），未连或上游失败的那一路天然没有键 ——
所以"两路都在"等价于"两路都连且都有值"，单路工程/14 两支路均不受影响。
面板 `PointCloudToolWidget::fetchMainInputCloud` 的"InputImage 优先 → 回落 InputCloud"**仅为面板预览取值**，
不重复判定同时连接（节点运行时由工具报错，落在日志/状态条）。

函数签名与名字**不变**（U-001 已冻结，不进 `Include/include`），只改注释为
「统一输入入口：`InputImage`(RangeImage) 优先、`InputCloud`(PointCloud) 直连，两路同时连接直接报错」。

### 2.3 冻结错误文案（7 条；原 4 条逐字不动，新增 3 条）

| # | 触发 | 文案（grep 用） |
|---|---|---|
| 1 | `InputImage` 与 `InputCloud` 同时连接（两键都带值） | `InputImage 与 InputCloud 同时连接，请只连接一路`（新增） |
| 2 | `InputImage` 键在但取不到/空 | `输入终端 InputImage 没有深度图数据` |
| 3 | `toPointCloud` 失败 | `输入深度图无法换算为点云：<FRangeImage 给出的原因>` |
| 4 | ColorImage 尺寸不符（仅 InputImage 路径） | `ColorImage 与深度图尺寸不一致（%d×%d ≠ %d×%d）` |
| 5 | 换算后点云为空 | `输入深度图换算后点云为空` |
| 6 | `InputCloud` 键在但取不到/空（含类型不符） | `输入终端 InputCloud 没有点云数据`（新增） |
| 7 | 两键都无 | `缺少输入：InputImage（深度图）或 InputCloud（点云）均未连接`（新增） |

### 2.4 与 VisionPro 的差异说明

- `InputImage`(RangeImage) 仍是**主输入**、VP 语义（`CogImage16Range`）；`InputCloud` 是本项目的**额外显式点云
  入口**，VP 无对应端子。
- `InputCloud` 语义 = 改名前的 `Input`：**给什么点云算什么**——不投影、不做 MinZ 竞争、不隐式猜尺度；因此
  07/08/09 基线逐值保持原值。
- 需要深度图时栅格化仍**显式**给（`PointCloudToRangeTool` 的 `xScale/yScale` 为 0 直接报错）；契约里没有任何
  "缺参自动推断"的路径（`InputCloud` 不是隐式投影开关）。
- **MinZ 竞争策略语义澄清（2027-01-03 裁定，非缺陷）**：`FRangeImage::fromPointCloud` 默认 `MinZ` 的语义 =
  「传感器在原点沿 +Z 视线方向的**最近表面**」；实现与注释一致，**不视为缺陷、不改实现**。示例工程 14 的两路
  （深度 PNG 生成器与转换器）**逐点同源**（P2①：生成器对落盘 `%.6f` 文本读回后栅格化，与 `CloudIO` 的 `strtof`
  同输入同路径；实测双路 `2728×1748 / ValidPixels=8459` 相等）。
  MaxZ（顶视相机看顶面）口径与 MinZ 互为镜像一事**登记为遗留观察项**，本轮不改实现、不加参数。

## 3. 受影响任务卡修订（精确到卡与章节）

| 位置 | 原文 | 改为 |
|---|---|---|
| §0.3 点云输入路径 | 「5 主工具**不再留直连点云端子**；点云必须经 `PointCloudToRangeTool`…」 | 「5 主工具为**双输入**：`InputImage`(RangeImage) 为深度图主输入，`InputCloud`(PointCloud) 为显式直连点云入口（§2.1/§2.2）；`PointCloudToRangeTool` 保留在批内，供 14 对照路与 P1-02 使用」 |
| §2.1 表 | 输入列只有 `InputImage` → `ColorImage` | 按本附录 2.1 表，每工具在 `InputImage` 与 `ColorImage` 之间插 `InputCloud` |
| §2.3 | `inputCloudFromRange` 的注释与 4 条文案 | 注释按 2.2；文案 7 条按 2.3 |
| **U-002** | 只加 `InputImage` 取输入 | **追加**：① 5 个 `GetTerminals` 在 `InputImage` 之后、`ColorImage` 之前插 `InputCloud`；② `inputCloudFromRange` 按 2.2 改成四分支（**两键都在 → 先报 2.3#1**，再 InputImage 路径 / InputCloud 路径 / 都无）；`execute` 不改（仍单点调 `inputCloudFromRange`）；③ `trainFromInput=true` 时 `rawInput` 可能是直连点云也可能是深度图换算点云，注释写明 |
| **U-003** | 目标「成为 5 主工具唯一的点云入口」；验收 `07 ValidPixels≈34122`、`Width/Height≈2013` | 目标改「点云→深度图转换器（14 对照路 + P1-02 用）」；验收改：① 14 支路 A 对照路 `step_plate_visible.xyz`(25921 点) 经 `1.25e-3/-0.1` 得 `Width=Height=161`、`ValidPixels=25921`；② 14 支路 B **深度路**锚点：`part_depth.png` 为 `2728×1748`、PNG 有效像素 8459 **=** 工具 `ValidPixels` 8459（P2① 归一：生成器改为对落盘 `%.6f` 文本读回后栅格化，与 `CloudIO` 的 `strtof` 同输入同路径，逐点同源）；③ 14 支路 B **对照路**锚点：`part_moved.xyz`(8862 点) 经 `5e-5/-0.06` 得投影 `2728×1748`、`ValidPixels=8459`（工具终端实测；float64 实算 8461、与 float32 有 ±1~4 点边界取整差，MinZ 同像素折叠 ~403 点属 R4 口径内正常现象，见 §6）；④ `xScale=0` 报错。**删除** `07 ValidPixels≈34122` 一条；`part_visible.xyz`/`part_template_visible.xyz` 已按 R4 裁定删除（PatMax 可见面数据出局），**不得**再作为验收锚点 |
| **U-005** | 三处 `fetchInput("Input", …)` 改 `InputImage` | 已落地为 `fetchMainInputCloud`（`InputImage` 优先 → 回落 `InputCloud`，`PointCloudToolWidget.cpp:375`），**保留不回退**；该回落实属**面板预览/采样点/原点/训练**，工具侧无对应回退（工具侧优先级见 2.2，二者一致） |
| **U-006** | — | 不变（两个新工具参数页/注册与 `InputCloud` 无关） |
| **U-007** | — | **更新（R4 裁定 2027-01-03）**：`step_plate_depth.png` 与 `step_plate_visible.xyz` 仍是支路 A 双路数据源；`part_depth.png` 仍是支路 B 深度路数据源；**`part_visible.xyz` / `part_template_visible.xyz` 已删除**（PatMax 可见面数据实测命中 0%，出局），支路 B 对照路改用 `part_moved.xyz` → 转换器（`5e-5/-0.06`），训练模板用 `part_template.xyz`。已删数据文件不得重新生成回数据目录 |
| **U-008** | ① 表内插 `cvt1/cvt2/cvt3/cvtsec/cvtreg` + 细栅格参数；② 8 条边 `toPin: Input → InputImage`；③ 验收「5 主工具 `toPin` 全是 `InputImage`」 | ① **不插转换节点、不写细栅格**；② 8 条受影响的点云边目标改 `InputCloud`（`07` e2/e3/e4/e6、`08` e6、`09` e1），`07` f3c/f4b 的 `NumUsedPixels→UsedPixels` 仍改；`06`/`10` 不动；③ 验收改「5 主工具 `toPin ∈ {InputImage, InputCloud}`，且 07/08/09 全为 `InputCloud`、14 全为 `InputImage`」；④ 14 两支路一律进 `InputImage`（A: `DepthImageSourceTool` / `PointCloudSourceTool→PointCloudToRangeTool(1.25e-3,-0.1)`；B: `DepthImageSourceTool(part_depth.png)` / `PointCloudSourceTool(part_moved.xyz)→PointCloudToRangeTool(5e-5,-0.06)`，R4 裁定后 B 对照路**不再"同栅格"**，见 §6 R4 行） |
| **U-009** | 契约/进度文档同步 | 合并本附录 §4、§5 的补丁；清掉 4 处「点云必须经转换节点」旧措辞 |
| **U-010** | — | 不变（`depthPath`/`colorPath` 仍只由 14 使用） |
| **U-011** | §5.3「本批期望（经细栅格转换）」回填 | 该列改「本批期望（双输入；07/08/09 直连 `InputCloud`，**基线=原值**）」；07/08/09 按原基线原值判定（不再有二次换算）；14 按 §5.3 A14 阈值，**但 A14 证据口径按 §6 新增行执行（不得用 decimals 默认值的 out/*.png 字节相同当证据）**；实跑 14 两支路并留 `out/14_*` |
| **§6-R1** | 细栅格规避 + 「若超判据先加细」 | 改记为「**已关闭**（双输入口径）：栅格化路径不再承载 07/08/09 回归，采样点/竞争策略问题与本批验收解耦」；残留项见本附录 §6 |

## 4. `doc/plugin-contract.md` 补丁（Dev C 合并，逐段替换）

**4.1 头部「v10 变更」第 1 条第 4 句**（现第 12 行 `点云不再直连 5 主工具，必须经 PointCloudToRangeTool 转成深度图后接入。`）→
`5 主工具另有可选输入 InputCloud(PointCloud，optional=true, visibleByDefault=true)，声明顺序固定 InputImage → InputCloud → ColorImage；两路取值 InputImage 优先且不回退（见 §4.2.1）。点云可直连 InputCloud（无栅格损失），需要深度图时由 PointCloudToRangeTool / DepthImageSourceTool 显式产生。本批示例：07/08/09 点云直连 InputCloud，14 两支路走 InputImage。`

**4.2 §4.2 第 5 条末句**（现第 287~288 行 `…的 InputImage 即该类型，是深度图进入 3D 算法链的**唯一边界**（适配约定见下）。`）→
`…的 InputImage 即该类型，是深度图进入 3D 算法链的唯一边界；同时保留 InputCloud(PointCloud) 直连入口，二者互斥取值（适配约定见 §4.2.1）。`

**4.3 §4.2.1 约定 1、3、4 改写并补 5**（现第 305~313 行）：

1. （原文保留，文案表由 4 条扩到 **7 条**）新增 3 条：`InputImage 与 InputCloud 同时连接，请只连接一路`（判定排最前）／`输入终端 InputCloud 没有点云数据`／`缺少输入：InputImage（深度图）或 InputCloud（点云）均未连接`。
2. （原文不变：不隐式猜尺度）
3. 改为：**`ColorImage` 只做尺寸校验，且只在 `InputImage` 路径**：尺寸与深度图不符即 `ToolError`，不静默忽略；`InputCloud` 路径不校验 `ColorImage`（点云无像素尺寸）。
4. 改为 **双输入解析优先级（冻结；`in` 里"有键且有值"才算连了）**：

   ```cpp
   // 两键都在       → false，文案「InputImage 与 InputCloud 同时连接，请只连接一路」（先判）
   // 只有 InputImage → fetchRange → (含 ColorImage 时) 同宽高校验 → toPointCloud() → 空判；
   //                   四条文案不变，且【不回退】InputCloud
   // 只有 InputCloud → fetchCloud 直接作 FPointCloudPtr（不投影/不栅格/不猜尺度）
   // 两者皆无       → false，文案见上第 7 条
   ```
5. 改为：**反向进入**：需要"点云 → 深度图"时走 `PointCloudToRangeTool`（ScaleOffset 投影、同像素取 **MinZ**，`xScale/yScale == 0` 直接报错，尺度显式给）。它是转换器，**不是** 5 主工具点云输入的唯一通路。

**4.4 §5 增补**（插在「连接规则」第 6 条之后）：`7. 5 主工具主输入为 InputImage(RangeImage)、备用入口为 InputCloud(PointCloud)，两者 visibleByDefault=true，声明顺序固定 InputImage → InputCloud → ColorImage（节点引脚序）；两路只能连一路（同时连按配置错误报 ToolError），取值优先级与错误文案见 §4.2.1。`
**§5.2 末尾加一句**：`InputCloud 是普通 PinType::PointCloud 输入终端，FRecord / PortConfig 结构无改动；两路都连时记录树按终端名各自成键。`

## 5. 其余文档的旧措辞（Dev C，与 U-009 同槽）

| 文件:行 | 现状 | 动作 |
|---|---|---|
| `doc/plugin-contract.md:12` | 点云不再直连… | 按 4.1 替换 |
| `doc/plugin-contract.md:287-288` | InputImage 是唯一边界 | 按 4.2 替换 |
| `doc/plugin-contract.md:305-313` | 约定 1/3/4 | 按 4.3 改写 |
| `doc/update-plan-vtk-record.md:305` | 点云不再直连 5 主工具，统一经 `PointCloudToRangeTool`… | 改为「点云可直连 `InputCloud`，深度图路径经 `PointCloudToRangeTool`；07/08/09 走 `InputCloud`，14 双支路走 `InputImage`」 |
| `doc/p1-03-task-cards.md` §0.3/§2.1/§2.3/§5.3/§6-R1 及 U-002/U-003/U-005/U-008/U-009/U-011 | 见 §3 | 按 §3 逐行改；其余卡不动 |
| `App/Examples/README.md` / `doc/prd-update-remaining.md` | 已按新口径写（U-008/U-009 已落） | 仅回填实测数值，措辞无需再改 |

## 6. 残留风险

| 风险 | 影响 | 应对 |
|---|---|---|
| 14 支路 A 对照路依赖 `visible_surface` 的 `x0=y0=-0.1` 与 `H=1.25e-3`、支路 B 两路依赖 `5e-5/-0.06` 与工具参数**逐位一致** | 不一致则对照路掉点、双路对不上 | U-003 验收锚定（P2① 归一后）：A 路 `161×161 / ValidPixels=25921`；B 路**深度路 = 对照路 = `2728×1748 / ValidPixels=8459`**（生成器对落盘 `%.6f` 文本栅格化，与工具 `strtof` 同输入同路径，PNG 有效像素数与工具 ValidPixels 相等；float64 实算 8461 与 float32 有 ±1~4 点边界取整差，MinZ 同像素折叠 ~403 点属正常）。数字不符先查这几个常量 |
| **5 主工具两路同时连线**（`InputImage` + `InputCloud`）——已裁定，**已冻结** | 静默选一路会让用户误以为在用点云 | 主理人裁定（2027-01-03）采纳"不接受同时连接"：两键都带值时返回 `ToolError` + `InputImage 与 InputCloud 同时连接，请只连接一路`（文案 2.3#1，判定先于两条单路分支）。连带结论：单路工程、14 两支路均不受影响；`inputCloudFromRange` 实现里这条判定**必须写在 `InputImage` 分支之前**，否则永远不会命中 |
| 07/08/09 不再经过 `RangeImage` | 深度图路径的覆盖只剩 14 | 14 支路 A 覆盖 PlaneFit/Height/Volume/Section，支路 B 覆盖 Registration → 5 工具全覆盖；U-011 必须实跑 14 两支路并留 `out/14_*`，**不得**靠 07/08/09 代证 |
| **A14 支路 B（PatMax）两路产出不可能逐字节相同** | 实测 `out/14_depth_B_patmax.png` ≠ `out/14_cloud_B_patmax.png`，而支路 A 四对逐字节相同。原因是 FPFH 随机采样 + RANSAC 的**固有多盆地散布**（R4 实测命中率仅 30~50%；U-011 的 09 三遍 Rz = 17.5104 / 18.2721 / 20.9023，跨 3.4°），与 20 µm 量化无关 | **A14 判据终版（2027-01-03 终裁，覆盖 task-cards §5.3 原 PatMax 行；U-011 实测证伪点值判据后修订）**：两路**各跑 3 次**、按区间比区间——**硬门禁 = `score` 全 1.000 + 平移差 ≤1.5 mm**；`Rz ∈ [17°, 23°]`（±3°）且两路同口径（各在窗内、按区间记录，不逐值卡）。**依据**：PatMax（FPFH 随机采样 + RANSAC）的 Rz 固有多盆地散布（R4 实测 30~50% 命中；09 三遍 17.51~20.90 跨 3.4°），而 score/平移/tz 全场景稳定；09 数据与参数与 HEAD **逐字一致（仅终端改名）**，非回归；历史 `±0.6°` 区间源于单次运行抽样，**不作门禁**。平移差由 ≤1 mm 放宽至 **≤1.5 mm**（盆地间差异实测 0.85~1.02 mm，1 mm 口径在盆地变动下会抖动）。U-011 实测回填：14B 三遍字节级全同，`Bd Rz=21.0586 / Bc Rz=21.9667`（均在窗内）、平移差 1.02 mm、score 全 1.000 → 达标。禁止单次差值、禁止字节比对；支路 A 的字节相同仅作辅证，主证仍是 decimals ≥7 的读数。U-011 运行预算 **14 共 7 遍**（A 路 1 + B 路 2×3） |
| **09 回归判据口径（2027-01-03 终裁，替代 §5.3 的 Rz 点值判据）** | 09 三遍实测 `Rz = 17.5104 / 18.2721 / 20.9023`（score 全 1.0、平移 ≤1 mm、`tz` 恒定 0.0047）——原「`Rz ≈ 20.0°±0.6°`」点值判据窄于 RANSAC 固有散布，属判据缺陷非回归 | 09 门禁：`score = 1.0000`；平移差 ≤1 mm（对基线 `(0.0298, -0.0103, 0.0047)`）；`tz = 0.0047`；`Rz ∈ [17°, 23°]` **记录不逐值卡**。09 数据/参数与 HEAD 逐字一致（仅终端改名），Rz 散布为 PatMax 固有行为，记录区间供后续批次对照 |
| PatMax 在可见面点云上收敛差（原 task-cards §6-R4）——**已裁定（2027-01-03），已关闭** | 可见面数据（`part_visible` / `part_template_visible`）上 PatMax 命中 0%（R4 实测），原方案不可行 | **最终方案（冻结）**：14 支路 B = **完整 `part_moved.xyz`** 经 `PointCloudToRangeTool(xScale=yScale=5e-5, xOffset=yOffset=-0.06, zScale=2e-5)` → `InputImage`；训练模板 **`part_template.xyz`** + **09 成熟参数（整组 23 项照抄 09）**；可见面数据文件已删除、出局。**对照路与深度路同栅格同口径（均 `5e-5/-0.06`，方案①）；P2① 后双路 mask 差/dz 差已归一消除（8463→8459），仅剩 Rz 稳态微移，见上行 A14 判据行** |
| MaxZ（顶视相机看顶面）与 MinZ 互为镜像 | 若后续有"顶视"语义需求（如倒装工件），当前 MinZ 口径无法直接表达 | **遗留观察项（2027-01-03 登记，本轮不改实现/不加参数）**：MinZ 语义 =「传感器在原点沿 +Z 视线方向的最近表面」，实现与注释一致、不视为缺陷；14 两路已统一按此口径生成。需要 MaxZ 时再立专项（属 P1-02 的 FarthestZ/MeanZ 一族） |
| **A14 双路一致性的证据精度不够**（实测发现） | 14 的 `FormatTool` `decimals` 只有 4/5/6：高度 4 位 = **0.1 mm 步长**，对 ≤0.2 mm 的阈值只剩 2 级分辨率；rms 5 位 = 10 µm，对 ≤5e-5 m 只剩 5 级。深度路 16 位量化误差 ≤10 µm，于是两路文本常**逐字节相同**——"相同"既可能是真一致，也可能把 0.1 mm 的差吃掉了 | **已冻结（2027-01-03 裁定）**：**交付版 14 的 `decimals` 不改**；U-011 复核时把相关 `FormatTool` 的 `decimals` **临时提到 ≥7**（或直接读终端数值）比对，**报数必须标明所用 decimals**，**禁止**以 `out/*.png` 字节相同作为通过依据。**U-011 取证结论（回填）**：A 路按九位小数比对，两路差 `1e-8 ~ 1e-6` 量级，与 16U 量化噪声一致 → 支路 A 双路一致性成立 |
| **14 原未输出 `PlaneOffset`**，而 §5.3 A14 有「偏移差 ≤0.2 mm」判据 | 该判据原**无证据来源**（`fmtAd0/fmtAc0` 只接 `ResidualsRMS`/`NormalZ`） | **已冻结（2027-01-03 裁定，采方案①）**：Dev C 改 `14_深度图驱动3D检测.vfproj`，给 `fmtAd0`/`fmtAc0` 各增一路 `fitAd.PlaneOffset`/`fitAc.PlaneOffset` 并把 format 串补上偏移项（建议 `rms={0} nz={1} off={2}`，短文本不裁切），`PlaneOffset` 随平面结果出图；U-011 按 decimals ≥7（或读终端值）复核。README 的 14 阈值清单需同步补「偏移差 ≤0.2 mm」（原清单漏了它，也漏了截面「顶点差 ≤1 mm」） |

**不变项重申**（禁止顺手改）：终端改名 `OutputProfile` / `UsedPixels` / `Result` / `TrainImage` / `TrainRegion` 与
其 `visibleByDefault=false`；`VF_PLUGIN_API_VERSION = 10`；`Result` 键集合 = 该工具除 `Output`/`Result` 外全部输出
终端名（高度 15、体积 5）；两个新工具的 typeId / 中文名 / JSON 键；§2.4 文件所有权与构建锁；四条铁律
（简洁为荣、关键处中文注释、契约冻结、交付必须落盘）。
