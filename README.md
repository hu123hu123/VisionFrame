# VisionFrame

VisionFrame 是一个基于 **Qt5 + OpenCV**（3D 工具另需 PCL）的可视化视觉任务框架。它以「蓝图」方式组织图像处理流程：从工具面板拖入工具节点（图像源、灰度、模糊、模板匹配、仿射变换等），在画布中连线构成数据流图，每个任务（Task）在独立线程中按拓扑顺序执行，运行中的节点会高亮显示。

## 功能特性

- 工具面板 + 蓝图编辑器 + 图像显示三栏式界面，页面可随意隐藏/合并
- 工具节点通过终端连线构成数据流图，按拓扑顺序执行
- 多任务（Task）管理，每个任务独立线程运行，支持运行态高亮（执行中/成功/失败）
- 内置工具（52 个）：
  - 图像采集：图像源
  - 图像处理：灰度化、图像滤波（均值/高斯/中值/双边）、二值化、形态学、图像增强、边缘检测（Canny/Sobel/Laplacian）、图像运算、色彩转换、直方图均衡、镜像翻转、图像缩放、仿射变换（XYZR）、图像截取、图像保存
  - 定位：模板匹配（形状匹配，支持旋转/缩放）、特征匹配（ORB+RANSAC）、斑点分析、边缘查找、直线查找、圆查找
  - 测量：像素统计、距离测量、角度测量
  - 逻辑：条件检测、条件分支、延时、格式化（输入终端数量按格式模板的占位符自动推导）、C# 脚本
  - 通信：通信发送、通信接收（独立程序集 `FrameCommTools`，需外部库 `QTCommunication`，见 [doc/comm.md](doc/comm.md)）
  - 3D：点云读取、点云保存、点云变换、点云合并、体素降采样、直通滤波、离群点去除、深度图转点云、点云转高度图、平面分割、平面拟合、欧氏聚类、几何体拟合（球/圆柱/圆）、直线拟合、截面提取、3D 模板匹配、点云比对、高度计算、体积计算、点云距离量测、平面角度量测（独立程序集 `FramePointTools` / `FramePointToolsUI`，需 PCL，见 [doc/3d-tools-plan.md](doc/3d-tools-plan.md)）
- 工具按 VisionMaster 分类组织：图像采集 / 图像处理 / 定位 / 测量 / 逻辑 / 通信 / 3D，工具箱条目带 SVG 图标
- 终端（Terminal）：右键节点把任一输出终端暴露为具名终端，在「终端」面板集中查看数值/图像结果
- 参数面板统一按 VisionPro 风格：顶部窄工具条（运行 F5 / 显示结果 / 状态）+ 左右分栏（左侧经典页签「设置 / 结果 / 终端」与灰底两列属性页，右侧图像显示窗口）+ 底部字段说明条（悬停/聚焦参数显示说明）；右侧显示窗口顶部带「记录」下拉，列出本工具全部输入/输出的图像/点云记录，选择哪条就显示哪条（VisionPro record 式切换，不重新执行）；3D 工具面板同样是左侧「设置 / 结果 / 终端」页签、右侧内置 3D 点云视窗（不再输出伪彩图；读取工具的结果页显示点数与 XYZ 范围）
- 项目保存/加载（`.vfProj`，JSON 格式，预留二进制切换）

## 目录结构

