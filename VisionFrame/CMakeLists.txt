# VisionFrame 主程序（Qt Widgets Application，依赖 3 个内部库 + OpenCV）
# 输出：App/VisionFrame.exe

# 通信设置弹窗：只有找到 QTCommunication 时才编（见顶层 CMakeLists 的 VF_COMM_ENABLED）
set(VF_COMM_SOURCES "")
if(VF_COMM_ENABLED)
    list(APPEND VF_COMM_SOURCES
        Comm/CommDialog.cpp
        Comm/CommDialog.h
        Comm/CommDialog.ui
    )
endif()

add_executable(VisionFrame WIN32
    main.cpp
    VisonFrame.cpp
    VisonFrame.h
    VisonFrame.ui
    VisonFrame.qrc
    ${VF_COMM_SOURCES}
    TaskItem.cpp        TaskItem.h
    GlobalConfig.cpp    GlobalConfig.h
    ProjectConfig.cpp   ProjectConfig.h
    TaskController.cpp TaskController.h
    Graph/TaskGraph.cpp Graph/TaskGraph.h
    Graph/PortConfig.cpp Graph/PortConfig.h
    Graph/ToolBlock.cpp Graph/ToolBlock.h
    Graph/NodeTerminals.cpp Graph/NodeTerminals.h
    ToolBlockEditor.cpp ToolBlockEditor.h ToolBlockEditor.ui
    BlockTerminalPanel.cpp BlockTerminalPanel.h BlockTerminalPanel.ui
    # 终端树：与界面程序集共源码（不链接其 DLL），两边行为一致
    ${CMAKE_SOURCE_DIR}/FrameImageToolsUI/TerminalPicker.cpp
    ${CMAKE_SOURCE_DIR}/FrameImageToolsUI/TerminalPicker.h
    ${CMAKE_SOURCE_DIR}/FrameImageToolsUI/TerminalPicker.ui
    NodeEditor/NodeEditorScene.cpp NodeEditor/NodeEditorScene.h
    NodeEditor/NodeEditorView.cpp NodeEditor/NodeEditorView.h
    NodeEditor/NodeGraphicsItem.cpp NodeEditor/NodeGraphicsItem.h
    NodeEditor/PinItem.cpp NodeEditor/PinItem.h
    NodeEditor/WireItem.cpp NodeEditor/WireItem.h
    NodeEditor/ToolPaletteWidget.cpp NodeEditor/ToolPaletteWidget.h
    NodeEditor/ToolPluginManager.cpp NodeEditor/ToolPluginManager.h
    NodeEditor/EditorToolHost.cpp NodeEditor/EditorToolHost.h
    NodeEditor/ToolIcons.cpp NodeEditor/ToolIcons.h
    icons.qrc                             # 工具图标（:/vf/icons/*.svg）
    Display/ImageDisplayWidget.cpp Display/ImageDisplayWidget.h
    Display/MultiDisplayWidget.cpp Display/MultiDisplayWidget.h
    Display/UiPrefs.cpp Display/UiPrefs.h
    Display/MultiDisplayWidget.ui
    Display/DisplayCard.ui
    Display/ImageDisplayWidget.ui
    Log/QtLogBridge.cpp Log/QtLogBridge.h
    Log/LogTableModel.cpp Log/LogTableModel.h
    Log/LogPanelWidget.cpp Log/LogPanelWidget.h
    Log/LogPanelWidget.ui
    TaskStatusPanel.cpp TaskStatusPanel.h
    TaskStatusPanel.ui
)

if(WIN32)
    target_compile_definitions(VisionFrame PRIVATE
    VF_UI_EDITOR_PLUGIN
        _WINDOWS
        WIN32_LEAN_AND_MEAN
    )
    # Windows 可执行文件图标（exe 内嵌资源，资源管理器/任务栏显示）
    target_sources(VisionFrame PRIVATE app.rc)
endif()
target_include_directories(VisionFrame PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}           # 使 Graph/、NodeEditor/、Display/ 相对包含可解析
    ${CMAKE_SOURCE_DIR}/FrameQueueTool    # 引用静态库内部头（FrameEnQueueTool.h 等）
    ${CMAKE_SOURCE_DIR}/FrameImageView    # 引用 ImageViewWidget.h 等对外头
    ${CMAKE_SOURCE_DIR}/FrameToolRegistry # 引用 ToolFactory.h / FrameToolPlugin.h（工具注册表）
    ${CMAKE_SOURCE_DIR}/FrameImageToolsUI  # 引用 TerminalPicker.h（终端树，源码复用）
    ${VF_INCLUDE_DIR}                     # 引用 Include/include 中的对外头
    ${OpenCV_INCLUDE_DIRS}
)

