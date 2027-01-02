# VisionFrame 增量 PRD：完成剩余更新项（终端 / Record / 工程布局 / 3D 工具对齐 VP / 深度图数据层）

> 版本 v1.0（2026-12-31）｜产品：许清楚｜输入：`doc/update-plan-vtk-record.md`（§2.2/2.3/2.4/2.6/2.7/2.8/2.9、阶段 1~6）、`doc/range-image-format.md`（v1.1）、`doc/plugin-contract.md`（写作时为 v8，现行 v10）、`doc/vp-3d-api-reference.md`
> 项目信息｜Language: 中文｜技术栈: C++ / Qt 5.14.2 / CMake / VTK 9.3（仅显示层）/ PCL / OpenCV｜Project Name: `visionframe_update_remaining`｜本文只定增量范围与验收，接口细节以插件契约为准

## 1. 增量目标与范围边界

**目标（一句话）**：把主计划中所有「待做」项一次做完并验证——终端模型与 Record 体系落地、工程级布局可存可恢复、3D 工具的面板/参数/结果/记录语义对齐 VisionPro，同时把深度图数据层定稿实现，使后续接 3D 相机只需补采集插件。

**已完成（不在本轮范围）**：阶段 0 VTK 编译安装；阶段 3 VTK 接入约定；VtkCloudView 全量能力（点云/面片/3D 图形/拾取拖拽/自动 LOD/XYZ 坐标轴/PointCloudView 切换/显示偏好统一/旧 PointCloudCanvas 移除）；阶段 1 的「3D 面板添加终端改用 TerminalPicker + takePortsChanged」；阶段 5 五个主工具的 VP 口径参数与页签（契约 v8）。

**本轮不做**：3D 相机/传感器 SDK 接入与采集插件（`IFrame3DSource` / GenTL / 相机回放源）；VisionPro 式全局脚本（Job/ToolGroup 脚本）；完整空间树编辑 UI、标定 / 手眼 / 多相机拼接；非 5 主工具的扩展工具只统一骨架，不逐项对齐 VP 语义。

**唯一硬要求**：算法工具对齐 VisionPro——3D 工具的语义（参数、结果、记录键、页面结构）按 VP 9.5 口径，不再兼容旧 3D 参数键（已确认）。

## 2. 用户故事

1. **应用工程师**：打开一个旧工程，终端、隐藏状态、自定义显示名与连线都不丢；给 ToolBlock 加一个输入并绑定子图里的终端，节点端口和终端页立刻同步。
2. **应用工程师**：在 3D 工具面板点「执行」试运行，主显示窗口马上就是同一条记录（不用再选一遍）；点取消则回到进入前的样子。
3. **应用工程师**：工程 A 用 2×2 四窗（两路点云、两路图像），工程 B 只有一个窗；来回切换，相机角度、列数、每窗绑定的记录都各自保持，重启后还在。
4. **算法工程师**：照 VisionPro 手册配 3D PatMax（训练区域/原点/运行参数/搜索区域），参数名、结果项（ID/Score/Coverage/Clutter/位姿）与 VP 一致；在 3D 视窗拖训练框，松手即重算。
5. **算法工程师**：用一份 16bit 深度 PNG + sidecar JSON 跑平面/高度/体积/截面，结果与同场景点云路径一致，并能在 3D 里看高度面、一键转点云。
6. **现场工程师**：面板页签与结果表样式统一、长参数名不截断、执行中有明确状态反馈，不会误点。

## 3. 需求池