```
VisionFrame/
├── CMakeLists.txt              # 顶层构建脚本（含 Qt/OpenCV 依赖路径）
├── CMakePresets.json           # CMake 预设（Release / Debug，VS 生成器）
├── App/                        # 构建产物输出目录
│   ├── VisionFrame.exe         # 主程序
│   ├── FrameImageView.dll      # 图像显示 DLL（含 Q_OBJECT，需随 exe 放置）
│   ├── Qt5Core.dll 等          # Qt 运行期 DLL（构建后自动拷贝）
│   └── Bin/                    # 业务 DLL 输出（延迟加载）
│       ├── FrameToolBase.dll
│       ├── FrameCameraBase.dll
│       └── ...
├── Include/
│   ├── include/                # 对外公共头文件（构建后自动拷贝）
│   ├── lib/                    # 导入库 / 静态库（*.lib）
│   ├── opencv4120/             # OpenCV 4.12.0（include/ x64/bin/ x64/lib）
│   └── QTCommunication/        # 通信库 QTCommunication（include/ lib/ bin/），通信页面与收发工具用
│                               # 上游仓库：https://github.com/hu123hu123/Communication.git
├── FarmeToolBase/              # 工具基类库
├── FrameCameraBase/            # 相机基类库
├── FrameImageView/             # 图像显示与 ROI 绘制 DLL
├── FrameQueueTool/             # 任务间数据队列（enqueue/dequeue）
├── FrameImageTools/            # 图像处理工具集（源/模糊/灰度/模板匹配/仿射变换）
├── FramePointTools/            # 3D 点云工具集（21 个工具，PCL 算法，无 UI；含 CloudIO 轻量读写）
├── FramePointToolsUI/          # 3D 工具参数面板（统一 PointCloudToolWidget.ui）
└── VisionFrame/                # 主程序与蓝图编辑器/显示界面（含 2D/3D 显示）
```

## 构建环境需求

| 组件 | 版本 | 说明 |
| --- | --- | --- |
| 操作系统 | Windows 10/11（x64） | 仅支持 64 位 |
| Visual Studio | 2026（18）/ 2022 | 需安装「使用 C++ 的桌面开发」工作负载，MSVC v143 工具集 |
| CMake | ≥ 3.20 | 可用 VS 自带 CMake，或独立安装并加入 PATH |
| Qt | 5.14.2（msvc2017_64） | 需要 Core / Gui / Widgets 模块 |
| OpenCV | 4.12.0 | 使用 `opencv_world` 单一库 |

> 工程使用 C++20 标准；Release 配置也会生成 PDB 调试信息（`/Zi /DEBUG`），便于断点调试。

## 依赖路径说明

以下路径为构建脚本中的**默认值**，均通过 CMake 缓存变量管理，可在配置阶段覆盖（见下一节）。

| 变量 | 默认值 | 用途 |
| --- | --- | --- |
| `QT_DIR` | `D:/Qt/Qt5.14.2/5.14.2/msvc2017_64/lib/cmake/Qt5` | `find_package(Qt5)` 查找位置 |
| `QT_BIN` | `D:/Qt/Qt5.14.2/5.14.2/msvc2017_64/bin` | 拷贝 Qt DLL 的来源目录 |
| `QT_PLUGINS` | `D:/Qt/Qt5.14.2/5.14.2/msvc2017_64/plugins/platforms` | 拷贝 `qwindows.dll` 平台插件 |
| `OPENCV_ROOT` | `${CMAKE_SOURCE_DIR}/Include/opencv4120` | OpenCV 安装根目录 |
| `OPENCV_INCLUDE` | `${OPENCV_ROOT}/include` | OpenCV 头文件目录 |
| `OPENCV_LIB_DIR` | `${OPENCV_ROOT}/x64/lib` | OpenCV 导入库目录 |
| `OPENCV_BIN_DIR` / `OPENCV_BIN` | `${OPENCV_ROOT}/x64/bin` | OpenCV DLL 目录 |
| `VF_COMM_ROOT` | `${CMAKE_SOURCE_DIR}/Include/QTCommunication` | QTCommunication 通信库根（`include/` `lib/` `bin/`），源码见下方说明 |
| `VF_PCL_ROOT` | `D:/PCL 1.14.0` | PCL 1.14 安装根（含 `cmake/` `include/` `lib/` `bin/`），3D 工具用（`VF_WITH_PCL` 开关）；Linux 走 `find_package(PCL)` |

> OpenCV 目录需满足 `include/`、`x64/bin/`、`x64/lib/` 的结构（即安装版 layout）。工程默认使用 `Include/opencv4120` 内嵌目录。
>
> QTCommunication 通信库源码仓库：<https://github.com/hu123hu123/Communication.git>。仓库内 `Include/QTCommunication/` 只保留编译好的头文件、导入库与运行期 DLL（随仓库分发），需要改通信库本身时到上游仓库构建，再替换该目录或改用 `-DVF_COMM_ROOT=<路径>` 指向自己的构建产物。

## 如何修改依赖路径

