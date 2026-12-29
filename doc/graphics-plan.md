# 图形交互体系设计与接口草案（2D / 3D）

> 状态：设计草案（v3，未动代码）。依据 2026-12-28 三轮确认：
> 1. 图形作用域为「工具内图形」，不引入空间树；其余交互语义对标 VisionPro 图形类。图形需要**属性页**（类似 VisionPro 工具面板的「图形」页：类型/选择模式/原点/边长/旋转/倾斜/适应图像/中心原点）。
> 2. 直线/圆查找的算法随卡尺图形一起替换为真实卡尺（采样 → 1D 投影找边 → 拟合）。
> 3. 3D 图形与 2D 对等（选中/编辑/新建/标签/属性页）；3D 模板框选用**手绘 box，角点可手动拖动**。
> 4. 3D 视窗左下角 XYZ 坐标轴（固定屏幕长度、随相机旋转、X 红 / Y 绿 / Z 蓝）。
> 5. 图形程序集 `Frame2DGraphic` / `Frame3DGraphic` + 基类 `Frame2DGraphicBase` / `Frame3DGraphicBase`，具体类按名称取（工厂），工具接口 `get2DGraphicBase / set2DGraphicBase`、`get3DGraphicBase / set3DGraphicBase`。
> 6. **算法程序集不依赖 Qt（含 QtCore）**。
> 7. 终端规则：凡「可由上游数据替代界面输入」的输入终端，都注册进终端树（`GetTerminals` 声明，`visibleByDefault=false` 默认不显示），由使用者按需在终端树手动添加；**终端有输入时优先级高于界面参数，并同步更新界面显示**（面板标记来源为终端、对应界面控件置灰）。
> 8. `EdgeFindTool` 保留为独立工具（不并入直线卡尺），自身迁到 `CaliperCore` + 直线卡尺图形。

## 1. 程序集划分

```
FrameToolBase.dll        零 Qt。FRect、FJson（零依赖 JSON）、图形契约（前向声明基类）
     ▲
     ├── Frame2DGraphic.dll   零 Qt。Frame2DGraphicBase + 各 2D 图形类 + 工厂 + 属性描述符 + JSON
     ├── Frame3DGraphic.dll   零 Qt。Frame3DGraphicBase + 各 3D 图形类 + 工厂 + 属性描述符 + JSON
     │       ▲
     │       │（算法程序集只链接这三个，链接后被移除 Qt 依赖）
     ├── FrameImageTools.dll / FramePointTools.dll   零 Qt（OpenCV / PCL）
     │
FrameImageView.dll       Qt Widgets。既有图像/点云视图
Frame2DGraphicUI.dll     Qt Widgets。2D ShapeItem 类体系 + ShapeViewWidget + GraphicPropertyPage
Frame3DGraphicUI.dll     Qt Widgets。3D Graphics3DItem 类体系 + 拾取/手柄 + AxisGizmo + 3D 属性页
     ▲
VisionFrame.exe          宿主；Panel（ToolPanel / PointCloudToolWidget）挂载视图与属性页
```

- 数据（几何/属性/序列化）在零 Qt 的 `Frame*Graphic.dll`，交互渲染在 `Frame*GraphicUI.dll`；工具只连数据 DLL，不牵连 Qt。
- `Frame2DGraphicUI` / `Frame3DGraphicUI` 也可选择合并进 `FrameImageView`（少两个 DLL）；默认按 4 个独立库拆，边界清楚。
- 所有数据 DLL 的公共头同步到 `Include/include`、导入库到 `Include/lib`（沿用现有构建约定）。

## 2. 数据类（零 Qt，`Frame2DGraphic` / `Frame3DGraphic`）

