# FramePointToolsUI —— 3D 点云工具的参数面板（Qt Widgets）
# 输出：App/Bin/plugins/FramePointToolsUI.dll
#
# 与工具程序集分离：本程序集只 include 工具头（不链接 FramePointTools.dll），
# 也不需要 PCL 头文件/库（只经公开的 FPointCloud 访问点云数量等）。

add_library(FramePointToolsUI SHARED
    EditorExport.cpp
    PointCloudToolWidget.cpp  PointCloudToolWidget.h  PointCloudToolWidget.ui
    # 终端树对话框：与 2D 面板/主程序共用同一份源码与 .ui（不跨插件 DLL 链接）
    ${CMAKE_SOURCE_DIR}/FrameImageToolsUI/TerminalPicker.cpp
    ${CMAKE_SOURCE_DIR}/FrameImageToolsUI/TerminalPicker.h
    ${CMAKE_SOURCE_DIR}/FrameImageToolsUI/TerminalPicker.ui
)

target_include_directories(FramePointToolsUI PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/FramePointTools      # 工具头（仅头文件，不链接工具 DLL）
    ${CMAKE_SOURCE_DIR}/FarmeToolBase
    ${CMAKE_SOURCE_DIR}/FrameToolRegistry
    ${CMAKE_SOURCE_DIR}/FrameLog
    ${CMAKE_SOURCE_DIR}/FrameImageView       # PointCloudView.h / ImageViewWidget.h
    ${CMAKE_SOURCE_DIR}/FrameImageToolsUI   # VisionProSkin.h（与 2D 面板共用一份 header-only 皮肤）
    ${VF_INCLUDE_DIR}
    ${OpenCV_INCLUDE_DIRS}
)

target_compile_definitions(FramePointToolsUI PRIVATE VF_UI_EDITOR_PLUGIN)

target_link_libraries(FramePointToolsUI PUBLIC
    FrameToolRegistry
    FarmeToolBase
    FrameLog
    FrameImageView           # PointCloudView / ImageViewWidget / CloudGraphics（3D 显示窗口）
    Qt5::Core Qt5::Gui Qt5::Widgets
    ${OpenCV_LIBS}
)

set_target_properties(FramePointToolsUI PROPERTIES OUTPUT_NAME "FramePointToolsUI"
    # TerminalPicker.ui 在 FrameImageToolsUI 目录，跨目录源码复用时需显式指定 uic 查找路径
    AUTOUIC_SEARCH_PATHS "${CMAKE_SOURCE_DIR}/FrameImageToolsUI"
)

set_target_properties(FramePointToolsUI PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${VF_BIN_DIR}/plugins"
    LIBRARY_OUTPUT_DIRECTORY "${VF_BIN_DIR}/plugins"
)
foreach(_cfg DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(FramePointToolsUI PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${_cfg} "${VF_BIN_DIR}/plugins"
        LIBRARY_OUTPUT_DIRECTORY_${_cfg} "${VF_BIN_DIR}/plugins"
    )
endforeach()