| 编号 | 需求 | 验收要点（可测） |
|---|---|---|
| **P0-01** | 终端字段与稳定 ID：`FTerminal` 补 `id`(GUID)/`name`/`label`/`description`/`owner`/`optional`/`visibleByDefault`；节点终端集合 `NodeTerminals` 统一构建 | 改显示名只改 `label`，连线与记录路径仍按 `id` 有效（不断链）；旧工程加载终端齐全 |
| **P0-02** | `PortConfig` 迁移：改为 `hiddenIds/extraTerminals/labels`；旧 `.vfproj` 的 `removed/extra/labels` 按 name→id 映射自动迁移 | 旧工程打开后隐藏/追加/自定义名状态一致；保存后写新格式 |
| **P0-03** | 终端单一入口 `TerminalOps::apply(nodeId, op)` 覆盖 增/删/隐藏/改名/改值/改类型，完成后发 `terminalsChanged(nodeId)`；`IToolEditorHost` 暴露 terminals/add/remove/rename/setValue/setVisible；`PointCloudToolWidget` 实现 `takePortsChanged()` | 面板与节点右键任一处修改，节点端口、面板终端页、显示下拉、RecordStore 关联列表在同一时刻一致；运行中提示「停止后重建连线」 |
| **P0-04** | 普通工具终端只读（不可追加，移除 `PortConfig.extra` 语义）；ToolBlock 补齐 `Inputs/Outputs` 独立存储（Name/Type/Description/Value/ID）+ `binding` 指向子图终端；对外终端 = 自动推导 + 用户定义，集合变更自动同步 | ToolBlock 加输入/输出→绑定→子图改动后对外集合同步；重名/非法标识符校验生效；保存/加载往返一致 |
| **P0-05** | 终端页 VP 风格：列 = 名称/方向/类型/值（读 RecordStore）/描述；面板「添加终端」与节点右键（添加输入/输出、隐藏、重命名、删除）共用同一按类型分组的终端树，已显示项置灰 | 三处入口为同一对话框实现；ToolBlock 行可增删改与改值，普通工具行仅可显示/隐藏与改显示名 |
| **P0-06** | Record 数据层：`FRecord{key,path,type,usage,value,children,version}` + `RecordStore`（每 TaskItem/会话一个）；`usage = Current/LastRun/InputRef/OutputNew/Diagnostic`；`nodeRan(nodeId, inputs, outputs, policy)`、`record(path)`、`recordUpdated(path)`/`storeReset()` 监听接口 | 一次运行生成树：`InputXxx`(InputRef) + `OutputXxx/ResultXxx`(OutputNew)；每节点只保留最新 LastRun，历史不累积 |
| **P0-07** | 引用/新建由工具决定：`FrameToolBase::outputByReference(pin)`（默认 false）；输入终端一律引用上游记录（不深拷贝），输出默认新建，透传/统计类可声明引用 | 透传测试工具运行后：其输出记录指针 == 上游输入记录指针 |
| **P0-08** | 试运行与主显示同引用：`EditorToolHost` 写同一 `RecordStore`（preview 标记）；`ImageDisplayWidget` 与 `PointCloudToolWidget` 下拉同源（path 与 `FRecordPtr` 一致），选中项存 path；确定提交为 LastRun、取消恢复进入前快照；终端页值列读记录 | 面板执行后主显示可见同一记录；两处任选其一另一处高亮同一记录；取消后主显示回到进入前；主显示运行后自动刷新且旧 LastRun 可回看 |
| **P0-09** | 工程级 UI 布局：`ui` v2 = mainWindow + `displays{columns,active,cards[recordPath,kind,camera,view,cloud]}` + `pointCloudDefaults`；去掉 `DisplayPrefs` 进程级静态共享→工程会话 `UiPrefs`；`MultiDisplayWidget` 增 `addDisplay/removeDisplay/setColumns/serialize/restore/clearDisplays`；新建/打开/切换工程应用布局，老工程回退 1 窗 | A/B 两工程的窗口数、列数、记录绑定、相机角度、显示偏好各自保存，来回切换互不干扰，重启后保持 |
| **P0-10** | 3D 面板骨架统一：内嵌显示改 `VtkCloudView`，「显示结果」开关 + 记录下拉（来自 RecordStore）；5 主工具按 §2.6 页签结构（PatMax：训练参数/训练区域/原点/运行参数/搜索区域/图形/结果；平面/高度/体积/截面按各自 VP 页签），其余 3D 工具统一 设置/图形/结果/终端 | 21 个 3D 工具面板均无自绘画布、记录下拉非空且与主显示同源；页签与 §2.6 一致 |
| **P0-11** | 3D 工具语义对齐 VP（按 `vp-3d-api-reference.md` 逐项）：平面估计（FitMethod×ZLookupMethod×RobustFit、PlaneDirection、ResidualsRMSThreshold、RegionMode/InputImageMask）｜高度（BasePlane 外部输入、PlaneSide、高度过滤、LowTail/HighTail/StdDevMult、Histogram、PixelCounts）｜体积（BasePlane、PlaneSide、MinimumHeightThreshold→Volume/PixelCounts）｜截面（2D 仿射矩形区域、算子集合与 Tolerance/Status、OutputProfile）｜3D PatMax（训练/原点/运行参数/搜索区域、结果 ID/Score/Coverage/Clutter+位姿）；结果图形（位姿轴、边界框、训练模型）与图形页开关联动；PatMax 支持 `NumberToFind>1` 多实例 | 与 VP 对照表逐项签核（参数名/结果项/记录键/图形键）；示例 07 位姿不回归（rz≈17.6°、score≈1.0）；多实例返回 N 个结果且 ID 唯一；拖训练/搜索框后重算，结果图形随记录刷新 |
| **P0-12** | 构建与冒烟：全量 Release 构建通过；headless 示例 05/06/07 输出与当前一致；算法/工具程序集不含 Qt/VTK 依赖 | 构建 0 error；示例数值在既有阈值内；依赖检查通过 |
| **P1-01** | `FRangeImage` 数据层（按 `range-image-format.md` v1.1）：depth float32（米、NaN 无效）、ScaleOffset/Pinhole、zScale/zOffset/invalidRaw、coordinateSpace/hasPose、timestamp/frameId/encoder、`toPointCloud/fromPointCloud`；新增 `PinType::RangeImage`（枚举末尾追加）；头文件同步 `Include/include` | 单元测试：未标定图转点云失败并给原因；无效像素往返仍为 NaN；已有 PinType 取值不变 |
| **P1-02** | 转换工具：`RangeToPointCloudTool`（带对齐彩色）、`PointCloudToRangeTool`（默认取最小 Z，可配 farthest/mean）；`DepthToCloudTool` 改为复用 `FRangeImage` | 往返误差在 1 像素/尺度精度内；同像素竞争策略可切换并有用例 |
| **P1-03** | **已实现（2027-01-02，契约 v10，待 U-011 实测回填数值）** 3D 工具深度图输入：5 主工具为**双输入**：`InputImage`(RangeImage，必填) + 可选 `InputCloud`(PointCloud，直连点云) + 可选 `ColorImage`(Image，本批只做尺寸校验，且只在 `InputImage` 路径)；需要深度图时经 `PointCloudToRangeTool` 显式栅格化（不隐式猜尺度），点云可直接连 `InputCloud`（口径见 `doc/p1-03-contract-addendum.md`）；新增 `DepthImageSourceTool`（16U/32F 单通道 PNG + 可选对齐彩图，参数全显式）；终端/记录键改名 `Profile`→`OutputProfile`、`NumUsedPixels`→`UsedPixels`，新增 `Result`/`TrainImage`/`TrainRegion`；宿主路径键加 `depthPath`/`colorPath`。**口径变更**（按冻结决策，见 `doc/update-plan-vtk-record.md` §3.1）：**不做旧工程兼容**、不写旧名→新名映射，示例 `07/08/09` 已改为 `InputCloud` 直连（基线=原值）、新增 `14_深度图驱动3D检测`（支路 A 深度 PNG vs 可见面点云、支路 B 完整点云细栅格转换，两支路进 `InputImage`） | 深度图驱动的平面/高度/体积/截面/PatMax 结果与点云路径一致（A14 阈值：法向差 ≤0.1°、rms 差 ≤5e-5 m、偏移差 ≤0.2 mm、高度 min/max/mean 差 ≤0.2 mm、`UsedPixels` 相对差 ≤1%、体积相对差 ≤2%、截面 rmse 差 ≤5e-5 m、顶点差 ≤1 mm、PatMax 按 R4 裁定弃用可见面数据：连跑 3 次，硬门禁 = score 全 1.000 + 平移差 ≤1.5 mm，09 与 14 的 Rz 均 ∈ [17°,23°]（点值判据证伪：PatMax 固有多盆地散布 ±3°））；点云输入路径回归见 A17 基线。**实测数值待 U-011 回填**；原「旧点云工程不改也能跑」一条按冻结决策作废（终端名直接改名、示例已重建；点云侧改连 `InputCloud`，无需转换节点） |
| **P1-04** | 空间树最小内核 `FCoordinateSpaceTree`：Root/Sensor3D/Raw2D 默认树、addSpace/transform(from,to)/selected3D/selected2D/JSON 序列化；`FRangeImage`/`FPointCloud`/2D/3D 图形携带 spaceName 与共享树 | 变换合成/求逆/往返单测通过；默认树行为与现单空间等价，现有示例与工程不受影响 |
| **P1-05** | 深度图显示：2D 灰/伪彩（NaN 透明）可叠加对齐彩色与图形；3D 由深度栅格+尺度生成高度面/有序点云，复用 VtkCloudView 交互/相机/图形；显示偏好进工程 `ui` | 同一深度文件 2D 与 3D 均正确（无效区不产生假点）；切记录不丢相机 |
| **P1-06** | 深度文件回放：深度 PNG/TIFF（16/32bit）+ `<prefix>_depth.json` sidecar + 对齐 `_color/_gray`；裸 PNG 无 sidecar 时必须由用户填 model/尺度/invalidRaw（给默认，不静默猜） | 16bit 以 `IMREAD_UNCHANGED` 读回与原值一致；缺 sidecar 时界面强制填写 |
| **P1-07** | UI 界面优化：页签/留白/控件高度/字号统一；长参数名省略 + 悬浮提示；对话框尺寸位置记忆（入工程 `ui`）；加载/执行/超时状态反馈（禁用 + 文本，不强依赖进度条）；快捷键一致（Enter 应用、Esc 取消、F5 执行） | 走查 3D 面板与显示设置无错位/截断；执行中按钮不可点、可取消（按既有超时语义） |
| **P2-01** | 逻辑工具补齐（§2.9 清单）：数学/表达式、AND/OR/NOT、Select、常量/变量(Set/Get)、计数器、ForEach（多结果/点云列表）、字符串/JSON、计时 | 每个工具有 headless 用例；不引入脚本节点 |
| **P2-02** | 3D 视窗增强：标签文字（billboard）、半透明面片填充、点击坐标轴吸附、鼠标坐标显示 | 视觉走查 + 截图对比 |
| **P2-03** | 拼接/重渲染参数补齐 VP 口径：OutputEnable/OverlapMode/ScaleMode/XYMode/ZMode/OutputSpaceName3D 等 | 参数可读写并有 headless 用例 |
| **P2-04** | 精度补齐：ExtractCornerV2 精确算法、PixelCountsDiagImage 诊断图、saveTrainedVisionDataInResults 等「仅保存」项落地 | 诊断图与 VP 同名同义；角点精度用例 |
| **P2-05** | 文档与测试资产：`plugin-contract.md`（记录契约/终端通知/UI 状态，契约版本对齐）、`3d-tools-plan.md`、`graphics-plan.md` 同步；阶段 6 兼容性与测试报告 | 文档与实现一致；报告含检查清单 |

