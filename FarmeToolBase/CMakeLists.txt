# FrameToolBase 基础接口库（动态库）
# 输出：App/Bin/FarmeToolBase.dll，Include/lib/FarmeToolBase.lib，Include/include/FrameToolBase.h

add_library(FarmeToolBase SHARED
    dllmain.cpp
    FrameToolBase.cpp
    pch.cpp
    pch.h
    framework.h
    FrameToolBase.h
    PointCloud.h
    RangeImage.h
    Plane3D.h
    FJson.h
    GraphicProperty.h
)

# 预编译头
target_precompile_headers(FarmeToolBase PRIVATE pch.h)

target_compile_definitions(FarmeToolBase PRIVATE FARMETOOLBASE_EXPORTS)
if(WIN32)
    target_compile_definitions(FarmeToolBase PRIVATE
        _WINDOWS
        _USRDLL
        WIN32_LEAN_AND_MEAN
    )
endif()

set_target_properties(FarmeToolBase PROPERTIES
    OUTPUT_NAME           "FrameToolBase"   # 与原 ProjectName=FrameToolBase 及 TaskItem.h 的 #pragma comment(lib,"FrameToolBase.lib") 一致
    WINDOWS_EXPORT_ALL_SYMBOLS OFF
)
if(MSVC)
    set_target_properties(FarmeToolBase PROPERTIES
        LINK_FLAGS            "/SUBSYSTEM:WINDOWS /MANIFESTUAC:NO"
    )
endif()

# 构建后把公共头复制到 Include/include（与原 PostBuildEvent 一致）
add_custom_command(TARGET FarmeToolBase POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/FrameToolBase.h"
        "${VF_INCLUDE_DIR}/FrameToolBase.h"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/PointCloud.h"
        "${VF_INCLUDE_DIR}/PointCloud.h"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/RangeImage.h"
        "${VF_INCLUDE_DIR}/RangeImage.h"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/Plane3D.h"
        "${VF_INCLUDE_DIR}/Plane3D.h"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/FJson.h"
        "${VF_INCLUDE_DIR}/FJson.h"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/GraphicProperty.h"
        "${VF_INCLUDE_DIR}/GraphicProperty.h"
    COMMENT "Copy FrameToolBase.h / PointCloud.h / RangeImage.h / Plane3D.h / FJson.h / GraphicProperty.h -> Include/include"
)
