# VisionFrame 接口说明文档

> 本文档由阅读 VisionFrame 源码生成，系统说明各模块对外暴露的公共接口、核心数据结构与调用约定。
> 适用版本：VF_PLUGIN_API_VERSION = 1 · 工程文件 version = 1

---

## 1. 模块与公共头文件索引

| 模块 | 动态库/静态库 | 公共头（拷贝至 `Include/include/`） | 说明 |
|---|---|---|---|
| FarmeToolBase | `FrameToolBase.dll` | `FrameToolBase.h` | 工具基类、终端、执行结果、ROI |
| FrameLog | `FrameLog.dll` | `FrameLog.h`、`CrashReporter.h` | 日志 API 与崩溃捕获 |
| FrameCameraBase | `FrameCameraBase.dll` | `FrameCameraBase.h` | 相机抽象接口 |
| FrameImageView | `FrameImageView.dll` | `FrameImageViewExport.h`、`ImageViewWidget.h`、`RoiImageViewWidget.h`、`RectRoiItem.h` | 图像显示视图与 ROI 图元 |
| FrameToolRegistry | `FrameToolRegistry.dll` | `ToolFactory.h`、`FrameToolPlugin.h`、`FrameToolRegistryExport.h` | 工具注册表与插件契约 |
| FrameQueueTool | `FrameQueueTool.lib` | `FrameDataQueue.h`、`FrameDataQueueRegistry.h`、`FrameEnQueueTool.h`、`FrameDeQueueTool.h` | 数据队列与入队/出队工具 |
| FrameImageTools | `FrameImageTools.dll`（插件） | `ImageSourceTool.h`、`ImageBlurTool.h`、`ImageGrayscaleTool.h`、`ImageThresholdTool.h`、`MorphologyTool.h`、`ImageEnhanceTool.h`、`EdgeDetectTool.h`、`ImageArithmeticTool.h`、`ColorConvertTool.h`、`HistogramTool.h`、`MirrorTool.h`、`ResizeTool.h`、`ShapeMatcher.h`、`TemplateMatchTool.h`、`BlobTool.h`、`EdgeFindTool.h`、`LineFindTool.h`、`CircleFindTool.h`、`FeatureMatchTool.h`、`PixelStatTool.h`、`AngleMeasureTool.h`、`ConditionTool.h`、`BranchTool.h`、`DelayTool.h`、`FormatTool.h`、`DistanceMeasureTool.h`、`AffineTransformTool.h`、`ImageSaveTool.h`、`ImageShotTool.h` | 内置图像工具 SDK |

> 各库导出宏模式一致（以 `FARMETOOLBASE_API` 为例）：Windows 下 `__declspec(dllexport/dllimport)` 条件定义，非 Windows 下 `__attribute__((visibility("default")))`。

---

## 2. FrameToolBase —— 工具基类接口

### 2.1 枚举与结构

```cpp
// 工具执行结果
enum ToolResult {
    ToolOk = 0,           // 正常完成
    ToolInterrupted = 1,  // 被 stop 唤醒（队列停止等），任务应退出
    ToolError = 2         // 执行异常
};

// 终端数据类型（蓝图式节点终端）。Image 终端内部承载 cv::Mat
enum class PinType { Image, Bool, Int, Double, String, Any };

// 终端（终端）描述
struct FTerminal {
    std::string name;
    PinType     type = PinType::Any;
    bool        isInput = true;   // true=输入终端, false=输出终端
    bool        optional = false; // 输入终端是否可缺省
};

// 终端数据：声明为 Image 的终端其 std::any 内为 cv::Mat
using NodeData = std::any;

// ROI 矩形（图像像素坐标，POD，基础库不依赖 Qt）
struct FRect {
    double x = 0, y = 0, w = 0, h = 0;
    bool valid() const { return w > 0 && h > 0; }
};
```

### 2.2 抽象基类 `FrameToolBase`