```cpp
// ---------- Frame2DGraphic ----------
enum class FramePropType { Double, Int, Bool, Enum, String, Point2, Point3, ReadOnly };

struct FrameGraphicProperty          // 属性描述符：属性页按它自动生成控件
{
    std::string id;                  // "originX" / "originY" / "sizeX" / "sizeY" / "rotation" / "skew" ...
    std::string label;               // "原点 X"、"边长 X"、"旋转" ...
    FramePropType type{ FramePropType::Double };
    double min{ -1e9 }, max{ 1e9 }, step{ 1.0 };
    std::string unit;                // "px" / "deg"
    std::vector<std::string> enumNames; // Enum 用
    bool readOnly{ false };
};

class FRAME2DGRAPHIC_API Frame2DGraphicBase
{
public:
    virtual ~Frame2DGraphicBase();
    // 身份：按名称取（工厂名 = 类名去掉前缀，如 "RotatedRect" / "LineCaliper"）
    virtual std::string typeName() const = 0;
    virtual std::string displayName() const = 0;      // "旋转矩形" / "直线卡尺"
    // 属性（几何 + 样式 + 卡尺参数统一走属性表；结果数值为 readOnly 属性）
    virtual std::vector<FrameGraphicProperty> properties() const = 0;
    virtual double getNumber(const std::string& id) const { (void)id; return 0.0; }
    virtual void   setNumber(const std::string& id, double v) { (void)id; (void)v; }
    virtual bool   getBool(const std::string& id) const { (void)id; return false; }
    virtual void   setBool(const std::string& id, bool v) { (void)id; (void)v; }
    virtual std::string getString(const std::string& id) const { (void)id; return {}; }
    virtual void   setString(const std::string& id, const std::string& v) { (void)id; (void)v; }
    virtual std::vector<double> getDoubles(const std::string& id) const { (void)id; return {}; }
    virtual void   setDoubles(const std::string& id, const std::vector<double>& v) { (void)id; (void)v; }
    // 通用操作（对应属性页按钮）
    virtual void fitToImage(int imgW, int imgH) { (void)imgW; (void)imgH; } // 适应图像
    virtual void centerToImage(int imgW, int imgH) { (void)imgW; (void)imgH; } // 中心原点
    // 持久化与拷贝
    virtual std::string toJson() const = 0;
    virtual bool fromJson(const std::string& json) = 0;
    virtual std::unique_ptr<Frame2DGraphicBase> clone() const = 0;
    // 界面态（不持久化）
    bool selected{ false };
    bool readOnly{ false };          // 结果图形：仅显示，不参与编辑/回写
    // 样式
    int    color{ 0 };               // ARGB，0=默认
    double lineWidth{ 1.0 };
};

class FRAME2DGRAPHIC_API Frame2DGraphicFactory       // 按名称取
{
public:
    static std::unique_ptr<Frame2DGraphicBase> create(const std::string& typeName);
    static std::vector<std::string> typeNames();     // 属性页「图形类型」下拉按此列出
};
```

具体类（2D）：`Frame2DGraphicRect`、`RotatedRect`、`Circle`、`Ellipse`、`Line`、`Polyline`、`Point`、`Arc`、`Label`、`LineCaliper`、`CircleCaliper`。属性表：

| 类 | 几何属性 | 说明 |
|---|---|---|
| Rect | originX originY sizeX sizeY rotation skew | 轴对齐可加旋转/倾斜；属性页字段与截图一致 |
| RotatedRect | originX originY sizeX sizeY rotation skew | = VisionPro `CogRectangleAffine` |
| Circle | originX originY radius | 原点=圆心 |
| Ellipse | originX originY sizeX sizeY rotation | |
| Line | x1 y1 x2 y2 | |
| Polyline | pointCount + p0x/p0y …（或 `getDoubles("points")`） | 支持闭合 |
| Point | originX originY | |
| Arc | originX originY sizeX sizeY startAngle sweepAngle | |
| Label | originX originY + text / fontSize / background | 文字标签，中文由 Qt 渲染 |
| LineCaliper | originX originY sizeX sizeY rotation，teeth，polarity，edgeThreshold，edgeSelect，结果只读：edgePoints / fitLineAngle / fitLineOffset | 组合图形：搜索矩形 + 卡齿 + 边点 + 拟合线 |
| CircleCaliper | originX originY innerRadius outerRadius startAngle sweepAngle，teeth，polarity，edgeThreshold，edgeSelect，结果只读：edgePoints / fitCenterX/Y / fitRadius | 组合图形：扇环 + 径向卡齿 + 边点 + 拟合圆 |