## 4. 验收标准清单

- [ ] A1 旧工程打开：终端/隐藏/自定义显示名/连线/旧 `ui` 无回归，保存后写新格式
- [ ] A2 三处终端入口为同一对话框实现；任一处修改后节点端口、面板终端页、显示下拉、记录关联即时一致
- [ ] A3 改名不断链（按 ID 引用）；运行中变更给出提示并在停止后重建
- [ ] A4 ToolBlock 可定义输入/输出并绑定子图终端，保存/加载往返一致；普通工具不可追加终端
- [ ] A5 面板试运行记录与主显示为同一 `FRecordPtr`；两处同步高亮；取消回滚、确定提交
- [ ] A6 透传工具输出记录与上游输入为同一指针；每节点只保留最新 LastRun
- [ ] A7 两工程各自保存窗口数/列数/记录绑定/相机/显示偏好，来回切换与重启后保持
- [ ] A8 无进程级静态显示偏好残留，切换工程后新画布取当前工程值
- [x] A9 21 个 3D 工具面板统一骨架并内嵌 VtkCloudView，记录下拉来自 RecordStore（批次 F 验收通过：四页签骨架 + 无 paintEvent + 下拉走 `RecordStore::find`）
- [ ] A10 5 主工具参数/结果/记录键/图形键与 `vp-3d-api-reference.md` 逐项签核通过（**部分通过**：参数/结果/图形已对齐；记录键差异表见 `doc/update-plan-vtk-record.md` 阶段 5 进度节，改名随 P1-03 一批做）
- [x] A11 示例 07 位姿不回归；`NumberToFind>1` 输出 N 个唯一 ID 结果（批次 F 验收通过；多实例独立工程 `Count=2`、ID 0/1 唯一、`Result1`=最高分）
- [x] A12 训练/搜索区域、截面矩形、平面采样点在 3D 视窗拖动后写回参数并重算（2026-12-31 用户 GUI 手测通过）
- [x] A13 FRangeImage 单测（尺度/无效值/往返/未标定失败）通过；已有 PinType 取值不变（`RangeImageTest` 33 项 + 9 条 static_assert）
- [ ] A14 深度图驱动 5 主工具结果与点云路径一致；点云输入路径回归通过（P1-03 实现、示例 14 双路对照与数据已落盘；阈值见 P1-03 行；**数值待 U-011 headless 实测回填后勾选**）
- [ ] A15 空间树单测（合成/求逆/序列化）通过；默认树与现单空间等价
- [ ] A16 深度图 2D/3D 显示正确（含对齐彩色、无效区）；裸 PNG 缺 sidecar 时要求填尺度
- [x] A17 全量 Release 构建 0 error；headless 05/06/07 不回归；算法/工具程序集无 Qt/VTK 依赖（clean-first 0 error；05/06/07/08/09 数值对 `App/Examples/README.md`；dumpbin 无 Qt5Gui/Widgets/vtk 泄漏）
- [x] A18 契约文档同步且版本一致（记录契约 + 终端通知 + RangeImage/UI 状态一次 bump）（代码与文档同为 v9，`RangeImage.h`/`VtkCloudView.h` 等导出头与源一致；**P1-03 再次 bump 至 v10**：契约/阶段进度/PRD/交接四份文档已同步终端改名、`InputImage`、`Result`/`Train*`、两个新工具与 `depthPath`/`colorPath`）

## 5. 待确认问题（均有默认方案，未回复按默认执行）

1. **3D PatMax 多实例（`NumberToFind>1`）**：建议「迭代剔除最佳位姿 + 去重」实现，上限 8 个，受 Timeout 约束。默认：按此实现；若判定工期风险大，则按 N=1 交付并在结果/文档标明限制。
2. **试运行是否实时推主显示**：建议「是」——同引用即时可见、取消回滚（§2.2）。默认：是。
3. **布局保存粒度**：建议保存主窗口 + 多显示卡片完整状态 + 工具对话框尺寸/位置，不做停靠布局重构。默认：按此。
