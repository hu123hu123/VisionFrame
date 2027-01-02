# VisionFrame 开发进度交接（2027-01-02 更新）

> 本文是「换机继续开发」的总入口：现状、已完成、未完成、约定、环境依赖，一篇看完即可接着干。
> 详细方案见 `doc/update-plan-vtk-record.md`（阶段 0~6/5B）、`doc/prd-update-remaining.md`（P0/P1/P2 需求池与 A 项验收）、`doc/plugin-contract.md`（插件契约 v10）。

## 0. 一句话现状

- 分支 `master`，HEAD 已推 `origin/master`（见 `git log -1`）；插件契约 **`VF_PLUGIN_API_VERSION = 10`**（P1-03 bump）。
- PRD 的 **P0-01~P0-12 + P1-01 + P1-03** 已完成（批次 A~F、G）；A12/A9/A11/A13/A17/A18 已签，A10 部分通过，A14 待 U-011 实测回填。
- P1-03 已把 5 主工具改成**双输入**：`InputImage`(RangeImage，深度图) + 可选 `InputCloud`(PointCloud，直连点云) + 可选 `ColorImage`(Image)；终端/记录键按 VP 口径改名（`OutputProfile`/`UsedPixels`/`Result`/`TrainImage`/`TrainRegion`），新增 `PointCloudToRangeTool`、`DepthImageSourceTool`；**不做旧工程兼容**，示例 `07/08/09` 点云直连 `InputCloud`（基线=原值）、新增 `14_深度图驱动3D检测`（两支路进 `InputImage`）。双输入口径见 `doc/p1-03-contract-addendum.md`。
- 剩下的活：**P1-02、P1-06、P1-05、P1-04、P1-07**（转换工具补齐 → 深度文件回放 → 深度图显示 → 空间树 → UI 优化）、**P0-11 尾巴**、**P2-01~P2-05**，以及 P1-03 的 Batch 2 收口（U-011 全量门禁 + 基线回填）。

## 1. 已完成（按提交顺序）

| 批次 | 内容 | 提交 |
|---|---|---|
| A | 终端模型 v2：`FTerminal` 稳定 `id/label/description/owner`、`PortConfig` v2（`hiddenIds/extraTerminals/labels` + v1 迁移）、`TerminalOps` 单一入口、`NodeTerminals` 合成 | `1d72948` |
| B | `IToolEditorHost` 终端 v2 接口 + `NodeTerminalStore`/`TerminalOps`、`terminalsChanged` 回调、终端页 VP 列、`TerminalPicker` 分组、ToolBlock 用户终端统一 | `c4f7d5e` |
| C | Record 体系：`RecordStore`（记录树/版本/监听/预览提交回滚/载荷复用）、`outputByReference`、`TaskItem` pending 记录 drain、`EditorToolHost` preview/commit/restore | `1710203` |
| D | 显示接入 RecordStore：`ImageDisplayWidget` 下拉/取值读记录、`PointCloudToolWidget` 记录下拉同源、`RecordStore::currentPath` 主显示与面板同步 | `aa11590` `b867cbe` |
| E | 工程级 UI 布局：`ui` v2（`mainWindow`/`displays`/`pointCloudDefaults`/`toolDialogs`）、会话级 `UiPrefs`、`MultiDisplayWidget` 序列化与增删、`VtkCloudView` 偏好 provider | `bcd191f` |
| F | 深度图数据层 `FRangeImage` + `PinType::RangeImage` + 契约 v9（F1）；3D PatMax 多实例 `numberToFind>1`（F2.2）；21 个 3D 工具统一「设置/图形/结果/终端」四页签（F2.3）；评审修复与 `PortConfig.shownIds`（F 收尾） | `84e4029` `2720296` `6cdbd81` `8b32263` `51f953f` `0cf2bc5` |
| — | 3D 视窗手测修复：屏蔽 `vtkOutputWindow` 弹窗（只写 stderr）、`rebuildCloud` 按视线方向选 view-up 消刷屏；右键单击由直开设置改为上下文菜单（显示设置…/重置视角/标准视图 +X/+Y/+Z） | `28ea3f9` |
| — | 工程卫生：`.vscode/` 移出版本库并入 `.gitignore`；消 `PortConfigTest` 的 C4996 噪音；PRD 验收勾选回填；文档修正 09 位姿基线 | `ef3dcd2` `d758e69` |
| G | **P1-03**：5 主工具改**双输入**（`InputImage`(RangeImage) 深度图 / 可选 `InputCloud`(PointCloud) 直连点云 / 可选 `ColorImage`(Image)），边界由 `cloudutil::inputCloudFromRange` 单点换算（两路互斥，同时连报 `ToolError`）；终端/记录键改 VP 口径（`OutputProfile`/`UsedPixels`/`Result`/`TrainImage`/`TrainRegion`）；新增 `PointCloudToRangeTool`、`DepthImageSourceTool`；`TaskGraph` 路径键加 `depthPath`/`colorPath`；示例 `07/08/09` 改名（点云直连 `InputCloud`，基线=原值）+ 新增 `14_深度图驱动3D检测`（支路 A 深度 PNG vs 可见面点云、支路 B 完整点云细栅格转换，两支路进 `InputImage`，B 路口径见 task-cards §6-R4）+ `data3d` 深度 PNG/彩图/可见面点云；契约 bump **v10** 与四份文档同步 | 本批（待提交；任务卡 `doc/p1-03-task-cards.md`） |