有两种方式，推荐先用命令行 `-D` 覆盖（临时），确认无误后再改默认值（永久）。

### 方式一：命令行覆盖（临时）

配置时传入对应变量即可，例如把 Qt 换成 `E:/Qt/5.14.2/msvc2017_64`：

```powershell
cmake --preset Release --fresh `
  -DQT_DIR="E:/Qt/5.14.2/msvc2017_64/lib/cmake/Qt5" `
  -DQT_BIN="E:/Qt/5.14.2/msvc2017_64/bin" `
  -DQT_PLUGINS="E:/Qt/5.14.2/msvc2017_64/plugins/platforms"
```

替换 OpenCV 位置：

```powershell
cmake --preset Release --fresh `
  -DOPENCV_ROOT="D:/opencv/build/x64"        # 根目录下需有 include/ x64/bin/ x64/lib
```

### 方式二：修改构建脚本默认值（永久）

- Qt 路径：编辑根目录 `CMakeLists.txt` 中的 `QT_DIR_DEFAULT`（约第 62 行），以及 `VisionFrame/CMakeLists.txt` 中的 `QT_BIN`（约第 86 行）与 `QT_PLUGINS`（约第 87 行）。
- OpenCV 路径：编辑根目录 `CMakeLists.txt` 中的 `OPENCV_ROOT` / `OPENCV_INCLUDE` / `OPENCV_LIB_DIR` / `OPENCV_BIN_DIR`（约第 80–83 行），以及 `VisionFrame/CMakeLists.txt` 中的 `OPENCV_BIN`（约第 88 行）。

### 更换 OpenCV 版本的额外注意

工程针对 OpenCV 4.12.0 的 `opencv_world` 单库硬编码了文件名（位于根目录 `CMakeLists.txt` 约第 90–93 行）：

```cmake
IMPORTED_LOCATION_DEBUG    ".../opencv_world4120d.dll"
IMPORTED_LOCATION_RELEASE  ".../opencv_world4120.dll"
IMPORTED_IMPLIB_DEBUG      ".../opencv_world4120d.lib"
IMPORTED_IMPLIB_RELEASE    ".../opencv_world4120.lib"
```

换版本时需同步修改这些文件名（例如 4.7.0 对应 `opencv_world470.dll`），以及 `VisionFrame/CMakeLists.txt` 中 POST_BUILD 拷贝逻辑里的 DLL 名字（约第 95 行）。

## 构建步骤

### 命令行（PowerShell）

```powershell
# 1. 配置（首次构建，或修改 CMakeLists.txt / CMakePresets.json 后建议加 --fresh）
cmake --preset Release --fresh

# 2. 编译
cmake --build build/Release --config Release
```

生成产物：
- 主程序：`App/VisionFrame.exe`
- 业务 DLL：`App/Bin/`
- 库文件：`Include/lib/`，对外头文件：`Include/include/`

### Visual Studio

配置阶段结束后，直接双击打开 `build/Release/VisionFrame.slnx`，然后在 VS 中选择 `Release` + `x64` 配置生成。

> 若 `cmake` 不在 PATH 中，可用 VS 自带的 CMake 可执行文件，例如
> `D:\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`。

## 输出与运行

构建完成后，直接运行 `App/VisionFrame.exe` 即可，无需额外手动拷贝 DLL——构建脚本会在 POST_BUILD 阶段自动完成：

- Qt / OpenCV 运行期 DLL 拷贝到 `App/`（与 exe 同级）
- `qwindows.dll` 拷贝到 `App/platforms/`
- `FrameImageView.dll` 拷贝到 `App/`（含 Q_OBJECT，需随 exe 放置）

业务 DLL（`FrameToolBase.dll`、`FrameCameraBase.dll` 等）通过 `/DELAYLOAD` 延迟加载，程序启动后由 `main()` 中的 `SetDllDirectoryW` 从 `App/Bin/` 解析。

## 注意事项

