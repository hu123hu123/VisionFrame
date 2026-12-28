# Frame2DGraphic 2D 图形数据程序集（零 Qt 依赖）
# 输出：App/Bin/Frame2DGraphic.dll、Include/lib/Frame2DGraphic.lib、公共头到 Include/include
# 工具程序集（FrameImageTools）与界面程序集（FrameImageView / FrameImageToolsUI）共用。

add_library(Frame2DGraphic SHARED
    Frame2DGraphicExport.h
    Frame2DGraphic.h
    Frame2DGraphic.cpp
)

target_compile_definitions(Frame2DGraphic PRIVATE FRAME2DGRAPHIC_EXPORTS)
if(WIN32)
    target_compile_definitions(Frame2DGraphic PRIVATE _WINDOWS _USRDLL WIN32_LEAN_AND_MEAN)
endif()

target_include_directories(Frame2DGraphic PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/FarmeToolBase
    ${VF_INCLUDE_DIR}
)

set_target_properties(Frame2DGraphic PROPERTIES
    OUTPUT_NAME           "Frame2DGraphic"
    WINDOWS_EXPORT_ALL_SYMBOLS OFF
)
if(MSVC)
    set_target_properties(Frame2DGraphic PROPERTIES LINK_FLAGS "/SUBSYSTEM:WINDOWS /MANIFESTUAC:NO")
endif()

foreach(_h Frame2DGraphicExport.h Frame2DGraphic.h)
    add_custom_command(TARGET Frame2DGraphic POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/${_h}"
            "${VF_INCLUDE_DIR}/${_h}"
        COMMENT "Copy ${_h} -> Include/include"
    )
endforeach()