### 本次新增的两个测试目标（`tests/`，顶层 `VF_BUILD_TESTS` 默认 ON，产物在 `build/Release/tests/`，POST_BUILD 自动拷依赖 DLL，不设 PATH 直接跑）

| 目标 | 断言数 | 覆盖 |
|---|---|---|
| `RangeImageTest` | 33 项 check + 9 条 `static_assert` | 未标定转点云失败+原因、尺度往返、NaN 无效像素往返、三种同像素竞争策略、Pinhole 换算、自动推导宽高、离群点/NaN/尺寸越界保护、对象复用复位、`hasPose`；`static_assert` 锁 `PinType` 取值 `Image=0…Plane=7`、`RangeImage=8` |
| `PortConfigTest` | 34 项 | 默认可见性、Show/Hide 落 `shownIds`/`hiddenIds`、JSON 往返（空配置也写 `shownIds`）、旧 v2 无键一次性迁移、新格式不迁移、v1 `removed/added` 迁移、迁移幂等 |

### 已验证的回归基线（headless，`App/Examples/`）

| 示例 | 期望（`App/Examples/README.md`） |
|---|---|
| 05 模板匹配与特征定位 | score=1.00 @(393,245)；matches=62；edges=20 angle=0.00；lines=5 angle=0.01；circles=1 r=46.4 @(320,300) |
| 06 点云预处理 | `06_cloud.pcd` 128272 B / 3879 点 |
| 07 平面高度体积 | 平面 `rms=0.00010 nz=1.0`；高度 `Hmin=-0.0004 Hmax=0.0304 mean=0.0051`；体积 `v=0.000196 u=8201 c=34122` |
| 08 截面 | `rmse=0.00007 topU=0.0580` |
| 09 3D 模板匹配 | 位姿 ≈(0.0298,-0.0103,0.0047)、**Rz ≈ 20.0° ± 0.6°**（真值 20°）、score=1.0、maxdev=0.0042 / meandev=0.0007 |

> 注：文档里早期写的 `rz≈17.6°` 是偏离真值的旧样本，已按 `App/Examples/README.md` 真值口径修正为 `20.0°±0.6°`。
>
> **P1-03 后的基线重测**：07/08/09 **直连 `InputCloud`**（点云直通、不经栅格，**基线保持原值判定**）；`14` 两支路进 `InputImage`，按 A14 阈值判定（判据见 `doc/p1-03-task-cards.md` §5.3 与 `doc/p1-03-contract-addendum.md`）；数值与 A14 实测值均由 **U-011 回填**（本表与 `App/Examples/README.md`、`doc/prd-update-remaining.md` 同步更新）。

依赖红线（`dumpbin -dependents`）：`FrameImageTools.dll` / `FramePointTools.dll` 不得出现 Qt5Gui / Qt5Widgets / vtk*。

## 2. 未完成（按建议顺序）