具体类（3D）：`Frame3DGraphicMarker`、`Segment`、`Polyline`、`Label`、`Box`（OBB：center、halfSize、rotation/quaternion；属性页也给 8 个角点坐标只读/可编辑）、`Plane`、`Sphere`、`Cylinder`、`LineCaliper3D`（3D 直线卡尺：搜索框中心/搜索方向/平面法向/长/深/厚差/齿数/极性，4 角点手柄、卡齿采样线、边点与拟合 3D 直线结果；配套工具 `PointCloudLineCaliperTool`）。3D 属性 id 用 `centerX/Y/Z`、`sizeX/Y/Z`、`rx/ry/rz` 等；Box 另暴露 `corner[0..7]` 作为角点手柄的可拖数据。

## 3. 工具契约（`FrameToolBase`，插件 API 6 → 7）

只做前向声明，不 include 图形头：

```cpp
class Frame2DGraphicBase;
class Frame3DGraphicBase;

// ---- 2D 图形 ----
virtual int  get2DGraphicCount() const { return 0; }                       // 0 = 不支持图形编辑
virtual Frame2DGraphicBase* get2DGraphicBase(int index) const { (void)index; return nullptr; } // 非拥有
virtual void set2DGraphicBase(int index, Frame2DGraphicBase* g) { (void)index; (void)g; }        // 接管所有权；index<0 追加；nullptr 删除
virtual int  get2DResultGraphicCount() const { return 0; }                // 只读结果图形（边点/拟合线/标签）
virtual Frame2DGraphicBase* get2DResultGraphicBase(int index) const { (void)index; return nullptr; }

// ---- 3D 图形 ----
virtual int  get3DGraphicCount() const { return 0; }
virtual Frame3DGraphicBase* get3DGraphicBase(int index) const { (void)index; return nullptr; }
virtual void set3DGraphicBase(int index, Frame3DGraphicBase* g) { (void)index; (void)g; }
virtual int  get3DResultGraphicCount() const { return 0; }
virtual Frame3DGraphicBase* get3DResultGraphicBase(int index) const { (void)index; return nullptr; }
```

- `get2DGraphicCount()==0` 且旧 `getRoiRect` 为 false → 不支持图形编辑；旧 `getRoiRect` **保留**，宿主探测顺序新接口 → 旧接口。
- 工具持有 `std::vector<std::unique_ptr<Frame2DGraphicBase>>`；`set2DGraphicBase` 接管所有权（对象由 `Frame2DGraphicFactory::create` 创建，虚析构导出，同 CRT 释放）。
- 图形进 `SaveParamsToJson/LoadParamsFromJson`（字段 `"graphics": [ { "type": "...", ... }, ... ]`，由各 `toJson/fromJson` 负责）。
- 契约补齐到 `doc/plugin-contract.md` 新增 8.4。

### 3.1 终端声明与「终端优先」规则

沿用现有 `FTerminal::visibleByDefault` 机制，作为所有可被上游数据替代的输入的统一规范：

1. **全量声明、默认不显示**：凡「可由上游数据替代界面输入」的输入终端（如 `PointCloudRegistrationTool` 的 `Template`、各类可选 `Reference` 等）一律在 `GetTerminals` 里声明为 `isInput=true, optional=true, visibleByDefault=false`。终端进终端树（`TerminalPicker` 可取回），但节点上默认不显示，由使用者在终端树上手动加回来。
2. **终端有输入 > 界面参数**：执行时若该终端已连线且上游有数据，则忽略界面上的对应输入源（文件路径 / 手填值 / 界面图形），改用终端数据；未连线则回退界面参数。同一规则覆盖：3D 模板匹配（`Template` 点云优先于 `templatePath`）、带 `Reference` 的点云工具、以及今后带可选输入的所有工具。
3. **界面随终端更新**：面板检测到终端有输入时，要把界面参数状态同步刷新——显示当前来源为终端（如「模板来源：输入终端 Template（上游块.工具.Output）」），对应的路径编辑框/选择控件置灰且值显示为实际生效值；终端断开后恢复界面可编辑。由 `IToolEditorHost::fetchInput(pinName, &out)` 探测终端是否有上游数据（必要时补一个轻量 `hasInput(pinName)` 避免为刷新界面取整份点云）。
4. 图形的联动作同样规则：3D 模板框选时，`Box` 画在 `Template` 终端上游点云的视图中（`Box` 本身仍是工具图形，随工具 JSON 持久化）。

## 4. 属性页（对标截图，无空间树）

