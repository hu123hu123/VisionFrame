# VisionFrame 接口拓展文档

> 本文档说明如何在 VisionFrame 框架上扩展新能力：新增工具、新增工具插件、扩展终端、任务间通信、ROI 编辑接入、参数控件、自定义相机、以及宿主级扩展点。
> 适用版本：VF_PLUGIN_API_VERSION = 1 · 工程文件 version = 1

---

## 1. 扩展点总览

| 扩展点 | 入口 | 复杂度 | 参考实现 |
|---|---|---|---|
| 新增图像工具（本插件内） | 继承 `FrameToolBase` + 注册 `ToolEntry` | ★★☆ | `ImageBlurTool` |
| 新增独立工具插件 DLL | 新 CMake 子目录 + `PluginExport.cpp` | ★★★ | `FrameImageTools` |
| 扩展终端（多输入/多输出） | 覆写 `GetTerminals` | ★☆☆ | `TemplateMatchTool` |
| 跨任务数据通信 | `FrameEnQueueTool` / `FrameDeQueueTool` + 命名队列 | ★★☆ | `FrameQueueTool` 模块 |
| ROI 编辑接入 | 覆写 `getRoiRect`/`setRoiRect` | ★★☆ | `ImageShotTool` |
| 自定义参数控件 | 控件实现 `IFrameToolEditor` + `VF_REGISTER_TOOL_EDITOR`（界面程序集） | ★★☆ | `FrameImageToolsUI` |
| 自定义相机 | 继承 `FrameCameraBase` | ★☆☆ | 无（预留） |
| 新终端数据类型 | 扩展 `PinType` 枚举 + 宿主显示/连线适配 | ★★★ | 无 |
| 宿主级功能扩展 | 修改 `VisionFrame` 主程序 | ★★★ | `VisonFrame.cpp` |

---

## 2. 新增一个图像工具（同插件内）

以新增 `MyThresholdTool`（阈值工具）为例，完整步骤：

### 2.1 实现工具类

`FrameImageTools/MyThresholdTool.h`：

```cpp
#pragma once
#include "FrameToolBase.h"

class MyThresholdTool : public FrameToolBase {
public:
    MyThresholdTool() = default;
    ~MyThresholdTool() override = default;

    std::string ToolName() override { return "MyThresholdTool"; }
    ToolResult execute() override {
        std::map<std::string, NodeData> in, out;
        return execute(in, out);
    }
    void LoadParam(std::string strFilePath) override { (void)strFilePath; }
    void SaveParam(std::string strFilePath) override { (void)strFilePath; }

    void GetTerminals(std::vector<FTerminal>& ports) const override {
        ports.clear();
        FTerminal in;  in.name = "InputImage"; in.type = PinType::Image; in.isInput = true;
        ports.push_back(in);
        FTerminal out; out.name = "OutputImage"; out.type = PinType::Image; out.isInput = false;
        ports.push_back(out);
    }

    std::string SaveParamsToJson() const override {
        QJsonObject o;
        o["thresh"] = m_thresh;
        return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
    }
    void LoadParamsFromJson(const std::string& json) override {
        QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
        m_thresh = o["thresh"].toDouble(m_thresh);
    }

    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override {
        out.clear();
        auto it = in.find("InputImage");
        if (it == in.end()) return ToolResult::ToolError;
        const cv::Mat* src = std::any_cast<cv::Mat>(&it->second);
        if (!src || src->empty()) return ToolResult::ToolError;
        cv::Mat dst;
        cv::threshold(*src, dst, m_thresh, 255, cv::THRESH_BINARY);
        out["OutputImage"] = dst;
        return ToolResult::ToolOk;
    }

    double threshold() const { return m_thresh; }
    void setThreshold(double v) { m_thresh = v; }

private:
    double m_thresh{ 128.0 };
};
```

> 注意：`ToolName()` 返回的字符串即 `typeId`，**发布后不可更改**（工程文件按它反序列化）。

### 2.2 （可选）实现参数控件

`FrameImageTools/MyThresholdToolWidget.h`：

```cpp
#pragma once
#include <QWidget>
#include "FrameToolEditor.h"
class QDoubleSpinBox;
class MyThresholdTool;
class MyThresholdToolWidget : public QWidget, public IFrameToolEditor {
    Q_OBJECT
public:
    explicit MyThresholdToolWidget(MyThresholdTool* tool = nullptr, QWidget* parent = nullptr);
    QWidget* widget() override { return this; }   // 编辑器即控件
    double threshold() const;
    void setThreshold(double v);
signals:
    void thresholdChanged(double v);
private:
    QDoubleSpinBox* m_spin{ nullptr };
};
```