| 优先级 | 编号 | 任务 | 要点 / 验收 |
|---|---|---|---|
| 1 | **P1-02** | 转换工具 | `RangeToPointCloudTool`（带对齐彩色）、`PointCloudToRangeTool` 补 `FarthestZ/MeanZ` 竞争策略参数、`DepthToCloudTool` 改复用 `FRangeImage`；往返误差 ≤1 像素/尺度；竞争策略可切换 |
| 2 | **P1-06** | 深度文件回放 | 16/32bit PNG/TIFF + `<prefix>_depth.json` sidecar + 对齐 `_color/_gray`；裸 PNG 无 sidecar 必须由用户填 model/尺度/invalidRaw（给默认、不静默猜）；16bit 必须 `IMREAD_UNCHANGED` |
| 3 | **P1-05** | 深度图显示 | 2D 灰/伪彩（NaN 透明）+ 对齐彩色叠加；3D 由深度栅格 + 尺度生成高度面/有序点云，复用 `VtkCloudView`；显示偏好进工程 `ui`。验收 A16 |
| 4 | **P1-04** | 空间树最小内核 | `FCoordinateSpaceTree`：Root/Sensor3D/Raw2D 默认树、`addSpace`/`transform(from,to)`/`selected3D`/`selected2D`/JSON 序列化；数据携带 `spaceName` 与共享树。验收 A15 |
| 5 | **P1-07** | UI 界面优化 | 页签/留白/控件高度/字号统一；长参数名省略 + 悬浮提示；对话框尺寸位置记忆（入工程 `ui`）；加载/执行/超时状态反馈；快捷键 Enter/Esc/F5 |
| 6 | **P0-11 尾巴** | 记录键补齐 | `CombinedGraphics` 记录（需与「图形记录类型」一起建模，RecordStore 现只承载 NodeData）、平面估计器「采样点」图形类型（点集图形）、A10 的 VP 逐项签核表 |
| 7 | **P2-01** | 逻辑工具补齐 | 数学/表达式、AND/OR/NOT、Select、常量/变量(Set/Get)、计数器、ForEach、字符串/JSON、计时；每个工具要 headless 用例；不引入脚本节点 |
| 8 | **P2-02** | 3D 视窗增强 | 标签文字 billboard、半透明面片填充、点击坐标轴吸附、鼠标坐标显示 |
| 9 | **P2-03** | 拼接/重渲染参数补齐 VP 口径 | `OutputEnable/OverlapMode/ScaleMode/XYMode/ZMode/OutputSpaceName3D` 等 |
| 10 | **P2-04** | 精度补齐 | `ExtractCornerV2` 精确算法、`PixelCountsDiagImage` 诊断图、`saveTrainedVisionDataInResults` 等「仅保存」项落地 |
| 11 | **P2-05** | 文档与测试资产 | `plugin-contract.md` / `3d-tools-plan.md` / `graphics-plan.md` 同步；阶段 6 兼容性与测试报告 |

> **P1-03 已完成**（批次 G，见 §1）：原第 1 项已移出本表；仍待办的是它的 Batch 2 收口（U-011：全量 `--clean-first` 构建 + headless 跑 06/07/08/09/10/14 + §5.3 基线实测回填 + 依赖红线与旧名残留 grep），任务卡见 `doc/p1-03-task-cards.md` §5。

**本轮明确不做**（PRD 范围外，另立项）：3D 相机采集插件（`IFrame3DSource` / GenTL / 相机回放源）、标定 / 手眼 / 多相机拼接、空间树编辑 UI、`Include/lib/*.lib` 移出 git 跟踪（工程债，建议做）。

## 3. 约定与已定裁决（接手必读）

1. **开发阶段不做旧工程兼容**（用户 2026-12-31 指示）：终端/记录键 VP 改名直接改，完成后**重新生成 `App/Examples/` 下的示例工程**；不写加载器旧名→新名映射。原先「随 P1-03 迁移 + 加载器做旧终端名→新名一次性映射」的裁决据此作废。
   - 例外的数据格式迁移**保留**（属正常格式升级，不是旧工程兼容）：`PortConfig` v1→v2 / 缺 `shownIds` 键的迁移逻辑、`PortConfigTest` 照旧维护。
2. **契约冻结**：插件契约 `doc/plugin-contract.md`（当前 v10）。改接口/数据模型必须同步 bump `VF_PLUGIN_API_VERSION` 并写变更记录；`PinType` 等枚举只在末尾追加。
3. **程序集红线**：工具程序集（`FrameImageTools`/`FramePointTools`）只 Qt Core + OpenCV/PCL，**不得链接** Qt Widgets / VTK；界面程序集只 include 工具头、不 link 工具 DLL；公共头必须同时在模块 `CMakeLists.txt` 源列表与 POST_BUILD 拷贝中（同步到 `Include/include`）。
4. **终端可见性**：`visibleByDefault=false` 的终端只有显式 Show（进 `shownIds`）才在节点上出现；终端集合随参数变化的工具（如 PatMax `numberToFind`）参数变更后必须 `notifyPortsChanged()`。
5. **评审/验收关口**：改动走「实现 + 自测 → 代码评审 → 独立验收（构建 / 单测 / headless / 依赖检查）」，见 `doc/update-plan-vtk-record.md` §6 验收命令。
6. **四条铁律**：简洁为荣冗余为耻；注释只在关键处（中文，说明「为什么」）；契约冻结；交付必须落盘（文档 `doc/`、代码实际目录）。

