# FrameImageView 可复用图像显示/图形绘制库（动态库，依赖 Qt + OpenCV）
# 输出：App/Bin/FrameImageView.dll，Include/lib/FrameImageView.lib，
#       公共头复制到 Include/include（供主程序与工具库复用）

add_library(FrameImageView SHARED
    dllmain.cpp
    FrameImageViewExport.h
    ImageViewWidget.cpp ImageViewWidget.h
    RectRoiItem.cpp RectRoiItem.h
    RoiImageViewWidget.cpp RoiImageViewWidget.h
    Frame2DGraphicItem.cpp Frame2DGraphicItem.h
    ShapeViewWidget.cpp ShapeViewWidget.h
    GraphicPropertyPage.cpp GraphicPropertyPage.h
    CloudGraphics.h
    VtkCloudView.cpp VtkCloudView.h
    PointCloudMesher.cpp PointCloudMesher.h
    PointCloudView.cpp     PointCloudView.h     PointCloudView.ui
    PointCloudDisplayDialog.cpp PointCloudDisplayDialog.h PointCloudDisplayDialog.ui
)

target_compile_definitions(FrameImageView PRIVATE FRAMEIMAGEVIEW_EXPORTS)
if(WIN32)
    target_compile_definitions(FrameImageView PRIVATE
        _WINDOWS
        _USRDLL
        WIN32_LEAN_AND_MEAN
    )
endif()

# PUBLIC：让下游（VisionFrame / FrameImageTools 等）直接 #include "ImageViewWidget.h"
# 并能拿到 OpenCV 头路径与 Qt/OpenCV 链接依赖
target_include_directories(FrameImageView PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${VF_INCLUDE_DIR}          # PointCloud.h（3D 点云视图的输入载荷）
    ${CMAKE_SOURCE_DIR}/Frame2DGraphic
    ${CMAKE_SOURCE_DIR}/Frame3DGraphic
    ${OpenCV_INCLUDE_DIRS}
)

target_link_libraries(FrameImageView PUBLIC
    Frame2DGraphic
    Frame3DGraphic
    Qt5::Core Qt5::Gui Qt5::Widgets
    ${OpenCV_LIBS}
)

# 点云表面重建（PCL 贪婪投影三角化）：PCL 可用时启用，不可用时退回逐点面片拼接实现。
# 仅 PointCloudMesher.cpp 单独按 C++14 编译（PCL 头文件模板实例化，需 C++14 标准库），
# 且用 PCL_NO_PRECOMPILE 头文件实例化，运行期只依赖 pcl_common.dll，不引入 pcl_surface/VTK。
# 独立 VTK 3D 视窗后端：3D 点云显示（VtkCloudView）必需；只有显示层链接 VTK，算法/工具程序集不链接。
if(NOT TARGET vf::vtk)
    message(FATAL_ERROR "FrameImageView 需要独立 VTK（VF_WITH_VTK=ON 且 VF_VTK_ROOT 指向有效安装目录）")
endif()
target_link_libraries(FrameImageView PRIVATE vf::vtk)
target_compile_definitions(FrameImageView PRIVATE VF_VIEW_HAS_VTK)

if(TARGET vf::pcl)
    target_link_libraries(FrameImageView PRIVATE vf::pcl)
    target_compile_definitions(FrameImageView PRIVATE VF_VIEW_HAS_PCL)
    if(MSVC)
        set_source_files_properties(PointCloudMesher.cpp PROPERTIES COMPILE_OPTIONS "/std:c++14")
    else()
        set_source_files_properties(PointCloudMesher.cpp PROPERTIES COMPILE_OPTIONS "-std=c++14")
    endif()
endif()

set_target_properties(FrameImageView PROPERTIES
    OUTPUT_NAME           "FrameImageView"
    WINDOWS_EXPORT_ALL_SYMBOLS OFF
)
if(MSVC)
    set_target_properties(FrameImageView PROPERTIES
        LINK_FLAGS            "/SUBSYSTEM:WINDOWS /MANIFESTUAC:NO"
    )
endif()

foreach(_h FrameImageViewExport.h ImageViewWidget.h RectRoiItem.h RoiImageViewWidget.h
           Frame2DGraphicItem.h ShapeViewWidget.h GraphicPropertyPage.h
           CloudGraphics.h PointCloudView.h VtkCloudView.h)
    add_custom_command(TARGET FrameImageView POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/${_h}"
            "${VF_INCLUDE_DIR}/${_h}"
        COMMENT "Copy ${_h} -> Include/include"
    )
endforeach()