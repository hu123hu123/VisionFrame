# 深度图（Range Image）数据格式规范（v1.1 草案）

> 状态：2026-12-31。目的：先统一「3D 相机输出的 2D 深度图 + 对齐彩色/灰度图」在 VisionFrame 内的数据结构、坐标模型、终端类型、文件格式与工具约定；相机采集后面再接。
> 关联：`doc/update-plan-vtk-record.md` §2.7 / 阶段 5B。
> 调研参考：
> - Cognex VisionPro `CogImage16Range`（16 位高度数据 + visible pixel mask + 3D/2D transform + 坐标空间树；构造 `CogImage16Range(CogImage16Grey pixels, int MissingPixelValue, ICog3DTransform RootFromSensor3D)`）：docs.cognex.com `T_Cognex_VisionPro_CogImage16Range.htm`
> - VisionPro 3D 工具输入属性统一为 `InputImage`（类型 `CogImage16Range`），如 `Cog3DRangeImagePlaneEstimatorTool.InputImage` / `HeightCalculatorTool.InputImage` / `CrossSectionTool.InputImage`
> - Basler blaze 深度图：16 位灰度 z，`z = gray * Scan3dCoordinateScale`；针孔模型 `x=(u-cx)*z/f`，`y=(v-cy)*z/f`；无效值 `Scan3dInvalidDataValue` 默认 0
> - LMI Gocator 16 位高度图：`X = Xoffset + Px*Xres`、`Y = Yoffset + Py*Yres`、`Z = Zoffset + Pz*Zres`，`Pz=0` 为无效
> - 通用 RGB-D/ROS 惯例：16UC1（通常 mm）+ 尺度因子，或 32FC1（米，无效 NaN）；深度与彩色对齐（D2C）

## 1. 设计前提

- 工业 3D 相机（结构光 / ToF / 激光轮廓）典型输出：**一张 2D 彩色或灰度图 + 一张与之像素对齐的深度图**（每像素一个 Z 值）。
- 不同厂商的深度图坐标模型分两类：
  1. **线性比例/偏移（正交尺度）**：`X = xOffset + u*xScale`，`Y = yOffset + v*yScale`，`Z = zOffset + raw*zScale`（VisionPro `Cog3DTransformLinear` / Gocator）；
  2. **针孔透视**：`Z = zOffset + raw*zScale`，`X = (u-cx)*Z/fx`，`Y = (v-cy)*Z/fy`（Basler blaze、常见 RGB-D/ToF 相机）。
- VisionPro 的 `CogImage16Range` 也是 2D 栅格：16 位高度像素 + **visible pixel mask**（无效像素用 mask 置 0）+ 3D/2D 变换 + 坐标空间树；大部分 3D 工具直接在它上面按像素/邻域计算。
- 因此 VisionFrame 把**深度图作为一等数据类型**，同时支持上述两种坐标模型；点云（`FPointCloud`）作为派生/并行形态保留。

## 2. 核心结构 `FRangeImage`

放在 `FarmeToolBase/RangeImage.h`（随 `Include/include` 发布）。约束同 `PointCloud.h`：**不依赖 Qt / OpenCV / PCL / VTK**，只用标准库 POD 与 `std::vector`。