# 让 TaskItem.h 的 #pragma comment(lib,"FrameToolBase.lib") 能在 Include/lib 找到导入库
target_link_directories(VisionFrame PRIVATE ${VF_LIB_DIR})

target_link_libraries(VisionFrame PRIVATE
    FarmeToolBase
    FrameCameraBase
    FrameImageView
    FrameQueueTool
    FrameToolRegistry
    FrameLog
    Qt5::Core Qt5::Gui Qt5::Widgets Qt5::Svg   # Svg: 工具箱/对话框图标（QSvgRenderer 自绘）
    ${OpenCV_LIBS}
)

if(VF_COMM_ENABLED)
    # 通信设置弹窗：通道表走 FrameComm（与插件共享同一单例），参数页走 QTCommunicationCtrl
    target_compile_definitions(VisionFrame PRIVATE VF_HAS_COMM)
    target_link_libraries(VisionFrame PRIVATE FrameComm comm::Core comm::Ctrl)
endif()

set_target_properties(VisionFrame PROPERTIES
    OUTPUT_NAME       "VisionFrame"
    WIN32_EXECUTABLE  TRUE
    RUNTIME_OUTPUT_DIRECTORY "${VF_APP_DIR}"
)
if(MSVC)
    set_target_properties(VisionFrame PROPERTIES
        LINK_FLAGS        "/SUBSYSTEM:WINDOWS /MANIFESTUAC:NO"
    )
endif()

# 业务 DLL 延迟加载：不在启动时解析导入表，而在首次调用时加载
# 这样 main() 中的 SetDllDirectoryW("...\Bin") 先执行，延迟加载的业务 DLL
# 就能从 App/Bin/ 找到，不需要拷贝到 exe 同级目录
# 业务 DLL 延迟加载。注意：FrameImageView.dll 含 Q_OBJECT 的 widget，其 staticMetaObject
# 是数据符号，MSVC 无法对数据符号做延迟加载（LNK1194），故 FrameImageView 改为普通链接
# 并随 exe 一起放在 App/ 下（见下方 POST_BUILD 拷贝）。
if(MSVC)
    target_link_options(VisionFrame PRIVATE
        /DELAYLOAD:FrameToolBase.dll
        /DELAYLOAD:FrameCameraBase.dll
    )
    target_link_libraries(VisionFrame PRIVATE delayimp.lib)
