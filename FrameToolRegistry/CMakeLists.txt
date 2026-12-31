# FrameToolRegistry 注册表动态库（工具/界面插件契约的共享锚点）
# 输出：App/Bin/FrameToolRegistry.dll；VisionFrame POST_BUILD 拷贝到 exe 同级目录
# （宿主隐式链接，启动期由加载器在 exe 目录解析；插件经应用目录搜索同样命中）

add_library(FrameToolRegistry SHARED
    FrameToolRegistryExport.h
    FrameToolPlugin.h
    ToolFactory.cpp  ToolFactory.h
    AppPath.cpp  AppPath.h
    ToolEditorFactory.cpp  ToolEditorFactory.h
    ToolEditorHost.cpp  ToolEditorHost.h
    # 终端操作单一入口（终端模型 v2）：校验 + 委托宿主 store，仅用 std
    TerminalOps.cpp  TerminalOps.h
    # Record 体系数据层（批次 C）：记录快照 + 监听回调，仅用 std（零 Qt 信号）
    RecordStore.cpp  RecordStore.h
)

target_compile_definitions(FrameToolRegistry PRIVATE FRAMETOOLREGISTRY_EXPORTS)

# 仅依赖 Qt Core（QString/QVector/QMap）；FrameToolBase/QWidget 仅前向声明，不参与链接
target_link_libraries(FrameToolRegistry PRIVATE Qt5::Core)

# 仅依赖 Qt Core（QString/QVector/QMap）；FrameToolBase/QWidget 仅前向声明，不参与链接
# ToolEditorHost.h 需要 NodeData（std::any）/ ToolResult 的完整定义，故把头文件目录加进来（不链接）
target_include_directories(FrameToolRegistry PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/FarmeToolBase
)

set_target_properties(FrameToolRegistry PROPERTIES
    OUTPUT_NAME "FrameToolRegistry"
)