```cpp
class FARMETOOLBASE_API FrameToolBase {
public:
    FrameToolBase();
    virtual ~FrameToolBase();

    // 诊断：当前存活工具实例数（构造 +1 / 析构 -1），内存泄漏排查用
    static int liveToolCount();

    // ---- 纯虚函数（必须实现） ----
    virtual std::string ToolName() = 0;
    virtual ToolResult execute() = 0;
    virtual void LoadParam(std::string strFilePath) = 0;
    virtual void SaveParam(std::string strFilePath) = 0;

    // ---- 按需覆写的虚函数 ----
    virtual void setOwnerQueueName(const std::string& name);            // 所属任务队列名注入
    virtual void GetTerminals(std::vector<FTerminal>& ports) const;             // 声明蓝图式终端
    virtual std::string SaveParamsToJson() const;                        // 参数序列化（JSON 文本）
    virtual void LoadParamsFromJson(const std::string& json);           // 参数反序列化
    virtual ToolResult execute(const std::map<std::string, NodeData>& in,
                               std::map<std::string, NodeData>& out);   // 数据流执行（默认回退 execute()）
    virtual bool getRoiRect(FRect* out) const;                           // ROI 能力探测/取值
    virtual void setRoiRect(const FRect& r);                             // ROI 写回
};
```

> `FrameToolBase` 不含任何 UI 成员（无 `createWidget` / `createEditor`）：界面在独立的界面程序集里，
> 见 `ToolEditorFactory`（`FrameToolRegistry/ToolEditorFactory.h`）：

```cpp
class FRAMETOOLREGISTRY_API IFrameToolEditor {   // 界面契约：实现类同时继承 QWidget，widget() 返回 this
public:
    virtual ~IFrameToolEditor();
    virtual QWidget* widget() = 0;
};

class FRAMETOOLREGISTRY_API ToolEditorFactory {  // typeId → 参数编辑器工厂（单例）
public:
    static ToolEditorFactory& instance();
    void registerEditor(const QString& typeId, std::function<IFrameToolEditor*(FrameToolBase*)> create);
    bool has(const QString& typeId) const;
    IFrameToolEditor* create(const QString& typeId, FrameToolBase* tool) const;
    int count() const;
};
```

### 2.3 数据流执行契约

- 输入 `in` 的键为**输入终端名**；取值前必须 `find` 判断，缺失且终端非 `optional` 时返回 `ToolError`。
- 输出 `out` 的键为**输出终端名**；成功路径必须为每个非 optional 输出终端写入数据。
- `PinType::Image` 终端承载 `cv::Mat`；其它类型承载对应 C++ 类型（`bool`/`int`/`double`/`std::string`）。

---

## 3. FrameLog —— 日志接口

### 3.1 级别与记录

```cpp
namespace vflog {
enum class Level : int { Trace = 0, Debug, Info, Warn, Error, Fatal };

FRAMELOG_API const char* levelName(Level lvl);
FRAMELOG_API Level levelFromName(const char* name);

struct Record {
    uint64_t    timeMs{ 0 };
    Level       level{ Level::Info };
    std::string category;
    std::string message;
    std::string file;
    std::string func;
    int         line{ 0 };
    uint32_t    threadId{ 0 };
};

struct Config {
    Level       minLevel{ Level::Info };
    std::string logDir;                            // 空则回退 exe 目录/logs
    std::string filePrefix{ "VisionFrame" };
    int64_t     maxFileBytes{ 10 * 1024 * 1024 };  // 单文件滚动分片阈值
    int         maxBackupFiles{ 10 };
    int         maxDayFiles{ 30 };
    bool        enableFile{ true };
    bool        enableDebugOutput{ true };
};

using SinkFn = std::function<void(const Record&)>;   // UI 面板订阅回调
}
```

### 3.2 `Logger` 单例

```cpp
class FRAMELOG_API Logger {
public:
    static Logger& instance();
    void configure(const Config& cfg);
    Config config() const;
    void setMinLevel(Level lvl);
    Level minLevel() const;
    void setCategoryLevel(const std::string& category, Level lvl);
    void clearCategoryLevels();
    void setUiSink(SinkFn fn, size_t historyCapacity = 5000);
    void clearUiSink();
    std::vector<Record> history() const;
    void flush();
    void log(Level lvl, const char* category, const std::string& msg,
             const char* file, const char* func, int line);
};
```

### 3.3 日志宏

