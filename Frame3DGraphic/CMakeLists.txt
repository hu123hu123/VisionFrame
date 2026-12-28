# Frame3DGraphic 3D 图形数据程序集（零 Qt 依赖）
# 输出：App/Bin/Frame3DGraphic.dll、Include/lib/Frame3DGraphic.lib、公共头到 Include/include
# 工具程序集（FramePointTools）与界面程序集（FrameImageView / FramePointToolsUI）共用。

add_library(Frame3DGraphic SHARED
    Frame3DGraphicExport.h
    Frame3DGraphic.h
    Frame3DGraphic.cpp
)

target_compile_definitions(Frame3DGraphic PRIVATE FRAME3DGRAPHIC_EXPORTS)
if(WIN32)
    target_compile_definitions(Frame3DGraphic PRIVATE _WINDOWS _USRDLL WIN32_LEAN_AND_MEAN)
endif()

target_include_directories(Frame3DGraphic PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/FarmeToolBase
    ${VF_INCLUDE_DIR}
)

set_target_properties(Frame3DGraphic PROPERTIES
    OUTPUT_NAME           "Frame3DGraphic"
    WINDOWS_EXPORT_ALL_SYMBOLS OFF
)
if(MSVC)
    set_target_properties(Frame3DGraphic PROPERTIES LINK_FLAGS "/SUBSYSTEM:WINDOWS /MANIFESTUAC:NO")
endif()

foreach(_h Frame3DGraphicExport.h Frame3DGraphic.h)
    add_custom_command(TARGET Frame3DGraphic POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/${_h}"
            "${VF_INCLUDE_DIR}/${_h}"
        COMMENT "Copy ${_h} -> Include/include"
    )
endforeach()