`MyThresholdToolWidget.cpp`（构造体内完成双向绑定）：

```cpp
#include "MyThresholdToolWidget.h"
#include "MyThresholdTool.h"
#include <QDoubleSpinBox>
#include <QLabel>
#include <QHBoxLayout>

MyThresholdToolWidget::MyThresholdToolWidget(MyThresholdTool* tool, QWidget* parent)
    : QWidget(parent) {
    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    auto* label = new QLabel(QString::fromUtf8("阈值:"), this);
    m_spin = new QDoubleSpinBox(this);
    m_spin->setRange(0, 255);
    m_spin->setValue(128);
    lay->addWidget(label);
    lay->addWidget(m_spin);
    lay->addStretch(1);
    connect(m_spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double v) { emit thresholdChanged(v); });

    if (tool) {
        setThreshold(tool->threshold());                                    // 工具 -> 控件
        connect(this, &MyThresholdToolWidget::thresholdChanged, this,
            [tool](double v) { tool->setThreshold(v); });                   // 控件 -> 工具
    }
}

double MyThresholdToolWidget::threshold() const { return m_spin->value(); }
void MyThresholdToolWidget::setThreshold(double v) { m_spin->setValue(v); }
```

### 2.3 注册并接上参数界面

> **推荐做法（v4）**：参数面板继承 `FrameImageToolsUI/ToolPanel.h`，不要直接继承 `QWidget`。
> `ToolPanel` 已经内建 VisionMaster 版式——顶部「执行 / 显示结果」工具栏、图像区、参数页与结果页两个
> Tab，并自动接上宿主的 `IToolEditorHost`（用上游实时图执行一次）。子类只需要：
>
> ```cpp
> class MyThresholdToolWidget : public ToolPanel
> {
>     Q_OBJECT
> public:
>     explicit MyThresholdToolWidget(MyThresholdTool* tool = nullptr, QWidget* parent = nullptr);
> protected:
>     void refreshResultPage() override;              // 把结果填进结果页
>     void drawOverlay(cv::Mat& canvas) override {}   // 需要额外标注时重写
>     bool preferInputImage() const override { return false; } // 裁剪类工具返回 true
> private:
>     void applyToTool();  // 控件 -> 工具，末尾调 requestRefresh() 即调即见
> };
> ```
>
> 构造体里用 `setParamPage(page)` / `setResultPage(page)` 装配两个 Tab 即可。
> 参数改动后调用 `requestRefresh()`：有上游数据就立刻重跑，没有就等用户点「执行」。



工具 `.cpp` 末尾一行自注册（由工具类推导创建函数，无需 static_cast）：

```cpp
VF_REGISTER_TOOL_ICON(MyThresholdTool, "MyThresholdTool", "二值化", "图像处理", "threshold");
// 图标名对应宿主内置资源 :/vf/icons/<name>.svg；也可传图标文件路径；无图标用 VF_REGISTER_TOOL
```

参数界面属于**界面程序集**（`FrameImageToolsUI`），不在工具 DLL 里：

```cpp
// FrameImageToolsUI/MyThresholdToolWidget.h
class MyThresholdToolWidget : public QWidget, public IFrameToolEditor
{
    Q_OBJECT
public:
    explicit MyThresholdToolWidget(MyThresholdTool* tool = nullptr, QWidget* parent = nullptr);
    QWidget* widget() override { return this; }
    // ...
};
```

```cpp
// FrameImageToolsUI/MyThresholdToolWidget.cpp 末尾：按 typeId 注册界面
VF_REGISTER_TOOL_EDITOR("MyThresholdTool", MyThresholdTool, MyThresholdToolWidget);
```

`PluginExport.cpp`（工具）与 `EditorExport.cpp`（界面）都不需要改动，各只保留一处导出宏。

### 2.4 更新模块 CMakeLists

- 工具源文件加入 `FrameImageTools`（**不链接 Qt5::Widgets**，只 Qt5::Core + OpenCV）；
- 控件源文件与 `.ui` 加入 `FrameImageToolsUI`（Qt5::Widgets + OpenCV，include 工具目录但不链接工具 DLL）；
- 如需对外暴露 SDK，把工具头加入 `FIT_PUBLIC_HEADERS`（控件头不对外）。