```cpp
#define VFL_LOG(level, category) ::vflog::LogStream((level), (category), __FILE__, __FUNCTION__, __LINE__)
#define VFL_TRACE(category) VFL_LOG(::vflog::Level::Trace, (category))
#define VFL_DEBUG(category) VFL_LOG(::vflog::Level::Debug, (category))
#define VFL_INFO(category)  VFL_LOG(::vflog::Level::Info,  (category))
#define VFL_WARN(category)  VFL_LOG(::vflog::Level::Warn,  (category))
#define VFL_ERROR(category) VFL_LOG(::vflog::Level::Error, (category))
#define VFL_FATAL(category) VFL_LOG(::vflog::Level::Fatal, (category))
```

用法：`VFL_INFO("task") << "任务[" << name << "] 启动";`

### 3.4 Qt 日志桥接

```cpp
// Log/QtLogBridge.h —— 安装 Qt 消息处理器，qDebug/qWarning/qCritical/qFatal 统一汇入 vflog
void installQtLogBridge();
```

### 3.5 崩溃捕获

```cpp
// CrashReporter.h
namespace vflog {
    // Windows：未处理 SEH → Fatal 日志 + MiniDump；POSIX：致命信号 → Fatal + backtrace
    FRAMELOG_API void installCrashHandler(const std::string& dumpDir);
}
```

---

## 4. FrameCameraBase —— 相机接口

```cpp
class FRAMECAMERABASE_API FrameCameraBase {
public:
    virtual void GetImge(cv::Mat& img) const = 0;
};
```

相机实现仅需覆写 `GetImge` 输出一帧图像。`TaskItem` 提供 `addCamera/addCameraAt/removeCameraAt` 管理相机列表（当前主执行路径未消费相机帧，接口为扩展预留）。

---

## 5. FrameImageView —— 图像显示接口

### 5.1 `ImageViewWidget`

```cpp
class FRAMEIMAGEVIEW_API ImageViewWidget : public QGraphicsView {
public:
    explicit ImageViewWidget(QWidget* parent = nullptr);
    void setImage(const QImage& img);      // 替换当前图像（尺寸变化自动 fit）
    void clearImage();
    bool hasImage() const;
    void fitToWindow();
    void setZoom(qreal scale);
    QRectF imageRect() const;                                  // 图像在场景中的矩形
    QPointF mapToImage(const QPointF& scenePos) const;         // 场景 -> 图像像素
    QPointF mapFromImage(const QPointF& imagePos) const;       // 图像像素 -> 场景
};
```

### 5.2 `matToQImage`

```cpp
// cv::Mat -> QImage（8U3C / 8U1C / 其它转 8U3C），供显示层复用
FRAMEIMAGEVIEW_API QImage matToQImage(const cv::Mat& m);
```

### 5.3 `RoiImageViewWidget`

```cpp
class FRAMEIMAGEVIEW_API RoiImageViewWidget : public ImageViewWidget {
public:
    void  setRoiEditEnabled(bool on);
    bool  roiEditEnabled() const;
    void  setRoi(const QRectF& imageRect);   // 像素坐标设置/替换 ROI；empty 清除
    QRectF roiRect() const;
    void  clearRoi();
signals:
    void roiChanged(const QRectF& imageRect); // 新建/移动/改大小结束时发出
};
```

### 5.4 `RectRoiItem`

```cpp
class FRAMEIMAGEVIEW_API RectRoiItem : public QObject, public QGraphicsRectItem {
public:
    enum Handle { H_None=-1, H_TopLeft, H_TopRight, H_BottomRight, H_BottomLeft,
                  H_Top, H_Right, H_Bottom, H_Left };
    explicit RectRoiItem(const QRectF& rect, QGraphicsItem* parent = nullptr);
    QRectF roiRect() const;      // 图像像素坐标（假定场景原点无旋转）
signals:
    void changed();
};
```

---

## 6. FrameToolRegistry —— 工具注册表与插件契约

### 6.1 `ToolEntry`

