# FramePointTools —— 3D 点云工具程序集（PCL 算法 + 参数，无任何 UI）
# 输出：App/Bin/plugins/FramePointTools.dll
#
# 零 Qt：依赖 FarmeToolBase / Frame3DGraphic / FrameToolRegistry / FrameLog / PCL / OpenCV，
# 不链接 Qt Widgets：--headless / 边缘部署下 3D 工具照常运行。
# 参数界面在 FramePointToolsUI，按 typeId 由界面程序集提供。

set(_fp_point_headers
    PointCloudSourceTool.h
    PointCloudSaveTool.h
    PointCloudTransformTool.h
    PointCloudMergeTool.h
    PointCloudVoxelTool.h
    PointCloudPassThroughTool.h
    PointCloudOutlierTool.h
    DepthToCloudTool.h
    CloudToHeightTool.h
    PointCloudToRangeTool.h
    DepthImageSourceTool.h
    PointCloudPlaneSegmentTool.h
    PointCloudPlaneFitTool.h
    PointCloudClusterTool.h
    PointCloudShapeFitTool.h
    PointCloudLineFitTool.h
    PointCloudSectionTool.h
    PointCloudRegistrationTool.h
    PointCloudLineCaliperTool.h
    PointCloudCompareTool.h
    PointCloudHeightTool.h
    PointCloudVolumeTool.h
    PointCloudDistanceTool.h
    PointCloudAngleTool.h
)

add_library(FramePointTools SHARED
    PluginExport.cpp
    PointCloudToolBase.h
    CloudUtil.cpp   CloudUtil.h
    CloudIO.cpp     CloudIO.h
    PointCloudSourceTool.cpp     PointCloudSourceTool.h
    PointCloudSaveTool.cpp       PointCloudSaveTool.h
    PointCloudTransformTool.cpp  PointCloudTransformTool.h
    PointCloudMergeTool.cpp      PointCloudMergeTool.h
    PointCloudVoxelTool.cpp      PointCloudVoxelTool.h
    PointCloudPassThroughTool.cpp PointCloudPassThroughTool.h
    PointCloudOutlierTool.cpp    PointCloudOutlierTool.h
    DepthToCloudTool.cpp         DepthToCloudTool.h
    CloudToHeightTool.cpp        CloudToHeightTool.h
    PointCloudToRangeTool.cpp    PointCloudToRangeTool.h
    DepthImageSourceTool.cpp     DepthImageSourceTool.h
    PointCloudPlaneSegmentTool.cpp PointCloudPlaneSegmentTool.h
    PointCloudPlaneFitTool.cpp     PointCloudPlaneFitTool.h
    PointCloudClusterTool.cpp      PointCloudClusterTool.h
    PointCloudShapeFitTool.cpp     PointCloudShapeFitTool.h
    PointCloudLineFitTool.cpp      PointCloudLineFitTool.h
    PointCloudSectionTool.cpp      PointCloudSectionTool.h
    PointCloudRegistrationTool.cpp PointCloudRegistrationTool.h
    PointCloudLineCaliperTool.cpp  PointCloudLineCaliperTool.h
    PointCloudCompareTool.cpp      PointCloudCompareTool.h
    PointCloudHeightTool.cpp       PointCloudHeightTool.h
    PointCloudVolumeTool.cpp       PointCloudVolumeTool.h
    PointCloudDistanceTool.cpp     PointCloudDistanceTool.h
    PointCloudAngleTool.cpp        PointCloudAngleTool.h
)

target_include_directories(FramePointTools PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/FarmeToolBase
    ${CMAKE_SOURCE_DIR}/FrameToolRegistry
    ${CMAKE_SOURCE_DIR}/FrameLog
    ${VF_INCLUDE_DIR}
)

target_link_libraries(FramePointTools PUBLIC
    FarmeToolBase
    Frame3DGraphic
    FrameToolRegistry
    FrameLog
    vf::pcl
    ${OpenCV_LIBS}
)

set_target_properties(FramePointTools PROPERTIES OUTPUT_NAME "FramePointTools")

# 插件输出到 App/Bin/plugins（含多配置生成器 per-config 属性）
set_target_properties(FramePointTools PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${VF_BIN_DIR}/plugins"
    LIBRARY_OUTPUT_DIRECTORY "${VF_BIN_DIR}/plugins"
)
foreach(_cfg DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(FramePointTools PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${_cfg} "${VF_BIN_DIR}/plugins"
        LIBRARY_OUTPUT_DIRECTORY_${_cfg} "${VF_BIN_DIR}/plugins"
    )
endforeach()

# 对外工具头同步到 Include/include（界面程序集/第三方只 include 头、不链接本 DLL）
set(FPT_PUBLIC_HEADERS
    PointCloudToolBase.h
    ${_fp_point_headers}
)
foreach(_hdr ${FPT_PUBLIC_HEADERS})
    add_custom_command(TARGET FramePointTools POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/${_hdr}"
            "${VF_INCLUDE_DIR}/${_hdr}"
        COMMENT "Copy ${_hdr} -> Include/include"
    )
endforeach()