- **仅支持 x64**：工程在配置阶段会校验目标架构，非 64 位将报错退出。
- **修改 `CMakeLists.txt` 后需重新配置**：新增编译选项/输出目录变更时，旧的 `build/Release` 可能残留旧缓存，建议删除该目录或使用 `--fresh` 重新配置。
- **Release 含调试信息**：Release 配置附加了 `/Zi /DEBUG /O2 /OPT:REF /OPT:ICF`，可正常断点调试，无需切换到 Debug。
- **依赖路径一致性**：Qt 的三处路径（`QT_DIR` / `QT_BIN` / `QT_PLUGINS`）应指向同一份 Qt 安装，避免配置、链接与部署三者不一致导致的运行错误。

## 界面

- 顶部：块（ToolBlock）选择 + 新建/删除 + 单步运行，右侧「通信」+「运行」大按钮；
  「通信」打开通信设置与测试弹窗（通道配置 + 报文监视 + 手动发送，见 [doc/comm.md](doc/comm.md)）；
  右侧「设置 / 布局管理 / 帮助」，**帮助 → 示例项目** 可一键打开 `Examples/` 下的示例
- 左侧：工具树，按 图像采集 / 图像处理 / 定位 / 测量 / 逻辑 / 通信 / 3D 分类，带图标
- 中间：蓝图编辑器（拖入工具或右键空白处添加；双击工具进参数/终端，双击容器进子图）
- 右侧：图像显示，窗口数量与排列都可自定义。
  排列与增删在顶部「布局」菜单：**显示排列**（1/2/3 列，窗口按顺序填格、行数自动）、
  **添加显示窗口**；删除用卡片右上角 ×（至少保留一个）。
  显示区本身不放工具条，空间全给图像。每个窗口只有一个「记录」下拉，条目按 `块.工具.终端` 命名
  （如 `Block.图像滤波.OutputImage`），选中即显示该输出终端；
  选中 `PinType::PointCloud` 输出终端时同一窗口自动切到 3D 点云视窗（高度色带/单色/原始颜色、
  点大小、重置视角；左键旋转 / 右键平移 / 滚轮缩放 / 双击复位）
- 底部：日志，默认高度较矮，可拖高或关闭
- 3D 工具参数面板的「结果」页下半部内嵌 3D 预览：显示该工具的输出点云（无输出点云时用输入点云）
  与结果图形（拟合平面 / 位姿轴 / 边界框 / 截面线等），可旋转、平移、缩放，与「图形」页共用显示设置
- 窗口默认 1440×900，各 dock 有初始比例（工具树 230 / 蓝图 660 / 图像 350，日志 130）

## 节点上直接看结果

运行中每个节点底部会显示输出终端的当前值（浅绿小字），对应 VisionPro 在工具节点上显示 Terminal 值的做法。
底部「块终端」标签页则汇总顶层块的对外终端。

> 值的读取走 `TaskItem::snapshotNodeOutputs` 加锁快照，节点只缓存文本、不在绘制时碰工作线程数据。

## 示例

`App/Examples/` 下有十四个可直接运行的工程，按用途分在 `01_2D图像处理/`、`02_2D定位与测量/`、`03_3D点云检测/`、`04_流程与通信/` 四个文件夹里，**覆盖全部 55 个工具**（2D：零件计数 / 表面缺陷 / 图像滤波与增强 / 图像算术与几何量测 / 模板匹配与特征定位；3D：点云预处理与高度图 / 平面高度体积量测 / 几何体与截面拟合 / 3D 模板匹配与比对 / 深度图与点云变换 / 深度图驱动 3D 检测；流程与通信：容器+脚本 / 条件分支与延时 / 通信收发），
其中 `14_深度图驱动3D检测` 用「16 位深度 PNG 路 vs 点云转换路」双支路对照（支路 A 台阶板同场景同栅格、支路 B 零件完整点云细栅格转换），覆盖 5 个 3D 主工具与点云转深度图 / 深度图读取两个新工具，
帮助菜单「示例项目」按分类文件夹列出，配套图片与脚本说明见 `Examples/README.md`

运行时节点底部会显示输出终端值；流程运行中蓝图仍可点击查看，
但结构编辑与参数修改会锁定，停止后才能改。

## 打包

`App/` 目录自包含（含 `Examples/` 与 `Bin/ScriptHost/`，构建时自动同步），
整个目录拷走即可运行。细节见 `doc/deploy.md`。