```cpp
struct ToolEntry {
    QString typeId;                                     // 全局唯一、稳定（工程文件按它反序列化）
    QString displayName;                                 // UI 显示名
    QString category;                                    // 工具箱分类
    std::function<FrameToolBase*()> create;        // 工具工厂（makeToolEntry<T> 自动推导）
};

// 由工具类推导注册项（插件 .cpp 中经 VF_REGISTER_TOOL 使用）
template <typename T>
ToolEntry makeToolEntry(const char* typeId, const char* displayName, const char* category);
```

> 界面不在 `ToolEntry` 里：参数编辑器由界面程序集（如 `FrameImageToolsUI.dll`）按 `typeId`
> 注册进 `ToolEditorFactory`，详见 6.4 与 `FarmeToolBase` 之后的 UI 契约说明。

### 6.2 `ToolFactory`

```cpp
class FRAMETOOLREGISTRY_API ToolFactory {
public:
    static ToolFactory& instance();              // 全局单例
    void registerTool(const ToolEntry& e);
    const QVector<ToolEntry>& tools() const;
    const ToolEntry* find(const QString& typeId) const;
    FrameToolBase* create(const QString& typeId) const;
    QVector<QString> categories() const;
    QString displayName(const QString& typeId) const;
};
```

### 6.3 插件 C ABI

```cpp
#define VF_PLUGIN_API_VERSION 1

// 插件必须导出的两个 extern "C" 函数（x64 名字不修饰）
extern "C" int  vfPluginApiVersion();          // -> VF_PLUGIN_API_VERSION
extern "C" void vfRegisterTools(ToolFactory*); // 注册本插件全部工具

using VfPluginApiVersionFn = int (*)();
using VfRegisterToolsFn    = void (*)(ToolFactory*);

// 导出宏（跨平台）
#if defined(_WIN32)
  #define VF_PLUGIN_EXPORT extern "C" __declspec(dllexport)
#else
  #define VF_PLUGIN_EXPORT extern "C" __attribute__((visibility("default")))
#endif
```

### 6.4 宿主加载器

```cpp
// VisionFrame/NodeEditor/ToolPluginManager.h
namespace ToolPluginManager {
    // 扫描 <exe>/Bin/plugins/（*.dll / *.so / *.dylib），校验版本并注册；返回成功数量
    int loadAll();
}
```

---

## 7. FrameQueueTool —— 队列接口

### 7.1 `FrameDataQueue`

```cpp
class FrameDataQueue {
public:
    void enqueue(std::any data);                  // 生产者入队，唤醒一个等待者
    bool dequeue(std::any& out, int timeoutMs = -1);  // 阻塞出队；-1 无限等待；stop 唤醒返回 false
    bool tryDequeue(std::any& out);                 // 非阻塞尝试
    void clear();
    int  size() const;
    bool isEmpty() const;
    void stop();                                    // 唤醒所有等待者并标记停止
    void reset();                                   // 清除停止标志，可复用
};
```

### 7.2 `FrameDataQueueRegistry`

```cpp
class FrameDataQueueRegistry {
public:
    static FrameDataQueueRegistry& instance();     // 进程级单例
    std::shared_ptr<FrameDataQueue> getOrCreate(const std::string& name);
    std::shared_ptr<FrameDataQueue> get(const std::string& name) const;
    void registerQueue(const std::string& name, std::shared_ptr<FrameDataQueue> queue);
    void remove(const std::string& name);
    std::vector<std::string> names() const;
};
```

### 7.3 入队工具 `FrameEnQueueTool`

```cpp
class FrameEnQueueTool : public FrameToolBase {
public:
    void        setTargetQueueName(const std::string& name);  // 目标任务名 = 目标队列名
    std::string targetQueueName() const;
    void        setPayload(std::any payload);                  // 未设置则入队空 std::any()
    QWidget*    InitWidget();
};
```

### 7.4 出队工具 `FrameDeQueueTool`

```cpp
class FrameDeQueueTool : public FrameToolBase {
public:
    void        setSourceQueueName(const std::string& name);   // 显式指定源队列
    std::string sourceQueueName() const;
    void        setOwnerQueueName(const std::string& name) override;  // 默认=所属任务名
    std::any    lastDequeuedData() const;                      // 最近一次出队数据
    QWidget*    InitWidget();
};
```

---

## 8. 内置图像工具接口速查