### 2.5 校验清单

- [ ] 4 个纯虚函数全部实现
- [ ] 终端工具实现 `GetTerminals` + `execute(in,out)`
- [ ] 有参数时 `SaveParamsToJson` / `LoadParamsFromJson` 成对实现，字段一致
- [ ] 任何失败路径返回 `ToolError`，不抛异常穿越宿主
- [ ] `typeId` 全局唯一且稳定
- [ ] 构建后日志出现 `tool plugins registered`，工具箱出现新工具

---

## 3. 新增独立工具插件 DLL

当工具集独立成插件（如 `FrameCameraTools.dll`）时：

### 3.1 目录结构与 CMake

```
FrameCameraTools/
├── CMakeLists.txt
├── PluginExport.cpp
├── MyCameraTool.h / MyCameraTool.cpp
└── MyCameraToolWidget.h / MyCameraToolWidget.cpp / MyCameraToolWidget.ui
```

`CMakeLists.txt` 关键点（参考 `FrameImageTools/CMakeLists.txt`）：

```cmake
add_library(FrameCameraTools SHARED
    PluginExport.cpp
    MyCameraTool.cpp MyCameraTool.h
    MyCameraToolWidget.cpp MyCameraToolWidget.h MyCameraToolWidget.ui
)

target_include_directories(FrameCameraTools PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${VF_INCLUDE_DIR}
    ${CMAKE_SOURCE_DIR}/FarmeToolBase
    ${CMAKE_SOURCE_DIR}/FrameImageView
    ${OpenCV_INCLUDE_DIRS}
)

target_link_libraries(FrameCameraTools PUBLIC
    FarmeToolBase
    FrameToolRegistry
    FrameImageView
    FrameLog
    Qt5::Core Qt5::Gui Qt5::Widgets
    ${OpenCV_LIBS}
)

# 输出到插件目录（关键）
set_target_properties(FrameCameraTools PROPERTIES
    OUTPUT_NAME "FrameCameraTools"
    RUNTIME_OUTPUT_DIRECTORY "${VF_BIN_DIR}/plugins"
    LIBRARY_OUTPUT_DIRECTORY "${VF_BIN_DIR}/plugins"
)
foreach(_cfg DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(FrameCameraTools PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${_cfg} "${VF_BIN_DIR}/plugins"
        LIBRARY_OUTPUT_DIRECTORY_${_cfg} "${VF_BIN_DIR}/plugins"
    )
endforeach()

# 同步对外头（可选）
set(CMT_PUBLIC_HEADERS MyCameraTool.h)
foreach(hdr ${CMT_PUBLIC_HEADERS})
    add_custom_command(TARGET FrameCameraTools POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/${hdr}"
            "${VF_INCLUDE_DIR}/${hdr}")
endforeach()
```

### 3.2 `PluginExport.cpp` 标准模板

```cpp
#include "ToolFactory.h"
#include "FrameToolPlugin.h"
#include "MyCameraTool.h"
#include <QObject>

VF_PLUGIN_EXPORT int vfPluginApiVersion()
{
    return VF_PLUGIN_API_VERSION;
}

VF_PLUGIN_EXPORT void vfRegisterTools(ToolFactory* f)
{
    if (!f)
        return;
    // 注册本插件全部工具...
    f->registerTool(entry);
}
```

### 3.3 顶层 CMakeLists 挂载

在根 `CMakeLists.txt` 的 `add_subdirectory` 序列中加入：

```cmake
add_subdirectory(FrameCameraTools)
```

> 宿主启动时自动扫描 `<exe>/Bin/plugins/` 并注册，**无需修改宿主代码**。

---

## 4. 扩展终端

### 4.1 多输入 / 多输出

覆写 `GetTerminals`，一次 `push_back` 多个 `FTerminal`。参考 `TemplateMatchTool`（1 输入 8 输出）与 `AffineTransformTool`（4 个可选 Double 输入 + 1 图输入 + 1 图输出）。

### 4.2 可选输入终端

```cpp
FTerminal p;
p.name = "Scale";
p.type = PinType::Double;
p.isInput = true;
p.optional = true;   // 未连线时执行仍继续（工具内回退到 UI 参数）
ports.push_back(p);
```

### 4.3 新增终端数据类型

当前 `PinType` 枚举为 `Image / Bool / Int / Double / String / Any`。若要新增（如 `Point2f`）：