`GraphicPropertyPage`（Qt Widget，自动生成，挂在 `ToolPanel` 新增的「图形」Tab 与 `PointCloudToolWidget` 的「图形」Tab）：

```
┌ 图形 ─────────────────────────────────────────────┐
│ 图形类型   [ 旋转矩形 ▼ ]   图形 [ 1/2 ▼ ] [新建][删除] │ ← 工厂 typeNames / 多图形切换
│ 所选空间   [ 使用输入图像空间 ]（固定，无空间树）        │
│ 选择模式   (●) 原点  ( ) 中心  ( ) 3 点                │ ← 决定视图里新建时的拖拽方式（3 点已实现）
│  原点 X   [ 212.459 ]   边长 X [ 137.754 ]             │
│  原点 Y   [  48.525 ]   边长 Y [ 137.155 ]             │
│  旋转     [   -7.0  ] deg   倾斜 [ 0.0 ] deg           │
│  [ 适应图像 ] [ 中心原点 ]                              │
│ 结果（只读）：边点数 / 拟合角度 / 圆心 / 半径 …           │ ← 执行后刷新
└────────────────────────────────────────────────────┘
```

- 控件由 `properties()` 描述符自动生成（Double/Int/Enum/String/Point/只读），新增图形类不用改属性页。
- 双向同步：视图拖动/角点 → 图形对象改 → 属性页刷新；属性页改 → 图形对象改 → 视图重绘；`set2DGraphicBase` 仅在类型切换/新建/删除时调用，几何修改直接作用于 `get2DGraphicBase` 返回的对象。
- 「选择模式」对应视图新建方式：原点=从角点拖；中心=从中心拖；3 点=依次点 3 个点（第 1 点原点、第 2 点定长边方向与长度、第 3 点定宽度，支持旋转矩形/椭圆/卡尺；右键或 Esc 取消）。
- 当前图形高亮由 `selected` 驱动；属性页与视图通过 `ShapeViewWidget::selectedGraphicChanged` 联动。

## 5. 2D 交互视图（`Frame2DGraphicUI`）

`ShapeViewWidget`（由 `RoiImageViewWidget` 演化，旧接口保留）：

```
Frame2DGraphicItem 基类（QGraphicsItem 派生，场景原点=图像原点，坐标=图像像素）
  ├─ RectItem / RotatedRectItem / CircleItem / EllipseItem / LineItem /
  │   PolylineItem / PointItem / ArcItem / LabelItem
  └─ LineCaliperItem / CircleCaliperItem（组合：搜索区 + 卡齿 + 结果点 + 拟合线/圆）
```

- 基类统一：命中、屏幕像素恒定手柄（`ItemIgnoresTransformations` 子项或按 view scale 反算，替代 `RectRoiItem` 的像素固定尺寸）、hover 光标、选中高亮、拖拽→`setNumber` 回写→`edited()`；`readOnly` 图形不参与命中。
- 每个 item 只持有 `Frame2DGraphicBase*`（非拥有，指向工具/编辑副本持有的对象），渲染操作从图形的属性表取值。

## 6. 3D 交互视图（`Frame3DGraphicUI` 或并入 `FrameImageView`）

- `Frame3DGraphicItem` 基类：持 `Frame3DGraphicBase*`；用同一 `viewProjectionMatrix` 投影控制点到屏幕；命中测试在屏幕空间做（线段距离/点在多边形内，容差 8px）；`paint(QPainter&)` 画线/面/文字/手柄。
- 点云仍走 GL，图形/文字/手柄/坐标轴在 `PointCloudCanvas::paintGL` 末尾用 `QPainter` 叠加（始终可见，同现 `CloudGraphics` 语义）；注意 HiDPI（`devicePixelRatio`）。
- `AxisGizmo`：左下角固定 70px，按相机旋转矩阵画单位轴，X 红 / Y 绿 / Z 蓝，不可选中、不属于图形列表。
- 3D 图形新建/编辑：
  - `Box`（OBB）：**手绘 box，角点可拖**——视图中显示 8 个角点手柄，拖任一角点以对角点为锚、沿盒子局部三轴重算中心/半长，实时重画；面手柄平移/拉伸、姿态手柄旋转；新建时在视图里拖出初始盒或直接拖角点成形。「模板点」以盒内点实时高亮预览，不强制橡胶框选自动 OBB。
  - `Plane`/`Sphere`/`Cylinder`：属性页数值 + 中心/轴向手柄。
  - 结果图形（位姿坐标系三轴 + 标签等）只读叠加。