| 工具 | 输入终端 | 输出终端 | 参数 JSON 键 | 额外公开方法 |
|---|---|---|---|---|
| `ImageSourceTool` | — | `OutputImage`(Image) | `imagePath` | `imagePath()` / `setImagePath()` |
| `ImageGrayscaleTool` | `InputImage`(Image) | `OutputImage`(Image) | — | — |
| `ImageBlurTool` | `InputImage`(Image) | `OutputImage`(Image) | `filterType`、`kernelSize`、`sigma`、`diameter` | 各参数 getter/setter（`filterType()` 等） |
| `ImageThresholdTool` | `InputImage`(Image) | `OutputImage`(Image) | `mode`、`threshold`、`maxValue`、`inverse`、`blockSize`、`c` | 各参数 getter/setter |
| `MorphologyTool` | `InputImage`(Image) | `OutputImage`(Image) | `opType`、`kernelShape`、`kernelSize`、`iterations` | 各参数 getter/setter |
| `ImageEnhanceTool` | `InputImage`(Image) | `OutputImage`(Image) | `brightness`、`contrast`、`gamma` | 各参数 getter/setter |
| `EdgeDetectTool` | `InputImage`(Image) | `OutputImage`(Image) | `method`、`lowThreshold`、`highThreshold`、`aperture` | 各参数 getter/setter |
| `ImageArithmeticTool` | `InputImage`(Image)、`InputImage2`(Image,opt) | `OutputImage`(Image) | `opType`、`constant`、`gain` | 各参数 getter/setter |
| `ColorConvertTool` | `InputImage`(Image) | `OutputImage`(Image) | `target`、`channel` | 各参数 getter/setter |
| `HistogramTool` | `InputImage`(Image) | `OutputImage`(Image) | `mode`、`clipLimit`、`tileSize` | 各参数 getter/setter |
| `MirrorTool` | `InputImage`(Image) | `OutputImage`(Image) | `direction` | `direction()`/`setDirection()` |
| `ResizeTool` | `InputImage`(Image) | `OutputImage`(Image) | `mode`、`scale`、`width`、`height`、`interpolation` | 各参数 getter/setter |
| `TemplateMatchTool` | `InputImage`(Image) | `OutputImage`(Image)、`Score`(Double)、`X`(Double)、`Y`(Double)、`Found`(Bool)、`Angle`(Double)、`Scale`(Double)、`Count`(Int) | `template`(Base64 PNG)、`threshold`、`maxMatches`、`numFeatures`、`weakThreshold`、`strongThreshold`、`angleStart`、`angleEnd`、`angleStep`、`scaleStart`、`scaleEnd`、`scaleStep` | `hasTemplate()`、`templateImage()`、`setTemplate()`、`threshold()`/`setThreshold()`、`maxMatches()`/`setMaxMatches()`、`trainParams()`/`setTrainParams()` |
| `BlobTool` | `InputImage`(Image) | `OutputImage`(Image)、`Count`(Int) | `otsu`、`threshold`、`inverse`、`minArea`、`maxArea`、`maxCount` | `lastBlobs()`（斑点明细） |
| `EdgeFindTool` | `InputImage`(Image) | `OutputImage`(Image)、`PointCount`(Int)、`Angle`(Double) | `direction`、`polarity`、`threshold`、`blurSize`、ROI | `getRoiRect()`/`setRoiRect()`、`lastEdgePoints()`、`lastAngle()` |
| `LineFindTool` | `InputImage`(Image) | `OutputImage`(Image)、`LineCount`(Int)、`Angle`(Double) | `cannyLow`、`cannyHigh`、`houghThreshold`、`minLineLength`、`maxLineGap`、`maxLines`、ROI | `getRoiRect()`/`setRoiRect()`、`lastLineCount()`、`lastAngle()` |
| `CircleFindTool` | `InputImage`(Image) | `OutputImage`(Image)、`CircleCount`(Int)、`Radius`/`CenterX`/`CenterY`(Double) | `dp`、`minDist`、`param1`、`param2`、`minRadius`、`maxRadius`、`maxCircles`、ROI | `getRoiRect()`/`setRoiRect()`、`lastCount()`、`lastRadius()` |
| `FeatureMatchTool` | `InputImage`(Image) | `OutputImage`(Image)、`Score`/`CenterX`/`CenterY`/`Angle`(Double)、`MatchCount`(Int) | `template`(Base64 PNG)、`numFeatures`、`ratio`、`minInliers` | `hasTemplate()`、`setTemplate()`、`templateKeypointCount()` |
| `AngleMeasureTool` | `InputImage`(Image,opt)、`P1X`~`P3Y`(Double,opt) | `OutputImage`(Image)、`Angle`/`AngleRad`(Double) | `p1x`~`p3y` | 各参数 getter/setter、`lastAngle()` |
| `BranchTool` | `Value`(Double,opt)、`TrueImage`/`FalseImage`(Image,opt) | `OutputImage`(Image)、`Result`(Bool)、`BranchIndex`(Int) | `compare`、`threshold`、`fallbackValue` | `lastResult()`、`lastValue()` |
| `DelayTool` | `InputImage`(Image,opt) | `OutputImage`(Image)、`DelayMs`(Int) | `delayMs` | `delayMs()`/`setDelayMs()` |
| `FormatTool` | `V0..V(n-1)`(Double,opt)、`InputImage`(Image,opt)、`InputCloud`(PointCloud,opt) | `Text`(String)、`OutputImage`(Image) | `format`、`decimals`、`cloudAzimuthDeg`、`cloudElevationDeg`、`cloudPointSize` | `lastText()`、`cloudAzimuthDeg()`/`setCloudAzimuthDeg()` 等 |
| `PixelStatTool` | `InputImage`(Image) | `OutputImage`(Image)、`Mean`/`StdDev`/`Min`/`Max`(Double)、`PixelCount`(Int) | ROI | `getRoiRect()`/`setRoiRect()`、`lastMean()` 等 |
| `ConditionTool` | `Value`(Double,opt)、`InputImage`(Image,opt) | `Result`(Bool)、`Value`(Double)、`OutputImage`(Image) | `compare`、`threshold`、`lower`、`upper`、`fallbackValue` | `lastResult()`、`lastValue()` |
| `DistanceMeasureTool` | `InputImage`(Image,opt)、`P1X`/`P1Y`/`P2X`/`P2Y`(Double,opt) | `OutputImage`(Image)、`Distance`(Double)、`Angle`(Double) | `p1x`、`p1y`、`p2x`、`p2y` | 各参数 getter/setter |
| `AffineTransformTool` | `X`(Double,opt)、`Y`(Double,opt)、`Scale`(Double,opt)、`Rotation`(Double,opt)、`InputImage`(Image) | `OutputImage`(Image) | `angle`、`scale`、`transX`、`transY`、`interpolation` | 各参数 getter/setter |
| `ImageShotTool` | `InputImage`(Image) | `OutputImage`(Image) | `x`、`y`、`width`、`height` | `getRoiRect()`/`setRoiRect()`（ROI 编辑） |
| `ImageSaveTool` | `InputImage`(Image) | — | `savePath` | `savePath()` / `setSavePath()` |