1. 在 `FrameToolBase.h` 的 `enum class PinType` 追加枚举值；
2. 在宿主 `TaskGraph::canConnect` 确认类型兼容逻辑覆盖新类型；
3. 在 `NodeEditor/Style.h` 的 `pinColor(PinType)` 增加颜色映射；
4. 在显示层（`ImageDisplayWidget`）如需要展示新类型，增加渲染分支；
5. 该枚举值会进入工程文件与持久化，**发布后不可删除/重排**。

> 注意：`PinType` 枚举被多个 DLL 共享（`FrameToolBase.dll` 导出），修改后需重新编译全部模块并保证 ABI 一致。

---

## 5. 跨任务数据通信

### 5.1 场景

任务 A 处理完一帧，需要把数据（如 `cv::Mat`）投递给任务 B 继续处理。

### 5.2 配置

- 任务 B 的图/工具链中放置 **`FrameDeQueueTool`**：
  - `sourceQueueName` 默认 = 所属任务名（`setOwnerQueueName` 自动注入）；
  - 也可显式 `setSourceQueueName("任务A")` 跨任务读取。
- 任务 A 的图/工具链中放置 **`FrameEnQueueTool`**：
  - `setTargetQueueName("任务B")` 指定投递目标；
  - `setPayload(std::any)` 指定要投递的数据（未设置则入队空 `std::any()`）。

### 5.3 时序

1. 任务 B 的 `FrameDeQueueTool::execute()` 阻塞等待（线程启用条件）；
2. 任务 A 执行到 `FrameEnQueueTool::execute()` → `getOrCreate("任务B")` → `enqueue(payload)`；
3. 任务 B 的 `dequeue()` 返回 → 后续工具读取 `lastDequeuedData()` 继续处理；
4. 停止任务时 `m_dataQueue->stop()` 唤醒所有等待者 → `ToolInterrupted` → 线程退出。

### 5.4 自定义队列工具

若内置入队/出队工具不满足（如批量投递、条件投递），可直接基于 `FrameDataQueue` 与 `FrameDataQueueRegistry` 实现新工具：

```cpp
class MyBatchEnQueueTool : public FrameToolBase {
public:
    std::string ToolName() override { return "MyBatchEnQueueTool"; }
    // ... 纯虚函数实现 ...
    ToolResult execute() override {
        auto q = FrameDataQueueRegistry::instance().getOrCreate("TargetTask");
        for (auto& d : m_batch) q->enqueue(d);
        return ToolResult::ToolOk;
    }
};
```

---

## 6. ROI 编辑接入

### 6.1 契约

```cpp
// 支持 ROI 编辑的工具返回 true 并经 out 带出当前值；默认不支持
virtual bool getRoiRect(FRect* out) const { (void)out; return false; }
virtual void setRoiRect(const FRect& r) { (void)r; }
```

### 6.2 实现要点（参考 `ImageShotTool`）

1. `getRoiRect` 返回值 = 「是否支持 ROI 编辑」的能力声明，**必须与覆写 `setRoiRect` 一致**；`out` 可能为 `nullptr`，需判空。
2. 坐标语义：以工具第一个 `PinType::Image` 输入终端承载图像的左上角为原点、单位为像素。
3. `setRoiRect` 原样保存、轻量实现（仅赋值）。
4. ROI 字段必须纳入持久化：`SaveParamsToJson` / `LoadParamsFromJson` 成对读写 `x/y/width/height`。
5. ROI 类工具不在界面程序集注册参数界面（双击入口已被 ROI 编辑占用）。

### 6.3 宿主联动（无需修改）

双击节点 → 宿主自动：探测 → 切图 → 进入编辑 → 用户交互 → 裁剪 → 写回。

---

## 7. 自定义参数控件规范

| 规则 | 说明 |
|---|---|
| 类型 | 实现类必须 `public QWidget, public IFrameToolEditor`，`widget()` 返回 `this` |
| 入参 | 构造参数为具体工具指针（`MyTool* tool`），`nullptr` 表示纯视图 |
| 初始值 | 构造时调用 `setXxx(tool->xxx())` 从工具读取 |
| 回写 | 用户修改发信号（`changed()` 或具名信号），构造体内 connect 回写工具 |
| 抑制 | 程序设值时用 `m_updating` 标志抑制信号（参考 `ImageSaveToolWidget`） |
| 生命周期 | 控件**不得 delete 工具**；控件随容器销毁，宿主不 delete 编辑器 |
| 接口暴露 | 工具头（`MyTool.h`）不 include 控件头、不出现 Qt 控件类型 |
| Ui 模式 | `QWidget + Ui 前置声明`，`.ui` 的 `<class>` 必须与控件类名一致 |

