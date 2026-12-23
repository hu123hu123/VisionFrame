#pragma once

// 宿主侧插件加载器（跨平台）：
// 扫描 <exe>/Bin/plugins/（Windows: *.dll / Linux: *.so / macOS: *.dylib），逐个加载并校验插件契约
// （FrameToolPlugin.h），按导出符号区分两类程序集：
//   - vfRegisterTools   -> 工具程序集，注册进 ToolFactory（算法，无界面）
//   - vfRegisterEditors -> 界面程序集，按 typeId 注册参数编辑器进 ToolEditorFactory（Qt Widgets）
// 单个程序集失败仅记日志，不影响其它程序集。
namespace ToolPluginManager
{
    // 加载插件。loadUi=false 时跳过界面程序集（--headless / 边缘部署：无需 Qt Widgets 与界面 DLL）。
    // 返回成功注册的插件数量（工具 + 界面）。需在应用对象构造后调用。
    int loadAll(bool loadUi = true);
}
