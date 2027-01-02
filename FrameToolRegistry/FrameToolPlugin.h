#pragma once
#include "ToolFactory.h"

// 界面程序集编译时定义 VF_UI_EDITOR_PLUGIN：工具程序集不引入 ToolEditorFactory（避免牵入 Qt）
#ifdef VF_UI_EDITOR_PLUGIN
#include "ToolEditorFactory.h"
#endif

// =============================================================================
// 插件 C ABI 契约（工具程序集 / 界面程序集两类）
//
// 工具程序集（FrameImageTools 等）导出：
//   extern "C" int  vfPluginApiVersion();            -> VF_PLUGIN_API_VERSION
//   extern "C" void vfRegisterTools(ToolFactory*);   -> 注册本程序集全部工具
//   由 VF_PLUGIN_EXPORT_MAIN() 生成
//
// 界面程序集（FrameImageToolsUI 等）导出：
//   extern "C" int  vfPluginApiVersion();
//   extern "C" void vfRegisterEditors(ToolEditorFactory*); -> 注册 typeId -> 参数编辑器
//   由 VF_UI_PLUGIN_EXPORT_MAIN() 生成
//
// 宿主按符号探测插件类型，版本号不匹配则拒绝注册。
// 不需要界面的场景（--headless / 边缘部署）只加载工具程序集，无需带 Qt Widgets。
// =============================================================================

// v3：UI 与工具拆分为独立程序集——FrameToolBase 去掉 createEditor() 虚接口，
//     界面改为 ToolEditorFactory 按 typeId 注册（旧插件必须重编译）。
// v4：IFrameToolEditor 增加 setHost()，界面可经 IToolEditorHost 取上游实时数据、
//     用当前参数执行一次（VisionMaster 式「运行」按钮）。v3 编辑器仍能加载。
// v6：PinType 新增 PointCloud（追加在末尾，旧类型取值不变）；工具头新增 PointCloud.h。
//     旧插件按 v5 编译，终端类型表缺 PointCloud，升级后需重编译。
// v7：工具图形契约（get2D/3DGraphicBase）与去 Qt 化：ToolFactory 改用 std::string；
//     图形数据程序集 Frame2DGraphic / Frame3DGraphic（插件 DLL 需重编译）。
// v8：PinType 新增 Plane（追加在末尾，载荷 FPlane3DPtr，见 Plane3D.h）；旧插件需重编译。
// v9：PinType 新增 RangeImage（追加在末尾，载荷 FRangeImagePtr，见 RangeImage.h，对应
//     VisionPro CogImage16Range）；FrameToolBase 新增 outputByReference()（记录契约：
//     透传/统计类输出复用输入记录）；终端模型 v2（FTerminal 补 id/label/description/owner，
//     PortConfig 改 hiddenIds/shownIds/extraTerminals/labels，终端变更走 TerminalOps +
//     terminalsChanged）。
//     旧插件按 v8 编译缺 RangeImage 类型，升级后需重编译。
// v10：5 主工具主输入改为 InputImage(RangeImage)，并在 InputImage 与 ColorImage 之间新增
//     InputCloud(PointCloud，可选、默认可见) 直连点云入口——两路互斥取值，同时连接即报错；
//     ColorImage(Image) 可选、默认隐藏。终端/记录键改名（Profile→OutputProfile、
//     NumUsedPixels→UsedPixels），新增记录键 Result(String,JSON)/TrainImage/TrainRegion；
//     新增 PointCloudToRangeTool、DepthImageSourceTool 两个工具。
//     宿主按 vfPluginApiVersion() 严格比对版本号，版本不符直接拒载，全量插件必须重编译。
#define VF_PLUGIN_API_VERSION 10

// 插件侧导出函数指针类型（宿主经 GetProcAddress 获取）
using VfPluginApiVersionFn = int (*)();
using VfRegisterToolsFn    = void (*)(ToolFactory*);
#ifdef VF_UI_EDITOR_PLUGIN
using VfRegisterEditorsFn  = void (*)(ToolEditorFactory*);
#endif

// 插件侧导出宏：用于标记契约函数（跨平台）
#if defined(_WIN32)
  #define VF_PLUGIN_EXPORT extern "C" __declspec(dllexport)
#else
  #define VF_PLUGIN_EXPORT extern "C" __attribute__((visibility("default")))
#endif

