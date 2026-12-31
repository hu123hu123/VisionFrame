cmake_minimum_required(VERSION 3.20)

project(VisionFrame VERSION 1.0 LANGUAGES CXX)

# =============================================================================
# 构建输出目录（与原 MSBuild 布局保持一致）
#   - 可执行文件 -> ${CMAKE_SOURCE_DIR}/App            (VisionFrame.exe)
#   - 动态库     -> ${CMAKE_SOURCE_DIR}/App/Bin        (*.dll 及其运行期依赖)
#   - 导入库/静态库 -> ${CMAKE_SOURCE_DIR}/Include/lib (*.lib)
#   - 公共头文件 -> ${CMAKE_SOURCE_DIR}/Include/include
# =============================================================================
set(VF_APP_DIR       "${CMAKE_SOURCE_DIR}/App")
set(VF_BIN_DIR       "${VF_APP_DIR}/Bin")
set(VF_INCLUDE_DIR   "${CMAKE_SOURCE_DIR}/Include/include")
set(VF_LIB_DIR       "${CMAKE_SOURCE_DIR}/Include/lib")

# Windows 上 DLL 属于 runtime 产物，输出到 App/Bin；exe 通过 target 属性覆盖到 App/
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY         "${VF_BIN_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY         "${VF_BIN_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY         "${VF_LIB_DIR}")
# 多配置生成器（VS）下按配置分目录会破坏 App/Bin 的 DLL 搜索路径，统一扁平输出
foreach(cfg DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    string(CONCAT CMAKE_RUNTIME_OUTPUT_DIRECTORY_${cfg} "${VF_BIN_DIR}")
    string(CONCAT CMAKE_LIBRARY_OUTPUT_DIRECTORY_${cfg} "${VF_BIN_DIR}")
    string(CONCAT CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${cfg} "${VF_LIB_DIR}")
endforeach()

# =============================================================================
# 全局编译选项
# =============================================================================
set(CMAKE_CXX_STANDARD          20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS        OFF)

if(MSVC)
    add_compile_options(/utf-8)
    # 关闭 SDL 检查与默认的 _CRT_SECURE_NO_WARNINGS 警告噪声，保持与原工程一致
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS _WINDLL)
    # Qt5.14.2 使用了 stdext::make_checked_array_iterator，较新 MSVC STL 默认禁用，
    # 需显式开启 _HAS_DEPRECATED_ITERATOR 以恢复 stdext 命名空间
    add_compile_definitions(_HAS_DEPRECATED_ITERATOR=1 _SILENCE_STDEXT_DEPRECATION_WARNING)
    # 多处理器编译
    add_compile_options(/MP)

    # Release 配置同时生成调试信息（PDB），支持断点调试
    # 默认 Release 只有 /O2 /Ob2 /DNDEBUG，不含 /Zi；此处补充 /Zi 与链接器 /DEBUG
    add_compile_options($<$<CONFIG:Release>:/Zi>)
    add_compile_options($<$<CONFIG:Release>:/FS>)
    set(CMAKE_SHARED_LINKER_FLAGS_RELEASE "${CMAKE_SHARED_LINKER_FLAGS_RELEASE} /DEBUG /OPT:REF /OPT:ICF")
    set(CMAKE_MODULE_LINKER_FLAGS_RELEASE "${CMAKE_MODULE_LINKER_FLAGS_RELEASE} /DEBUG /OPT:REF /OPT:ICF")
    set(CMAKE_EXE_LINKER_FLAGS_RELEASE "${CMAKE_EXE_LINKER_FLAGS_RELEASE} /DEBUG /OPT:REF /OPT:ICF")
endif()

# 默认以 x64 为目标架构（与原 MSBuild Release|x64 一致）；跨平台/边缘部署放行 ARM64
if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "(x86_64)|(AMD64)|(amd64)|(arm64)|(aarch64)|(ARM64)")
    message(FATAL_ERROR "VisionFrame 仅支持 x86_64 / ARM64 架构。当前: ${CMAKE_SYSTEM_PROCESSOR}")
endif()

# Linux：可执行/共享库运行期相互定位（exe 在 App/，共享库在 App/Bin/，插件在 App/Bin/plugins/）
if(UNIX)
    set(CMAKE_BUILD_RPATH   "$ORIGIN;$ORIGIN/Bin;$ORIGIN/..")
    set(CMAKE_INSTALL_RPATH "$ORIGIN;$ORIGIN/Bin;$ORIGIN/..")
endif()