- 3D 属性页同 4（`centerX/Y/Z`、`sizeX/Y/Z`、`rx/ry/rz`、Box 的 8 个角点、结果只读量）。
- 现存 `CloudGraphics` 保留兼容（内部转只读图形）；`PointCloudToolWidget.cpp:1067-1120` 临时拼装迁到工具 `get3DResultGraphicBase`。

## 7. 卡尺算法替换（`FrameImageTools`，零 Qt）

抽出 `CaliperCore.{h,cpp}`（纯 OpenCV）：
- 直线卡尺：沿搜索矩形长边均布 N 齿 → 每齿垂直方向取 1D 灰度剖面（双线性、亚像素）→ 平滑→一阶差分→按极性/阈值/edgeSelect 取边点 + 抛物线亚像素精修 → 去粗差（RANSAC/中值残差）→ 总体最小二乘拟合直线 → 输出角度/偏移/边点。
- 圆弧卡尺：扇环内沿半径均布齿 → 径向剖面同上找边 → 边点 RANSAC 圆 + 几何最小二乘精修（Kasa 初值）。
- 迁移：`LineFindTool`（Canny+霍夫 → 直线卡尺）、`CircleFindTool`（HoughCircles → 圆卡尺）均替换；`EdgeFindTool` **保留为独立工具**（typeId 不变，不并入 LineFind），自身改为复用 `CaliperCore` + 直线卡尺图形（它本来就是逐行/列梯度找边 + `fitLine`，`ScanDirection` 映射为搜索框方向）；旧参数 JSON 的 ROI 字段自动转默认卡尺图形。
- 结果以只读图形通过 `get2DResultGraphicBase` 返回（边点、拟合线/圆、角度/半径标签），不再用 `MatchOverlay.h` 的 `putText` 烧进输出图。

## 8. 去 Qt 化（P0，独立先做）

现状：`FrameImageTools` / `FramePointTools` 链接 `Qt5::Core`，用法统计：
- `QJsonDocument` 180 处、`QJsonObject` 137 处、`QByteArray` 56 处（各工具 `SaveParamsToJson/LoadParamsFromJson`）；
- `QString/QStringLiteral` 32 处（ScriptTool 23，FormatTool 5，TemplateMatch 2，其余路径字符串）；
- `QProcess` 7 处、`QFile` 3 处、`QCoreApplication` 2 处（仅 `ScriptTool`）。

方案：
1. `FrameToolBase` 新增零依赖 `FJson`（小型 JSON DOM，解析/序列化/取值，约 300 行，公共头）。
2. 工具的序列化机械改写（`QJsonObject o; o["x"]=..; QJsonDocument(o).toJson()..` → `FJson::Object ...`），约 50 个 .cpp；可先加一层薄封装减少改动量。
3. 路径/字符串改 `std::string`；`ScriptTool` 的进程启动改原生 API（Windows `CreateProcess`、Linux `fork/exec`），或把 `ScriptTool` 单独拆成独立程序集避免连累整个 `FrameImageTools`。
4. 两个工具程序集 CMake 去掉 `Qt5::Core`，验证运行期不加载任何 Qt DLL。
5. 新增的 `Frame2DGraphic` / `Frame3DGraphic` 从第一天就零 Qt。

## 9. 分期

