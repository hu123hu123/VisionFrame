# 轻量单元测试（独立控制台程序，不进主程序、不进 App/Bin，不链接 VTK/PCL）
#   RangeImageTest：FarmeToolBase 的纯数据层（FRangeImage 往返/未标定失败），不依赖 Qt
#   PortConfigTest ：宿主终端可见性（shownIds/hiddenIds）与旧工程迁移，仅链 Qt Core +
#                    宿主 Graph 源码（FrameToolBase/FrameToolRegistry 的 DLL 需在 PATH 内）

add_executable(RangeImageTest RangeImageTest.cpp)
target_include_directories(RangeImageTest PRIVATE "${CMAKE_SOURCE_DIR}/FarmeToolBase")

# 顶层按配置设了 CMAKE_RUNTIME_OUTPUT_DIRECTORY_<CFG>（统一 App/Bin），这里一并覆盖，
# 避免测试程序混进 App/Bin 被一起打包发布
set(VF_TEST_OUT_DIRS
    RUNTIME_OUTPUT_DIRECTORY                 "${CMAKE_BINARY_DIR}/tests"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG           "${CMAKE_BINARY_DIR}/tests"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE         "${CMAKE_BINARY_DIR}/tests"
    RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO  "${CMAKE_BINARY_DIR}/tests"
    RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL      "${CMAKE_BINARY_DIR}/tests"
)
set_target_properties(RangeImageTest PROPERTIES ${VF_TEST_OUT_DIRS})

add_executable(PortConfigTest PortConfigTest.cpp
    "${CMAKE_SOURCE_DIR}/VisionFrame/Graph/PortConfig.cpp"
    "${CMAKE_SOURCE_DIR}/VisionFrame/Graph/NodeTerminals.cpp"
    "${CMAKE_SOURCE_DIR}/VisionFrame/Graph/ToolBlock.cpp"
    "${CMAKE_SOURCE_DIR}/VisionFrame/Graph/TaskGraph.cpp"
)
target_include_directories(PortConfigTest PRIVATE "${CMAKE_SOURCE_DIR}/VisionFrame")
target_link_libraries(PortConfigTest PRIVATE Qt5::Core FrameToolRegistry FarmeToolBase)
set_target_properties(PortConfigTest PROPERTIES ${VF_TEST_OUT_DIRS})