```cpp
// 像素坐标：u: 0..width-1 左->右；v: 0..height-1 上->下；+Z 离开相机
// 无效像素统一为 NaN（等价 VisionPro visible pixel mask=false；不单独存 mask）
//
// 坐标模型（二选一，由 source 显式设置；默认 ScaleOffset 且参数为 0 视为未标定）：
//   ScaleOffset:  X = xOffset + u * xScale
//                 Y = yOffset + v * yScale
//                 Z = depth[v * width + u]         （米，已换算）
//   Pinhole:      Z = depth[v * width + u]
//                 X = (u - cx) * Z / fx
//                 Y = (v - cy) * Z / fy
// 若 hasPose == true，再把 (X,Y,Z) 左乘 rotation + translation 变换到工作空间（等价 RootFromSensor3D）。
struct FRangeImage
{
    enum CoordModel : uint8_t { ScaleOffset = 0, Pinhole = 1 };

    int32_t width  = 0;
    int32_t height = 0;

    // 主数据：width*height 个 float，单位米；行优先 index = v * width + u；无效 = NaN。
    std::vector<float> depth;

    // ---- 坐标模型 ----
    CoordModel model = ScaleOffset;
    // ScaleOffset 模型（米/像素，米）：
    double xScale = 0.0, yScale = 0.0;
    double xOffset = 0.0, yOffset = 0.0;
    // Pinhole 模型（像素；畸变假定已由相机/标定校正，v1 不存畸变系数）：
    double fx = 0.0, fy = 0.0, cx = 0.0, cy = 0.0;

    // ---- 原始量化信息（depth 已换算为米，以下仅记录来源；导出时用于还原 raw）----
    double zScale  = 0.0;   // 米/原始单位（未设置 0 表示未知）
    double zOffset = 0.0;   // 米：depth = raw * zScale + zOffset
    double invalidRaw = 0.0;// 原始无效值（常见 0 或 65535；无效像素在 depth 中已是 NaN）

    // ---- 坐标系 / 外参（等价 VisionPro RootFromSensor3D）----
    std::string coordinateSpace = "Sensor3D";
    bool   hasPose = false;
    double rotation[9]    = {1,0,0, 0,1,0, 0,0,1}; // 行主序 3x3
    double translation[3] = {0,0,0};               // 米

    // ---- 帧元数据 ----
    double   timestamp = 0.0; // 秒
    uint64_t frameId   = 0;   // 帧序号（配对彩色图用；彩色图无 frameId 时按同前缀/同序号配）
    int64_t  encoder   = 0;   // 编码器计数（激光轮廓/线扫，无则 0）

    // ---- 访问器 ----
    size_t size() const noexcept { return static_cast<size_t>(width) * static_cast<size_t>(height); }
    bool   empty() const noexcept { return width <= 0 || height <= 0 || depth.size() != size(); }
    bool   validPixel(int u, int v) const noexcept {
        if (u < 0 || v < 0 || u >= width || v >= height) return false;
        return depth[static_cast<size_t>(v) * width + u] == depth[static_cast<size_t>(v) * width + u];
    }
    float  at(int u, int v) const noexcept { return depth[static_cast<size_t>(v) * width + u]; }
};

using FRangeImagePtr = std::shared_ptr<const FRangeImage>;
```

### 2.1 字段约定

| 字段 | 约定 |
|---|---|
| `depth` | 唯一权威数据；`width*height` float32（米），行优先；无效 = NaN。存轴向深度 Z，不是欧氏距离 |
| `model` | `ScaleOffset`（VP `Cog3DTransformLinear` / Gocator）或 `Pinhole`（Basler/RGB-D 相机）；由采集/导入源显式设置 |
| `xScale/yScale/xOffset/yOffset` | ScaleOffset 模型的像素→X/Y 换算（米/px、米） |
| `fx/fy/cx/cy` | Pinhole 模型焦距与主点（像素）；v1 不存畸变，深度图要求已校正 |
| `zScale/zOffset/invalidRaw` | 原始量化→米的换算与无效值标记；`depth` 已换算成米。导入 16 位图时 `raw==invalidRaw` → NaN，其余 `raw*zScale+zOffset` |
| `coordinateSpace` | 默认 `"Sensor3D"`（与 VP 命名一致）；多坐标系树留到标定子系统 |
| `hasPose/rotation/translation` | 可选 Sensor3D→工作空间变换（等价 `RootFromSensor3D`）；`hasPose=false` 即恒等 |
| `timestamp/frameId/encoder` | 帧元数据；深度图与对齐彩色图配对用 |

**与 VisionPro `CogImage16Range` 的对应关系**
- `depth`（float 米、NaN 无效） ⇔ `PixelData`(CogImage16Grey) + `VisibleMask`：VP 用 8 位 mask 标有效像素、无效像素值未定义；我们统一用 NaN 表达「无效」，信息等价且避免「0 是有效深度还是无效」的歧义。导出 16 位时 NaN 写回 `invalidRaw`。
- `zScale/zOffset/invalidRaw` ⇔ 像素值到高度的线性变换 + `MissingPixelValue`。
- `model/尺度/内参` + `hasPose` ⇔ `RootFromSensor3D`（线性变换）或针孔内参 + 外参。
- `coordinateSpace` ⇔ 坐标空间树中的空间名（v1 只存一个名字 + 一个可选外参，完整空间树后补）。
- **空间树衔接（见计划 §2.8）**：v1 的 `coordinateSpace + hasPose` 是单空间特例；引入最小 `FCoordinateSpaceTree` 后，`FRangeImage` 改为携带 `shared_ptr<const FCoordinateSpaceTree>` + `selectedSpaceName3D/2D`，默认树仅含 `Root/Sensor3D/Raw2D`（行为与 v1 单空间等价）；`toPointCloud/fromPointCloud` 用选中空间到根空间的变换替代 `hasPose`。