## 4. 环境与构建

### 4.1 依赖路径（本机已齐；换机只需补 VTK，见 §4.3）

| 依赖 | 默认路径（`CMakeLists.txt` 变量） | 覆盖方式 |
|---|---|---|
| Qt 5.14.2 | `D:/Qt/Qt5.14.2/5.14.2/msvc2017_64/lib/cmake/Qt5`（`QT_DIR`） | `-DQT_DIR=...` |
| PCL 1.14.0 | `D:/PCL 1.14.0`（`VF_PCL_ROOT`） | `-DVF_PCL_ROOT=...` |
| OpenCV 4.1.2 | 仓库自带 `Include/opencv4120/x64`（`OPENCV_ROOT`；仅头文件入库） | 系统安装优先 |
| VTK 9.3.1 | `D:/VTK/install`（`VF_VTK_ROOT`，含 `bin/ include/ lib/`） | `-DVF_VTK_ROOT=...` |
| QTCommunication | `Include/QTCommunication`（仓库自带） | `-DVF_COMM_ROOT=...` |

### 4.2 构建与测试（Windows / Git Bash）

```bash
# 构建前必须清代理变量，否则 MSBuild 报 MSB6001
env -u https_proxy -u http_proxy -u HTTPS_PROXY -u HTTP_PROXY \
  "D:/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe" \
  --build build/Release --config Release --parallel
# 从头全量：追加 --clean-first
# 产物：App/VisionFrame.exe、App/Bin/*.dll、App/Bin/plugins/*.dll；导入库 Include/lib

# 单测（不设 PATH，DLL 已自动拷到 tests 目录）
build/Release/tests/RangeImageTest.exe
build/Release/tests/PortConfigTest.exe

# headless 冒烟（常驻运行，等输出文件尺寸稳定后 taskkill //F //IM VisionFrame.exe）
App/VisionFrame.exe --headless "App/Examples/03_3D点云检测/07_平面高度体积量测.vfproj"
```

- 生成器 Visual Studio 18 2026，`build/Release` 为现成构建目录（`CMakePresets.json`）。
- 构建会改写被 git 跟踪的 `Include/lib/*.lib`（二进制噪音），提交前用 `git checkout -- Include/lib/...` 还原，不要混进提交。
- 新增公共头需同时加入模块 `CMakeLists.txt` 的源列表与 POST_BUILD 拷贝（同步 `Include/include`），并随提交。
- `.vscode/` 已忽略，不入库。

### 4.3 换机：VTK 目录怎么搬

- **整拷 `D:/VTK` 过去即可用**（保持 `D:/VTK/install` 这个路径最省事：顶层 `CMakeLists.txt` 默认 `VF_VTK_ROOT=D:/VTK/install`）。实际构建只需要 `install/`（`bin/ include/ lib/ share/`，约 123 MB）；`src/ build/ build-ninja/ spike*/ *.log *.tar.gz` 是源码与中间物，不必拷（拷了也无害，只是体积大）。
- `install/lib/cmake/vtk-9.3/` 里的 cmake 包不含绝对路径（用 `IMPORT_PREFIX` 相对定位），所以 `install/` 换路径也能用，需配置时 `-DVF_VTK_ROOT=<新路径>`（或放在 D 盘同路径 `D:/VTK/install` 就不用改）。
- VTK 是 x64 `/O2`（SSE2 基线，无 AVX）编译，换 x64 CPU 无非法指令风险。运行期不需要 D:/VTK：63 个 `vtk*.dll` 已在构建时拷到 `App/`。
- 其它依赖（Qt / PCL / OpenCV 预编译包 / VS 2026）各机器已有，路径不一致时按 §4.1 用 `-D` 覆盖。

## 5. 下一步建议

1. 起 **P1-03 + 记录键 VP 改名** 一批（A14 前置，也是 P1-02/P1-05 的依赖；按 §3.1 直接改名，做完重新生成示例工程）。
2. 接着 P1-02 → P1-06 → P1-05 → P1-04 → P1-07，再做 P0-11 尾巴与 P2-*。
3. 开工前在 `doc/update-plan-vtk-record.md` 阶段 5B/阶段 6 的进度节登记本批范围与验收口径（沿用批次 A~F 的进度记录格式）。
