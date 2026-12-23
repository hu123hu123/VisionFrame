# FrameCommTools —— 通信收发工具程序集（Qt Core，无任何 UI）
# 输出：App/Bin/plugins/FrameCommTools.dll
#
# 只依赖 FarmeToolBase / FrameToolRegistry / FrameLog / FrameComm，
# 不链接 Qt Widgets：--headless 下这两个工具照常跑（产线只跑流程不开界面）。

add_library(FrameCommTools SHARED
    PluginExport.cpp
    CommSendTool.cpp      CommSendTool.h
    CommReceiveTool.cpp   CommReceiveTool.h
)

target_include_directories(FrameCommTools PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/FarmeToolBase
    ${CMAKE_SOURCE_DIR}/FrameToolRegistry
    ${CMAKE_SOURCE_DIR}/FrameLog
    ${VF_INCLUDE_DIR}
)

target_link_libraries(FrameCommTools PUBLIC
    FarmeToolBase
    FrameToolRegistry
    FrameLog
    FrameComm
    Qt5::Core
)

set_target_properties(FrameCommTools PROPERTIES OUTPUT_NAME "FrameCommTools")

# 插件目录（与其它工具程序集同目录）
set_target_properties(FrameCommTools PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${VF_BIN_DIR}/plugins"
    LIBRARY_OUTPUT_DIRECTORY "${VF_BIN_DIR}/plugins"
)
foreach(_cfg DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(FrameCommTools PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${_cfg} "${VF_BIN_DIR}/plugins"
        LIBRARY_OUTPUT_DIRECTORY_${_cfg} "${VF_BIN_DIR}/plugins"
    )
endforeach()

# 工具头同步到 Include/include：第三方写插件/界面时可直接引用
foreach(_hdr CommSendTool.h CommReceiveTool.h)
    add_custom_command(TARGET FrameCommTools POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/${_hdr}"
            "${VF_INCLUDE_DIR}/${_hdr}"
        COMMENT "Copy ${_hdr} -> Include/include"
    )
endforeach()