| 期 | 内容 | 规模 |
|---|---|---|
| P0 | 去 Qt：`FJson` + 工具序列化改写 + ScriptTool 进程改造 + CMake 去 `Qt5::Core` | 中（机械、面广） |
| P1 | `Frame2DGraphic` 数据类/工厂/属性表/JSON + `Frame2DGraphicUI`（ShapeItem/ShapeViewWidget）+ `GraphicPropertyPage` + 契约接口（`get2DGraphicBase/set2DGraphicBase`）+ 「终端优先/界面同步」规则落到 `IToolEditorHost` + 先接入 1 个示例工具 | 大 |
| P2 | `CaliperCore` + LineCaliper/CircleCaliper 数据与 UI 图形 + LineFind/CircleFind/EdgeFind 三个独立工具迁移 + 面板「图形」Tab | 大 |
| P3 | `Frame3DGraphic` + `Frame3DGraphicUI`（拾取/手柄/QPainter 叠加）+ AxisGizmo + `CloudGraphics` 迁移 + 3D 属性页 | 大 |
| P4 | 3D 模板框选：`PointCloudRegistrationTool` 增加 `Template` 可选输入终端（默认隐藏、终端树可取）+ `Box` 手绘/角点拖动 + 终端优先与界面同步 + 模板取盒内点 | 中 |
| P5 | 兼容迁移、`plugin-contract.md` 8.4、示例与 headless 冒烟 | 小 |

风险：契约 6→7 需全部插件 DLL 重编；`FrameToolBase` 新头（`FJson.h`、图形前向声明）进公共头同步；手柄屏幕恒定；HiDPI；Qt 移除后需回归所有工具的 JSON 存取。

## 10. 结论

原两项待确认已由胡工确认，实现按本稿执行：3D 模板匹配的 `Template` 输入终端（终端树可取、有输入优先于 `templatePath` 并同步界面）、`EdgeFindTool` 保留独立工具。后续按 §9 分期推进。

## 11. 实现记录（2026-12-28 已落地）

- **P0 去 Qt**：`FarmeToolBase/FJson.h`（零依赖 JSON，含 FByteArray/FString）；两个工具程序集序列化全部改写；`ScriptTool` 改为平台原生子进程（Win CreateProcess / POSIX fork+exec）；`ToolFactory` 改 `std::string/std::vector`，`FrameToolPlugin.h` 的界面编辑器部分以 `VF_UI_EDITOR_PLUGIN` 宏隔离；`FrameImageTools.dll` / `FramePointTools.dll` 运行期不再导入任何 Qt DLL（`FrameToolRegistry.dll` 仍带 Qt，仅宿主界面用）。
- **图形程序集**：`Frame2DGraphic.dll`、`Frame3DGraphic.dll`（数据类 + 工厂 + 属性描述符 + JSON，零 Qt）。界面实现并入既有 `FrameImageView`（未拆 `Frame2DGraphicUI` / `Frame3DGraphicUI`，少两个 DLL）：`Frame2DGraphicItem`（渲染/手柄）、`ShapeViewWidget`（继承 `RoiImageViewWidget`，兼容旧 ROI 编辑）、`GraphicPropertyPage`（2D/3D 通用属性页，按 properties() 自动生成控件）；`PointCloudCanvas` 增加 3D 图形屏幕叠加、拾取/拖角点/平移、左下角 XYZ 坐标轴（X 红/Y 绿/Z 蓝）。
- **契约**：`VF_PLUGIN_API_VERSION` 6 → 7；`FrameToolBase` 新增 `get2D/3DGraphicBase`、`set2D/3DGraphicBase`、`get2D/3DResultGraphicBase`；`plugin-contract.md` 新增 8.4。
- **工具**：`CaliperCore`（直线/圆弧卡尺：亚像素 1D 剖面找边 + 抛物线精修 + 残差剔除 + TLS/Kasa 拟合）；`LineFindTool / CircleFindTool / EdgeFindTool` 改为卡尺图形 + 新算法，旧 ROI/参数 JSON 自动迁移；`PointCloudRegistrationTool` 增加 `Template`（可选隐藏终端，终端优先于 `templatePath`）、模板框 `Box`（角点手柄可拖，`alignBoxToCloud` 首次贴合包围盒）、位姿标签结果图形。
- **界面**：`ToolPanel` 图像视图升级为 `ShapeViewWidget`，新增「图形」Tab（图形类型/当前图形/新建删除/所选空间/选择模式 原点·中心/动态属性区/适应图像/中心原点/只读结果）；`PointCloudToolWidget` 工具栏加「图形...」打开 3D 图形属性页（模板框），点云视窗直接拖角点。
- **验证**：全量构建通过；`05_模板匹配与特征定位`（LineFind/CircleFind/EdgeFind 旧参数迁移）与 `09_3D模板匹配与比对`（templatePath 回退）无头运行产出正常。
- **补充完成（同日第二轮）**：
  - 选择模式「3 点」已实现（`GraphicPropertyPage` 第三档单选 → `ShapeViewWidget::setCreateMode(2)`，依次点 3 点成形、Esc/右键取消，视图带点击点与连线预览；矩形/旋转矩形/椭圆/弧/卡尺分别按 3 点语义换算）。
  - 示例 `10_模板匹配与特征定位` 的圆查找改为覆盖左圆孔（圆心 320,300、环带 38~48px、32 齿、极性由暗到亮、取最后一个边）的圆弧卡尺；无头运行 `circles=1.0 r=46.4 cx=320.0 cy=300.0`。
  - 新增 3D 直线卡尺类 `Frame3DGraphicLineCaliper`（`LineCaliper3D`）与配套工具 `PointCloudLineCaliperTool`（逐齿找最外侧点 + PCA 拟合 3D 直线，输出 EdgeCount/DirX/DirY/DirZ）；`PointCloudCanvas` 渲染搜索框、卡齿、边点（黄）与拟合线（橙）；`PointCloudToolWidget` 的「图形...」属性页按工具图形类型自动给出 Box 或 LineCaliper3D。冒烟：`line.xyz` 上 edges=16、dir=(0.918,0.304,0.253)（真值 0.917/0.306/0.255）。