// =============================================================================
// 插件内自注册表（类型反射式注册）
// 每个程序集各持一份（header-inline 函数的函数局部静态，按 DLL 隔离）：
// 工具/编辑器在自身 .cpp 末尾登记，导出函数统一提交给宿主。
// 新增工具或界面 = 新建类 + 一行注册，不再集中修改导出文件。
// =============================================================================
namespace vfplugin
{
inline std::vector<ToolEntry>& toolEntries()
{
    static std::vector<ToolEntry> entries;
    return entries;
}

template <typename T>
inline bool addTool(const char* typeId, const char* displayName, const char* category,
                    const char* icon = nullptr, bool allowCustomPorts = false)
{
    toolEntries().push_back(makeToolEntry<T>(typeId, displayName, category, icon, allowCustomPorts));
    return true;
}

#ifdef VF_UI_EDITOR_PLUGIN
struct ToolEditorEntry
{
    std::string typeId;
    std::function<IFrameToolEditor*(FrameToolBase*)> create;
};

inline std::vector<ToolEditorEntry>& editorEntries()
{
    static std::vector<ToolEditorEntry> entries;
    return entries;
}

// 界面自注册：ToolT 为具体工具类，WidgetT 为实现 IFrameToolEditor 的控件类
// （控件构造入参为 ToolT*）。static_cast 收敛在这一个模板里，调用方零类型转换。
template <typename ToolT, typename WidgetT>
inline bool addToolEditor(const char* typeId)
{
    ToolEditorEntry e;
    e.typeId = typeId ? typeId : "";
    e.create = [](FrameToolBase* t) -> IFrameToolEditor* {
        return new WidgetT(static_cast<ToolT*>(t));
    };
    editorEntries().push_back(e);
    return true;
}
#endif // VF_UI_EDITOR_PLUGIN
} // namespace vfplugin

// 注册一个工具类型：工具类名、稳定 typeId（工程文件反序列化依赖，发布后不可改）、
// 显示名、分类、图标名。只能出现在工具程序集的 .cpp 内，同一工具类只注册一次。
// icon 为图标名（宿主内置资源 :/vf/icons/<name>.svg），也可传文件路径；传 nullptr 表示无图标。
#define VF_REGISTER_TOOL_ICON(ToolClass, typeId, displayName, category, icon) \
    static const bool vf_reg_##ToolClass =                                   \
        ::vfplugin::addTool<ToolClass>(typeId, displayName, category, icon)

// 数据处理类工具：允许用户在终端页自由追加基础数据类型终端（Double/Int/Bool/String）
#define VF_REGISTER_TOOL_CUSTOM_PORTS(ToolClass, typeId, displayName, category, icon) \
    static const bool vf_reg_##ToolClass =                                          \
        ::vfplugin::addTool<ToolClass>(typeId, displayName, category, icon, true)

// 无图标版本（等价于 VF_REGISTER_TOOL_ICON 传 nullptr）
#define VF_REGISTER_TOOL(ToolClass, typeId, displayName, category) \
    VF_REGISTER_TOOL_ICON(ToolClass, typeId, displayName, category, nullptr)

// 为一个工具注册参数界面：typeId 必须与 VF_REGISTER_TOOL 中的一致。
// 只能出现在界面程序集的 .cpp 内。
#ifdef VF_UI_EDITOR_PLUGIN
#define VF_REGISTER_TOOL_EDITOR(typeId, ToolClass, WidgetClass) \
    static const bool vf_reg_editor_##ToolClass =               \
        ::vfplugin::addToolEditor<ToolClass, WidgetClass>(typeId)
#endif

// 生成工具程序集的两个导出函数。每个 DLL 有且仅有一处（PluginExport.cpp）。
#define VF_PLUGIN_EXPORT_MAIN()                                    \
    VF_PLUGIN_EXPORT int vfPluginApiVersion()                      \
    {                                                              \
        return VF_PLUGIN_API_VERSION;                              \
    }                                                              \
    VF_PLUGIN_EXPORT void vfRegisterTools(ToolFactory* factory)    \
    {                                                              \
        if (!factory)                                              \
            return;                                                \
        for (const ToolEntry& e : ::vfplugin::toolEntries())       \
            factory->registerTool(e);                              \
    }

// 生成界面程序集的两个导出函数。每个界面 DLL 有且仅有一处（EditorExport.cpp）。
#ifdef VF_UI_EDITOR_PLUGIN
#define VF_UI_PLUGIN_EXPORT_MAIN()                                        \
    VF_PLUGIN_EXPORT int vfPluginApiVersion()                             \
    {                                                                     \
        return VF_PLUGIN_API_VERSION;                                     \
    }                                                                     \
    VF_PLUGIN_EXPORT void vfRegisterEditors(ToolEditorFactory* factory)    \
    {                                                                     \
        if (!factory)                                                     \
            return;                                                       \
        for (const ::vfplugin::ToolEditorEntry& e : ::vfplugin::editorEntries()) \
            factory->registerEditor(QString::fromUtf8(e.typeId.c_str()), e.create); \
    }
#endif