# =============================================================================
# 查找 Qt5（默认指向 5.14.2 msvc2017_64 安装位置，可由 -DQT_DIR 覆盖）
# =============================================================================
if(NOT DEFINED QT_DIR)
    set(QT_DIR_DEFAULT "D:/Qt/Qt5.14.2/5.14.2/msvc2017_64/lib/cmake/Qt5")
    if(EXISTS "${QT_DIR_DEFAULT}")
        set(QT_DIR "${QT_DIR_DEFAULT}" CACHE PATH "Qt5 CMake config 目录")
    else()
        set(QT_DIR "" CACHE PATH "Qt5 CMake config 目录（例如 D:/Qt/Qt5.14.2/5.14.2/msvc2017_64/lib/cmake/Qt5）")
    endif()
endif()
if(QT_DIR)
    list(APPEND CMAKE_PREFIX_PATH "${QT_DIR}")
endif()
find_package(Qt5 COMPONENTS Core Gui Widgets Svg REQUIRED)

# 自动 MOC/UIC/RCC
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

# =============================================================================
# OpenCV（双轨）：优先系统安装（Linux/边缘侧，apt/源码均可），回退仓库自带 Windows 预编译包。
# 统一暴露为 vf::opencv 目标与 OpenCV_LIBS / OpenCV_INCLUDE_DIRS 变量，下游写法不变。
# =============================================================================
add_library(vf::opencv INTERFACE IMPORTED)

find_package(OpenCV QUIET)  # 设置 OpenCV_FOUND / OpenCV_INCLUDE_DIRS / OpenCV_LIBS
if(OpenCV_FOUND)
    set_target_properties(vf::opencv PROPERTIES INTERFACE_LINK_LIBRARIES "${OpenCV_LIBS}")
    message(STATUS "OpenCV: 使用系统安装 ${OpenCV_VERSION} (${OpenCV_INCLUDE_DIRS})")
else()
    message(STATUS "OpenCV: 未找到系统安装，使用仓库自带 Windows 预编译包 4.1.2.0")

    set(OPENCV_ROOT     "${CMAKE_SOURCE_DIR}/Include/opencv4120"          CACHE PATH "OpenCV 安装根")
    set(OPENCV_INCLUDE  "${OPENCV_ROOT}/include"                         CACHE PATH "OpenCV 头文件目录")
    set(OPENCV_LIB_DIR  "${OPENCV_ROOT}/x64/lib"                          CACHE PATH "OpenVC 导入库目录")
    set(OPENCV_BIN_DIR  "${OPENCV_ROOT}/x64/bin"                          CACHE PATH "OpenCV DLL 目录")

    # 对外暴露为 IMPORTED 目标，下游 target 直接 link 即可拿到 include 路径与导入库。
    # 通过 IMPORTED_CONFIGURATIONS 让 CMake 按 Debug/Release 选择对应的 .lib/.dll。
    add_library(opencv_world SHARED IMPORTED)
    set_target_properties(opencv_world PROPERTIES
        IMPORTED_CONFIGURATIONS   "Debug;Release"
        IMPORTED_LOCATION_DEBUG    "${OPENCV_BIN_DIR}/opencv_world4120d.dll"
        IMPORTED_LOCATION_RELEASE  "${OPENCV_BIN_DIR}/opencv_world4120.dll"
        IMPORTED_IMPLIB_DEBUG      "${OPENCV_LIB_DIR}/opencv_world4120d.lib"
        IMPORTED_IMPLIB_RELEASE    "${OPENCV_LIB_DIR}/opencv_world4120.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${OPENCV_INCLUDE}"
    )
    set_target_properties(vf::opencv PROPERTIES INTERFACE_LINK_LIBRARIES opencv_world)
    set(OpenCV_INCLUDE_DIRS "${OPENCV_INCLUDE}")
endif()

# 提供传统变量给仍使用 ${OpenCV_LIBS} 的旧式写法
set(OpenCV_LIBS "vf::opencv")