### 2.2 深度的语义（必须明确）

- `depth` 存**沿相机光轴的轴向 Z**，不是欧氏距离；输出径向距离的传感器由导入适配器换算为 Z。
- 单位统一**米**（与 `FPointCloud` 一致）；显示/参数可按 mm 呈现后换算。
- 无效像素统一 NaN；禁止用 0 表示无效（0 可能是合法高度，或减去 zOffset 后的有效值）。
- 未标定（`xScale/yScale==0` 且 `fx==0`）的深度图只能做像素计算与显示，不得转物理坐标/点云（转换接口应失败并给出原因）。

## 3. 终端与类型

- 新增 `PinType::RangeImage`，追加在 `PinType` 枚举末尾（`PointCloud` 之后），已有枚举整数值不变；`VF_PLUGIN_API_VERSION` +1。
- 终端载荷：`NodeData` 内为 `FRangeImagePtr`，语义同 `FPointCloudPtr`：**不可变快照**，上游下一帧不影响已产出的帧。
- **主输入终端名统一为 `InputImage`**（与 VisionPro 各 3D 工具的 `InputImage` 属性名一致），类型 `RangeImage`；可选区域/掩膜等辅助输入沿用 VP 命名（`Region`、`BasePlane` 等）。
- 对齐彩色/灰度图走现有 `Image` 终端（`cv::Mat` 8U/16U，BGR/GRAY），与 `RangeImage` 同宽高、同 `frameId` 配对；需要颜色的工具加可选输入（建议名 `ColorImage`，不分入主输入）。
- 输出：数值类照常（`Double/Int/Bool`）；深度结果输出 `RangeImage` 或 `Image`（如高度图/诊断图，按 VP 工具输出语义）；几何结果输出原有类型（`Plane`、点云等）。
- 现有 `PointCloud` 输入继续保留；工具同时支持两种输入的过渡策略见 §4.4。

## 4. 坐标换算与互转

### 4.1 像素 → 3D 点
```
if model == ScaleOffset:
    X = xOffset + u * xScale
    Y = yOffset + v * yScale
else (Pinhole):
    X = (u - cx) * Z / fx
    Y = (v - cy) * Z / fy
Z = depth[v*width + u]
若 hasPose: (X,Y,Z) = rotation * (X,Y,Z) + translation
```

### 4.2 深度图 → 点云（`RangeToPointCloudTool` / `FRangeImage::toPointCloud`）
- 遍历有效像素按 §4.1 生成点（行优先）；
- 若配对彩色图存在（同宽高），把对应像素 RGB 填入 `FPointCloud::rgb`；否则无颜色；
- 点云坐标系 = `coordinateSpace`（若 `hasPose` 已应用则已是工作空间，可用参数选择是否应用 pose）。

### 4.3 点云 → 深度图（`PointCloudToRangeTool`）
- 投影方式：
  - **Pinhole**：用 `fx/fy/cx/cy` 把点投影到像素 `u = fx*X/Z + cx`，`v = fy*Y/Z + cy`（仅 Z>0）；
  - **ScaleOffset**：按 `xScale/yScale/xOffset/yOffset`（或由用户给定分辨率与范围）投影到 (u,v)；
  - 自动模式：源点云带相机空间/内参时用 Pinhole，否则用 ScaleOffset 沿指定轴投影；
- 同一像素多点竞争：**默认取最近（最小 Z）**（对应相机视线可见表面）；提供 `farthest/maxZ`、`mean` 可选；无点像素 NaN；
- 输出的 `FRangeImage` 继承源点云的坐标系/尺度（若可推导）。

### 4.4 与现有 2D 工具、点云工具的共存
- 深度图当 2D 图：`FRangeImage → cv::Mat CV_32F`（米，NaN）或按 `zScale/zOffset` 还原 `CV_16U`，供现有 2D 工具；反向需带元数据。
- 现有 21 个点云工具与 `FPointCloud` 不动；点云↔深度图由转换工具衔接；`DepthToCloudTool` 保留并改造为优先接收 `RangeImage`（普通深度 `Image` 输入时按参数 scale 转 `FRangeImage`）。
- 3D 工具双输入过渡：工具主输入 `InputImage` 为 `RangeImage`；点云输入可通过 `PointCloudToRangeTool` 显式转换，或由工具声明额外 `PointCloud` 输入由基类一次性转 `FRangeImage`（实现阶段选定，优先显式转换，避免隐式尺度猜测）。

## 5. 文件格式（保存/回放）