---

## 9. 任务与图模型接口（主程序侧）

### 9.1 `TaskGraph`

```cpp
// 节点
struct GraphNodeData {
    QString  id;                       // UUID
    QString  toolTypeId;              // = FrameToolBase::ToolName()
    QString  title;
    QPointF  pos;
    std::shared_ptr<FrameToolBase> tool;          // 拥有所有权
    std::map<std::string, NodeData> outputs;      // 最近一次执行输出
};

// 连线
struct GraphEdgeData {
    QString id;
    QString fromNode, toNode;
    QString fromPin, toPin;            // 与 GetTerminals 声明的终端名一致
};

class TaskGraph {
public:
    QVector<GraphNodeData> nodes;
    QVector<GraphEdgeData> edges;

    bool topoOrder(QStringList& order, QString* cycleNode = nullptr) const;  // Kahn 拓扑排序
    bool canConnect(const QString& fromNode, const QString& fromPin,
                    const QString& toNode, const QString& toPin,
                    QString* why = nullptr) const;                          // 连线合法性
    const GraphNodeData* findNode(const QString& id) const;
    GraphNodeData* findNode(const QString& id);
    const GraphEdgeData* inputEdge(const QString& toNode, const QString& toPin) const;
    QJsonObject toJson() const;
    void fromJson(const QJsonObject& obj,
                  const std::function<FrameToolBase*(const QString&)>& factory);
    QString newId() const;
};
```