- **已知简化**：3D 属性页仅对模板框（Box）与 3D 卡尺开放；3D 卡尺对点云的找边规则是「齿带内沿深度方向最外侧点」（按极性取 -V/+V 端），不是灰度梯度。

## 12. 页面调整（对齐 VisionPro 编辑控件，2026-12-28 第三轮）

参考 `VisionPro9.5 中文版.Documentation.chm`（已解包到 `D:/WorkSpace/232cb/vpdoc/html`）中
「卡尺编辑控件 / 查找圈子编辑控件 / PMAlign 编辑控件」的页签与交互后调整：

- **取消独立的「图形」页签**：`GraphicPropertyPage` 改为可内嵌（`setCompactMode(true)` 隐藏类型/图形选择/新建删除/空间行，保留选择模式与适应图像/中心原点按钮；新增 `setPropertyFilter` 按指定属性与顺序裁剪行）。各工具在自己的参数页里嵌入它，参数与图形项在同页编辑、双向同步。
- **卡尺工具页签（LineFind / CircleFind / EdgeFind）**：对齐 VisionPro 编辑控件
  `设置`（极性/对比度阈值/边缘选择）→ `卡尺设置`（卡尺数量/搜索长度/搜索深度/方向/中心）→ `结果` → `终端`；原来是「参数（提示）+ 单独图形页」。
  工具页 `ToolPanel` 新增 `setParamTabName` / `addToolPage`，`setResultPage` 统一插在「终端」之前。
- **2D 模板匹配（TemplateMatchTool）**：新增训练区域图形（旋转矩形，`get2DGraphicBase` 契约 + JSON `region` 持久化），
  图像区**始终显示**并可直接拖手柄/拖拽重建（3 点法也支持）；页签对齐 PMAlign：
  `训练参数`（原参数页）→ `训练区域与原点`（内嵌属性页：原点X/Y、边长X/Y、旋转、倾斜、选择模式、适应图像/中心原点）→ `结果` → `终端`。
  训练时用区域 3 点仿射把旋转/倾斜矩形拉正裁剪模板（支持 skew）；特征点预览按基向量映射回训练图，不再烧矩形框。
- **3D 工具面板（PointCloudToolWidget）**：去掉「图形...」弹窗，图形属性页内嵌在左侧参数栏底部（仅工具存在 3D 图形时显示，
  模板框 / 3D 直线卡尺通用）；点云视窗始终显示图形并可拖手柄，属性页与视窗双向同步。
- **区域/图形常显**：`ToolPanel::syncGraphics` 由工具的图形契约自动同步到 `ShapeViewWidget`，空白处拖拽/3 点按当前图形类型重建（替换该图形），
  不再依赖「显示结果」开关或某个页签是否打开。
- 保留限制：卡尺的「边缘对 / 卡尺计分 / 点结果明细」、PMAlign 的「Tune / 搜索区域 / 运行参数」等 VisionPro 高级页签未逐项复刻，
  现有工具没有对应算法参数；如需要可在此页签骨架上继续加。