# =============================================================================
# QTCommunication 通信库（仓库内自带，仅 Windows）
#
#   通信页面（全局通信设置 + 收发测试）与「通信发送 / 通信接收」工具都建立在这一层上。
#   依赖随仓库提供，布局与 OpenCV 一致：
#     Include/QTCommunication/include/QTCommunication/CommLink.h   公共头（1 个，自包含）
#     Include/QTCommunication/include/QTCommunicationCtrl/*.h      Qt 参数页头（3 个）
#     Include/QTCommunication/lib/*.lib                            导入库
#     Include/QTCommunication/bin/*.dll                            运行期 DLL
#   找不到就整体跳过（Linux 边缘部署照常构建其余部分）。
#
#   程序集划分：
#     FrameComm          通道表 + 链路生命周期（Qt Core，无 UI，进程唯一）
#     FrameCommTools     两个工具（工具程序集，App/Bin/plugins）
#     FrameCommToolsUI   两个参数面板（界面程序集，App/Bin/plugins）
# =============================================================================
option(VF_WITH_COMM "集成 QTCommunication 通信库（通信页面 + 收发工具）" ON)
set(VF_COMM_ROOT "${CMAKE_SOURCE_DIR}/Include/QTCommunication" CACHE PATH "QTCommunication 依赖根目录")

set(VF_COMM_ENABLED OFF)
if(VF_WITH_COMM AND WIN32)
    set(_comm_include "${VF_COMM_ROOT}/include")
    set(_comm_lib_core "${VF_COMM_ROOT}/lib/QTCommunication.lib")
    set(_comm_lib_ctrl "${VF_COMM_ROOT}/lib/QTCommunicationCtrl.lib")
    if(EXISTS "${_comm_include}/QTCommunication/CommLink.h"
       AND EXISTS "${_comm_lib_core}" AND EXISTS "${_comm_lib_ctrl}")
        set(VF_COMM_ENABLED ON)

        add_library(comm::Core SHARED IMPORTED)
        set_target_properties(comm::Core PROPERTIES
            IMPORTED_LOCATION "${VF_COMM_ROOT}/bin/QTCommunication.dll"
            IMPORTED_IMPLIB   "${_comm_lib_core}"
            INTERFACE_INCLUDE_DIRECTORIES "${_comm_include}")

        add_library(comm::Ctrl SHARED IMPORTED)
        set_target_properties(comm::Ctrl PROPERTIES
            IMPORTED_LOCATION "${VF_COMM_ROOT}/bin/QTCommunicationCtrl.dll"
            IMPORTED_IMPLIB   "${_comm_lib_ctrl}"
            INTERFACE_INCLUDE_DIRECTORIES "${_comm_include}")

        message(STATUS "QTCommunication: ${VF_COMM_ROOT}")
    else()
        message(STATUS "QTCommunication 依赖不全，跳过通信集成：${VF_COMM_ROOT}")
    endif()
elseif(VF_WITH_COMM)
    message(STATUS "QTCommunication 仅支持 Windows，当前平台跳过通信集成")
endif()

# =============================================================================
# PCL 点云库（3D 工具，可选外部依赖）
#
#   「3D」分类的点云工具（FramePointTools / FramePointToolsUI）建立在 PCL 上。
#   Windows 用 PCL 1.14 AllInOne 安装（默认 D:/PCL 1.14.0，含 cmake/ include/ lib/ bin/）；
#   Linux 边缘部署走系统安装（apt libpcl-dev / vcpkg 等），find_package(PCL) 自动命中。
#   找不到就整体跳过：其余功能照常构建，「3D」分类不出工具。
#
#   只链接 common/filters/kdtree/search/octree/sample_consensus/features/segmentation/registration，
#   并显式过滤 VTK：点云文件读写由 FramePointTools 自带（CloudIO），不依赖 pcl_io，
#   因此运行期只需 pcl_*.dll，不需要 VTK / OpenNI2 那套重依赖。
#
#   程序集划分：
#     FramePointTools    3D 工具（PCL 算法，无 UI，App/Bin/plugins）
#     FramePointToolsUI  参数面板（界面程序集，App/Bin/plugins）
# =============================================================================
option(VF_WITH_PCL "集成 PCL 点云库（3D 工具）" ON)
set(VF_PCL_ROOT "D:/PCL 1.14.0" CACHE PATH "PCL 安装根目录（含 cmake/ include/ lib/ bin/）")

set(VF_PCL_ENABLED OFF)
if(VF_WITH_PCL)
    if(EXISTS "${VF_PCL_ROOT}/cmake/PCLConfig.cmake")
        set(PCL_DIR "${VF_PCL_ROOT}/cmake" CACHE PATH "PCLConfig.cmake 所在目录")
    endif()
    find_package(PCL QUIET COMPONENTS common filters kdtree search octree sample_consensus features segmentation registration)
    if(PCL_FOUND)
        set(VF_PCL_ENABLED ON)
        set(_vf_pcl_libs "")
        foreach(_l ${PCL_LIBRARIES})
            if(NOT _l MATCHES "^VTK::")
                list(APPEND _vf_pcl_libs ${_l})
            endif()
        endforeach()
        add_library(vf::pcl INTERFACE IMPORTED)
        set_target_properties(vf::pcl PROPERTIES
            INTERFACE_INCLUDE_DIRECTORIES "${PCL_INCLUDE_DIRS}"
            INTERFACE_LINK_LIBRARIES "${_vf_pcl_libs}")
        message(STATUS "PCL: ${PCL_VERSION} (${VF_PCL_ROOT})")
    else()
        message(STATUS "PCL 未找到，跳过 3D 工具集成：${VF_PCL_ROOT}")
    endif()