endif()
# 多配置生成器下每配置也覆盖到 App/
foreach(cfg DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    string(CONCAT _cfg_prop "RUNTIME_OUTPUT_DIRECTORY_${cfg}")
    set_target_properties(VisionFrame PROPERTIES ${_cfg_prop} "${VF_APP_DIR}")
endforeach()

# =============================================================================
# 构建后拷贝第三方运行期 DLL 到 exe 同级目录（App/）—— 仅 Windows
# Linux 下 Qt/OpenCV 用系统安装，内部共享库由 RPATH($ORIGIN) 定位，无需拷贝
#   - Qt5Cored / Qt5Core, Qt5Guid / Qt5Gui, Qt5Widgetsd / Qt5Widgets
#   - qwindowsd.dll / qwindows.dll (platforms 插件)
#   - opencv_world4120d.dll / opencv_world4120.dll
# 业务 DLL（FrameToolBase.dll 等）通过 /DELAYLOAD 延迟加载，留在 App/Bin/ 即可。
# 第三方 DLL 是隐式链接，必须在 exe 同级目录，Windows 加载器在 main() 之前解析。
# =============================================================================
if(WIN32)
set(QT_BIN      "D:/Qt/Qt5.14.2/5.14.2/msvc2017_64/bin"                 CACHE PATH "Qt bin 目录")
set(QT_PLUGINS  "D:/Qt/Qt5.14.2/5.14.2/msvc2017_64/plugins/platforms"   CACHE PATH "Qt platforms 插件目录")
set(OPENCV_BIN  "${CMAKE_SOURCE_DIR}/Include/opencv4120/x64/bin"        CACHE PATH "OpenCV bin 目录")

# 按配置选择 DLL 名后缀（Debug -> d，Release -> 空）
set(_dll_qt_core       "$<IF:$<CONFIG:Debug>,Qt5Cored.dll,Qt5Core.dll>")
set(_dll_qt_gui        "$<IF:$<CONFIG:Debug>,Qt5Guid.dll,Qt5Gui.dll>")
set(_dll_qt_widgets    "$<IF:$<CONFIG:Debug>,Qt5Widgetsd.dll,Qt5Widgets.dll>")
set(_dll_qt_svg        "$<IF:$<CONFIG:Debug>,Qt5Svgd.dll,Qt5Svg.dll>")   # 工具图标渲染（QSvgRenderer）
set(_dll_qt_platform   "$<IF:$<CONFIG:Debug>,qwindowsd.dll,qwindows.dll>")
set(_dll_opencv        "$<IF:$<CONFIG:Debug>,opencv_world4120d.dll,opencv_world4120.dll>")

add_custom_command(TARGET VisionFrame POST_BUILD
    # Qt / OpenCV 运行期 DLL 拷贝到 exe 同级目录
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${QT_BIN}/${_dll_qt_core}"      "$<TARGET_FILE_DIR:VisionFrame>/${_dll_qt_core}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${QT_BIN}/${_dll_qt_gui}"       "$<TARGET_FILE_DIR:VisionFrame>/${_dll_qt_gui}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${QT_BIN}/${_dll_qt_widgets}"   "$<TARGET_FILE_DIR:VisionFrame>/${_dll_qt_widgets}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${QT_BIN}/${_dll_qt_svg}"       "$<TARGET_FILE_DIR:VisionFrame>/${_dll_qt_svg}"
    # Qt 平台插件放到 exe 同级的 platforms/
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:VisionFrame>/platforms"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${QT_PLUGINS}/${_dll_qt_platform}" "$<TARGET_FILE_DIR:VisionFrame>/platforms/${_dll_qt_platform}"
    # OpenCV
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${OPENCV_BIN}/${_dll_opencv}"     "$<TARGET_FILE_DIR:VisionFrame>/${_dll_opencv}"
    # FrameImageView.dll（含 Q_OBJECT，无法延迟加载，需随 exe 放置）
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:FrameImageView>"   "$<TARGET_FILE_DIR:VisionFrame>/FrameImageView.dll"
    # Frame2DGraphic.dll / Frame3DGraphic.dll（FrameImageView 隐式依赖，加载器在 main() 之前解析，需随 exe 放置）
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Frame2DGraphic>"  "$<TARGET_FILE_DIR:VisionFrame>/Frame2DGraphic.dll"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Frame3DGraphic>"  "$<TARGET_FILE_DIR:VisionFrame>/Frame3DGraphic.dll"
    # FrameLog.dll（进程级日志单例，exe 隐式链接，需随 exe 放置以便 main() 之前由加载器解析）
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:FrameLog>"         "$<TARGET_FILE_DIR:VisionFrame>/FrameLog.dll"
    # FrameToolRegistry.dll（工具注册表，exe 隐式链接，需随 exe 放置；工具插件亦依赖它）
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:FrameToolRegistry>" "$<TARGET_FILE_DIR:VisionFrame>/FrameToolRegistry.dll"
    COMMENT "Copy third-party runtime DLLs to exe directory"
)
endif() # WIN32

# 通信库运行期 DLL：exe 隐式链接 QTCommunicationCtrl，加载器在 main() 之前解析，
# 必须与 exe 同级；FrameComm.dll 已在 FrameComm/CMakeLists 直接输出到 App/。
if(VF_COMM_ENABLED AND WIN32)
    add_custom_command(TARGET VisionFrame POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${VF_COMM_ROOT}/bin/QTCommunication.dll"
                "$<TARGET_FILE_DIR:VisionFrame>/QTCommunication.dll"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${VF_COMM_ROOT}/bin/QTCommunicationCtrl.dll"
                "$<TARGET_FILE_DIR:VisionFrame>/QTCommunicationCtrl.dll"
        COMMENT "Copy QTCommunication runtime DLLs to exe directory"
    )
endif()

# PCL 运行期 DLL：FramePointTools 隐式链接，插件加载时按 exe 同级目录搜索，
# 拷贝到 App/（不需要 VTK，见顶层 CMake 的说明）。
if(VF_PCL_ENABLED AND WIN32)
    set(_vf_pcl_dlls pcl_common pcl_filters pcl_kdtree pcl_search pcl_octree pcl_sample_consensus pcl_features pcl_ml pcl_segmentation pcl_registration)
    set(_vf_pcl_copy_cmds "")
    foreach(_n ${_vf_pcl_dlls})
        list(APPEND _vf_pcl_copy_cmds
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${VF_PCL_ROOT}/bin/$<IF:$<CONFIG:Debug>,${_n}d.dll,${_n}.dll>"
                "$<TARGET_FILE_DIR:VisionFrame>/$<IF:$<CONFIG:Debug>,${_n}d.dll,${_n}.dll>")
    endforeach()
    add_custom_command(TARGET VisionFrame POST_BUILD
        ${_vf_pcl_copy_cmds}
        COMMENT "Copy PCL runtime DLLs to exe directory"
    )
endif()

# 独立 VTK 运行期 DLL：FrameImageView 链接 VTK（OpenGL/Qt 后端），加载器在 main() 前解析，
# 需拷贝到 exe 同级目录（App/）。算法插件不链接 VTK。
if(VF_VTK_ENABLED AND WIN32)
    file(GLOB _vf_vtk_runtime_dlls "${VF_VTK_ROOT}/bin/*.dll")
    set(_vf_vtk_copy_cmds "")
    foreach(_dll ${_vf_vtk_runtime_dlls})
        get_filename_component(_dll_name "${_dll}" NAME)
        list(APPEND _vf_vtk_copy_cmds
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${_dll}" "$<TARGET_FILE_DIR:VisionFrame>/${_dll_name}")
    endforeach()
    if(_vf_vtk_copy_cmds)
        add_custom_command(TARGET VisionFrame POST_BUILD
            ${_vf_vtk_copy_cmds}
            COMMENT "Copy VTK runtime DLLs to exe directory"
        )
    endif()
endif()

# 示例工程直接维护在 App/Examples（不在源码树里另存一份），所以这里不做同步。
# 注意：cmake 的 clean 不会删 App/Examples，但如果手工删了 App/ 需要从版本库恢复。

# ---------------------------------------------------------------------------
# C# 脚本宿主：构建后自动 dotnet publish 到 <exe>/Bin/ScriptHost
#
# 没装 .NET SDK 的机器会自动跳过（只有「C# 脚本」工具不可用，其它工具不受影响）。
# 不想每次构建都跑可以 -DVF_PUBLISH_SCRIPT_HOST=OFF
# ---------------------------------------------------------------------------
option(VF_PUBLISH_SCRIPT_HOST "构建后发布 C# 脚本宿主" ON)
if(VF_PUBLISH_SCRIPT_HOST)
    find_program(VF_DOTNET_EXE dotnet)
    if(VF_DOTNET_EXE)
        add_custom_command(TARGET VisionFrame POST_BUILD
            COMMAND ${VF_DOTNET_EXE} publish "${CMAKE_SOURCE_DIR}/ScriptHost"
                    -c Release -o "$<TARGET_FILE_DIR:VisionFrame>/Bin/ScriptHost" --nologo -v q
            COMMENT "发布 C# 脚本宿主到 Bin/ScriptHost"
            VERBATIM)
    else()
        message(STATUS "未找到 dotnet，跳过 C# 脚本宿主发布（「C# 脚本」工具将不可用）")
    endif()
endif()

# ---------------------------------------------------------------------------
# Release 不保留调试符号（Debug 保留，便于断点）
#
# 各模块的 POST_BUILD 都会把 dll 旁边的 .pdb 一起复制到运行目录，逐个改太散；
# 这里在最后统一收尾：由脚本按配置决定删还是留。放在所有复制命令之后。
# ---------------------------------------------------------------------------
add_custom_command(TARGET VisionFrame POST_BUILD
    COMMAND ${CMAKE_COMMAND}
            -DDIR=$<TARGET_FILE_DIR:VisionFrame>
            -DCONFIG=$<CONFIG>
            -P "${CMAKE_SOURCE_DIR}/cmake/strip_pdb.cmake"
    COMMENT "处理调试符号（Release 不保留 .pdb）"
    VERBATIM)
