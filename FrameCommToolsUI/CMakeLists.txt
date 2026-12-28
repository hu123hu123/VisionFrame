# FrameCommToolsUI —— 通信收发工具的参数面板（Qt Widgets）
# 输出：App/Bin/plugins/FrameCommToolsUI.dll
#
# 与工具程序集分离：本程序集只 include 工具头（不链接 FrameCommTools.dll），
# 插件契约见 doc/plugin-contract.md；--headless 下不加载本程序集。

add_library(FrameCommToolsUI SHARED
    EditorExport.cpp
    CommSendToolWidget.cpp      CommSendToolWidget.h      CommSendToolWidget.ui
    CommSendToolEditor.cpp
    CommReceiveToolWidget.cpp   CommReceiveToolWidget.h   CommReceiveToolWidget.ui
    CommReceiveToolEditor.cpp
)

target_include_directories(FrameCommToolsUI PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/FrameCommTools      # 工具头（仅头文件，不链接工具 DLL）
    ${CMAKE_SOURCE_DIR}/FarmeToolBase
    ${CMAKE_SOURCE_DIR}/FrameToolRegistry
    ${CMAKE_SOURCE_DIR}/FrameLog
    ${VF_INCLUDE_DIR}
)

target_compile_definitions(FrameCommToolsUI PRIVATE VF_UI_EDITOR_PLUGIN)

target_link_libraries(FrameCommToolsUI PUBLIC
    FrameToolRegistry
    FarmeToolBase
    FrameLog
    FrameComm                 # 通道列表 / 直接收发（测试按钮）
    Qt5::Core Qt5::Gui Qt5::Widgets
)

set_target_properties(FrameCommToolsUI PROPERTIES OUTPUT_NAME "FrameCommToolsUI")

set_target_properties(FrameCommToolsUI PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${VF_BIN_DIR}/plugins"
    LIBRARY_OUTPUT_DIRECTORY "${VF_BIN_DIR}/plugins"
)
foreach(_cfg DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(FrameCommToolsUI PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${_cfg} "${VF_BIN_DIR}/plugins"
        LIBRARY_OUTPUT_DIRECTORY_${_cfg} "${VF_BIN_DIR}/plugins"
    )
endforeach()
