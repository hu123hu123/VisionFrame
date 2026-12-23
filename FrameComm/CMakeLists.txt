# FrameComm —— 全局通信设置与收发通道（Qt Core + QTCommunication，无 UI）
# 输出：App/FrameComm.dll（与 exe 同级：宿主隐式链接，插件经应用目录同样命中）
#
# 为什么单独一个程序集：
#   通道表必须是**进程内唯一**的一份——宿主弹窗改配置、工具收发读配置，
#   两边链接同一个 FrameComm.dll 才共享同一个单例。放到 exe 里插件就够不着了。

add_library(FrameComm SHARED
    FrameCommExport.h
    CommManager.h
    CommManager.cpp
)

target_compile_definitions(FrameComm PRIVATE FRAMECOMM_EXPORTS)

target_include_directories(FrameComm PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(FrameComm
    PUBLIC  Qt5::Core
    PRIVATE FrameLog comm::Core
)

set_target_properties(FrameComm PROPERTIES OUTPUT_NAME "FrameComm")

# 输出到 App/（exe 目录）
set_target_properties(FrameComm PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${VF_APP_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${VF_BIN_DIR}"
)
foreach(_cfg DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(FrameComm PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${_cfg} "${VF_APP_DIR}"
        LIBRARY_OUTPUT_DIRECTORY_${_cfg} "${VF_BIN_DIR}"
    )
endforeach()