深度图 = 深度数据文件 + 同名 sidecar JSON（`.json`）；彩色/灰度图为同前缀普通 2D 图。

1. **16 位深度（相机原生，推荐保存格式）**
   - `xxx_depth.png`（16bit 灰度 PNG，无损，值 = raw）或 `xxx_depth.tif`；
   - `xxx_depth.json`：
     ```json
     {
       "format": "vframe.range/1",
       "width": 1280, "height": 1024,
       "encoding": "uint16",
       "model": "pinhole",
       "zScale": 0.000152588, "zOffset": 0.0, "invalidRaw": 0,
       "fx": 1234.5, "fy": 1234.5, "cx": 640.0, "cy": 512.0,
       "coordinateSpace": "Sensor3D",
       "hasPose": false,
       "rotation": [1,0,0,0,1,0,0,0,1], "translation": [0,0,0],
       "frameId": 12, "timestamp": 1735600000.123, "encoder": 0
     }
     ```
     `model == "scaleOffset"` 时改为 `xScale/yScale/xOffset/yOffset/zScale/zOffset`。
     2. **32 位浮点深度**：`xxx_depth.tif`（32F，米，NaN 无效）或 `.pfm`；sidecar 保留坐标模型/尺度字段（`encoding: "float32"`，`zScale/zOffset/invalidRaw` 可省）。
2. **对齐彩色/灰度**：`xxx_color.png/jpg` 或 `xxx_gray.png`；同前缀同宽高视为对齐；`frameId` 不一致时需显式指定配对。
3. **回放读取**：深度源工具按前缀读深度图 + sidecar（+ 可选彩色图）→ 输出 `Range`(RangeImage) + 可选 `ColorImage`(Image)；`frameId` 自动递增。裸 16 位 PNG 无 sidecar 时，面板必须让用户填 `model + 尺度/内参 + invalidRaw`（给默认但不静默猜）。
4. 彩色/灰度图可直接沿用现有读图能力；depth PNG 必须按 `IMREAD_UNCHANGED` 读以保留 16 位。

> v1 不定义私有二进制容器；PNG/TIFF + JSON 通用可查看，后续需要时再打包单文件。

## 6. 工程持久化与记录

- 深度图不随 `.vfproj` 保存（与图像/点云一致）；工具参数（尺度/无效值/ROI/区域等）进 `SaveParamsToJson`。
- 显示偏好（深度伪彩色带、是否叠加彩色、3D 高度缩放等）进工程 `ui` 状态（阶段 4）。
- 记录（Record）键遵循 VP：输入记录键 `InputImage`，输出/结果键按工具语义；深度图内容以 `RangeImage` 进记录树，显示下拉与工具面板共用同一 `FRecordPtr`（阶段 2）。

## 7. 显示约定

- 2D：深度图灰/伪彩（有效值映射，NaN 透明/背景），可叠加对齐彩色与 ROI/图形；16 位原值显示时按 `zScale` 拉伸。
- 3D：VTK 按 `model`（ScaleOffset 或 Pinhole）由深度栅格生成高度面/有序点云；无效点剔除；可选彩色贴图；Z 方向可缩放；2D/3D 图形与点云一致。

## 8. 决定记录（原待确认项，已按调研结论确定）

1. **终端名**：主输入统一 `InputImage`（对齐 VisionPro 3D 工具属性 `InputImage`），类型 `RangeImage`；颜色输入用 `ColorImage`。不再用 `Range` 作为终端名，避免与工具参数/记录键不一致。
2. **内参**：v1 已纳入 `fx/fy/cx/cy`（针孔模型必需，Basler/RGB-D 相机标准做法）；**畸变系数不纳入 v1**，深度图要求相机/采集端已完成校正（如需标定子系统再接）。
3. **点云→深度图**：默认按目标模型投影；同像素竞争默认取最小 Z（相机视角下最近可见点），可配 farthest/mean。
4. **sidecar 命名**：`<prefix>_depth.json` 与 `<prefix>_depth.png/tif` 同前缀；彩色为 `<prefix>_color.png` / `<prefix>_gray.png`。

## 9. 仍需实现时确认的细节（不阻塞格式定稿）

- `FRangeImage` 头文件放 `FarmeToolBase` 后同步 `Include/include`；是否需要 `FRangeImage` 的 `FJson` 辅助序列化函数（用于记录/调试导出）。
- 多帧回放（深度序列）用现有 FrameDataQueue / 读图节点循环，还是单独的 range 序列读取节点。
- 15/16 位 PNG 的 `zScale` 精度用 double 存储于 sidecar 即可，无需字符串。