---

## 8. 自定义相机

```cpp
#include "FrameCameraBase.h"

class MyGigECamera : public FrameCameraBase {
public:
    void GetImge(cv::Mat& img) const override {
        // 从相机取帧写入 img
    }
};
```

接入任务：

```cpp
TaskItem* task = new TaskItem();
task->addCamera(new MyGigECamera());
```

> 当前主执行路径（`TaskItem::doTask`）未消费相机帧，`m_cameras`/`m_imgs` 为扩展预留。若需相机驱动数据流，可参照 `FrameDeQueueTool` 的模式实现「相机采集工具」。

---

## 9. 宿主级扩展点

### 9.1 新增任务行为

- 修改 `TaskItem::doTask()`：目前支持「图路径」（`graph.nodes` 非空）与「旧线性路径」（`m_tools`）。可在此扩展新的执行模式。
- `TaskItem::run()` 中帧间隔 `m_frameIntervalMs`（默认 33ms）可调，或改为事件驱动。

### 9.2 新增面板 / Dock

参考 `VisonFrame.cpp` 中日志面板与状态面板的接入模式：

```cpp
m_logPanel = new LogPanelWidget(ui->m_logDock);
m_logPanel->registerWithLogger();
ui->m_logDock->setWidget(m_logPanel);
```

### 9.3 新增工程文件内容

在 `ProjectConfig::saveProject/loadProject` 的 JSON 根对象中扩展字段；注意 `version` 兼容策略。

### 9.4 新增运行态

`NodeRunState` 枚举（`Idle/Running/Success/Failed`）扩展后，需同步更新：

- `NodeEditor/Style.h` 的边框颜色映射；
- `TaskStatusPanel` 的 `stateText` / `stateColor`；
- `TaskItem::executeGraphOnce` 中的赋值逻辑。

---

## 10. 常见问题（FAQ）

| 问题 | 原因与解决 |
|---|---|
| 新工具不出现在工具箱 | 插件未输出到 `App/Bin/plugins/`；或 `vfPluginApiVersion` 不匹配；或日志显示 `skip non-tool library` |
| 工程加载后节点为空工具 | `typeId` 未注册（插件未加载）或 `typeId` 被改名 |
| ROI 编辑后执行仍失败 | ROI 越界；宿主会裁剪，但 `execute()` 仍须自行校验范围 |
| 任务停止后线程卡死 | 确认 `DeQueueTool` 阻塞点被 `m_dataQueue->stop()` 唤醒；`StopTask` 中先 `stop()` 再 `wait()` |
| 参数控件修改不生效 | 检查信号连接是否回写工具；程序设值时是否误抑制 |
| 连线被拒绝 | 检查方向、类型匹配、输入终端是否已有入边、是否成环（`canConnect` 返回 `why`） |
| 新增枚举后崩溃/错乱 | `PinType`/`NodeRunState` 等共享枚举修改后需全量重编译，保证各 DLL ABI 一致 |

---

## 11. 扩展 Checklist（新工具）

- [ ] 实现 `FrameToolBase` 4 个纯虚函数
- [ ] 终端工具：`GetTerminals` + `execute(in, out)`，输出为每个非 optional 输出终端写数据
- [ ] 参数工具：`SaveParamsToJson` / `LoadParamsFromJson` 成对实现
- [ ] ROI 工具：成对覆写 `getRoiRect` / `setRoiRect`，ROI 入 JSON，界面程序集不注册参数界面
- [ ] 带界面工具：控件实现 `IFrameToolEditor`，在界面程序集里 `VF_REGISTER_TOOL_EDITOR` 注册，构造体内双向绑定
- [ ] 工具 `.cpp` 末尾 `VF_REGISTER_TOOL(...)`，`typeId` 全局唯一
- [ ] 模块 CMake 输出到 `App/Bin/plugins/`（插件 DLL 内有一处 `VF_PLUGIN_EXPORT_MAIN()`）
- [ ] 工具头同步到 `Include/include`（如需对外 SDK）
- [ ] 构建后确认日志 `tool plugins loaded: N, tools: M [...]` 中出现新 typeId
- [ ] 保存/加载 `.vfProj` 往返验证参数与终端不丢失