连线合法性规则：输出→输入；终端存在；类型匹配（或任一侧 `Any`）；输入终端最多一条入边；不成环。

### 9.2 `TaskItem`（每任务一线程）

```cpp
class TaskItem : public QThread {
public:
    void StartTask();
    void StopTask();
    QString taskName() const;
    void setTaskName(const QString& name);           // 任务名同时是队列注册键

    void addTool(FrameToolBase* tool);               // 线性路径工具管理
    void addToolAt(int index, FrameToolBase* tool);
    void removeToolAt(int index);
    void removeTool(QString toolName);
    FrameToolBase* getTool(QString toolName);
    void setTools(QVector<FrameToolBase*> tools);
    void clearTools();

    void addCamera(FrameCameraBase* camera);         // 相机列表管理
    void addCameraAt(int index, FrameCameraBase* camera);
    void removeCameraAt(int index);

    template<typename T> void enqueueData(T&& data);   // 任务级数据入队
    std::any dequeueData();
    std::shared_ptr<FrameDataQueue> dataQueue() const;

    TaskGraph& graph();
    void setGraph(const TaskGraph& g);
    void runOnce();                                    // 单步执行一轮
    bool snapshotNodeOutputs(const QString& nodeId, std::map<std::string, NodeData>& out) const;
    void releaseGraphOutputs();
    QHash<QString, NodeRunState> nodeRunStates() const;
    QVector<ToolRunState> toolRunStates() const;
    int frameCounter() const;
    QString currentNodeId() const;
    void setFrameIntervalMs(int ms);
    int frameIntervalMs() const;
};
```

### 9.3 `TaskController`

```cpp
class TaskController {
public:
    void AddTask(TaskItem* task);
    void RemoveTask(TaskItem* task);
    void StartAllTasks();
    void StopAllTasks();
    void ClearAllTasks();
    void StartTaskByName(const QString& taskName);
    void StopTaskByName(const QString& taskName);
    void RemoveTaskByName(const QString& taskName);
    static TaskController& instance();
};
```

### 9.4 运行态枚举

```cpp
enum class NodeRunState : int { Idle = 0, Running, Success, Failed };
```

---

## 10. 工程文件格式（.vfProj）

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
            "id": "UUID",
            "type": "ImageSourceTool",
            "title": "图像源",
            "x": 100.0,
            "y": 200.0,
            "params": { "imagePath": "D:/img/in.png" }
          }
        ],
        "edges": [
          {
            "id": "UUID",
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

- 顶层 `version` 当前固定为 `1`；
- 缺省扩展名自动补 `.vfProj`；
- 反序列化时 `type` 经 `ToolFactory::create` 创建工具；`params` 原样传给 `LoadParamsFromJson`；未注册的 `typeId` 产生空工具节点。

---

## 11. 主程序入口与无头模式

```cpp
// main.cpp
// 参数：--headless <project.vfProj> 无 GUI 运行
// 流程：setupDllSearchPath → QApplication/QCoreApplication → vflog::configure →
//       installQtLogBridge → installCrashHandler → ToolPluginManager::loadAll →
//       （headless: loadProject → StartAllTasks → 信号轮询退出）
//       （GUI: VisionFrame 主窗口 → exec）
```

退出码：`0` 正常；`1` 缺少工程路径；`2` 工程加载失败。

---

## 12. 跨平台导出宏汇总

| 库 | 导出宏 |
|---|---|
| FarmeToolBase | `FARMETOOLBASE_API` |
| FrameLog | `FRAMELOG_API` |
| FrameCameraBase | `FRAMECAMERABASE_API` |
| FrameImageView | `FRAMEIMAGEVIEW_API` |
| FrameToolRegistry | `FRAMETOOLREGISTRY_API` |
| 插件契约导出 | `VF_PLUGIN_EXPORT`（extern "C"） |