endif()

# =============================================================================
# 独立 VTK（3D 视窗渲染，可选外部依赖）
#
#   点云/深度图的 3D 显示与交互由 FrameImageView 的 VTK 后端承担；
#   算法程序集（FramePointTools 等）不链接 VTK，PCL 自带的 3rdParty/VTK 不参与链接。
#   Windows 使用独立安装的 VTK 9.3.x（开启 GUISupportQt，默认 D:/VTK/install，含 bin/ include/ lib/）；
#   找不到就跳过 VTK 3D 后端，其余功能照常构建。
# =============================================================================
option(VF_WITH_VTK "集成独立 VTK（3D 视窗渲染）" ON)
set(VF_VTK_ROOT "D:/VTK/install" CACHE PATH "VTK 安装根目录（含 bin/ include/ lib/）")

set(VF_VTK_ENABLED OFF)
if(VF_WITH_VTK)
    # 注意：PCLConfig 会把 VTK_DIR 写进缓存指向 PCL 自带的 3rdParty/VTK（无 Qt 模块），
    # 这里必须 FORCE 覆盖成独立安装的 VTK。
    if(EXISTS "${VF_VTK_ROOT}/lib/cmake/vtk-9.3/vtk-config.cmake")
        set(VTK_DIR "${VF_VTK_ROOT}/lib/cmake/vtk-9.3" CACHE PATH "VTKConfig.cmake 所在目录" FORCE)
    endif()
    find_package(VTK QUIET COMPONENTS
        CommonCore CommonDataModel CommonExecutionModel CommonMath CommonTransforms CommonMisc CommonColor
        FiltersCore FiltersGeneral FiltersSources FiltersGeometry FiltersExtraction FiltersModeling
        InteractionStyle InteractionWidgets
        RenderingCore RenderingOpenGL2 RenderingFreeType RenderingAnnotation RenderingContextOpenGL2
        IOGeometry IOImage IOLegacy IOXML
        GUISupportQt)
    if(VTK_FOUND)
        set(VF_VTK_ENABLED ON)
        add_library(vf::vtk INTERFACE IMPORTED)
        set_target_properties(vf::vtk PROPERTIES
            INTERFACE_INCLUDE_DIRECTORIES "${VTK_INCLUDE_DIRS}"
            INTERFACE_LINK_LIBRARIES "${VTK_LIBRARIES}")
        message(STATUS "VTK: ${VTK_VERSION} (${VF_VTK_ROOT})")
    else()
        message(STATUS "VTK 未找到，跳过 VTK 3D 后端：${VF_VTK_ROOT}")
    endif()
endif()

# =============================================================================
# 公共目标：导出 Include/include 与 Include/lib 给上层构建使用
# =============================================================================
file(MAKE_DIRECTORY "${VF_INCLUDE_DIR}")
file(MAKE_DIRECTORY "${VF_LIB_DIR}")
file(MAKE_DIRECTORY "${VF_BIN_DIR}")

add_subdirectory(FarmeToolBase)
add_subdirectory(Frame2DGraphic)
add_subdirectory(Frame3DGraphic)
add_subdirectory(FrameLog)
add_subdirectory(FrameCameraBase)
add_subdirectory(FrameImageView)
add_subdirectory(FrameToolRegistry)
add_subdirectory(FrameQueueTool)
add_subdirectory(FrameImageTools)
add_subdirectory(FrameImageToolsUI)
if(VF_COMM_ENABLED)
    add_subdirectory(FrameComm)
    add_subdirectory(FrameCommTools)
    add_subdirectory(FrameCommToolsUI)
endif()
if(VF_PCL_ENABLED)
    add_subdirectory(FramePointTools)
    add_subdirectory(FramePointToolsUI)
endif()
add_subdirectory(VisionFrame)

# 纯数据层单元测试（独立控制台程序，不参与主程序打包）
option(VF_BUILD_TESTS "构建轻量单元测试（tests/）" ON)
if(VF_BUILD_TESTS)
    add_subdirectory(tests)
endif()
