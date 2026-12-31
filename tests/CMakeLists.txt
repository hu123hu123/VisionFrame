# 轻量单元测试（独立控制台程序，不进主程序、不进 App/Bin，不链接 VTK/PCL）
#   RangeImageTest：FarmeToolBase 的纯数据层（FRangeImage 往返/未标定失败），不依赖 Qt
#   PortConfigTest ：宿主终端可见性（shownIds/hiddenIds）与旧工程迁移，链 Qt Core +
#                    宿主 Graph 源码（只含 QJson/QString/QUuid，不得引入 Qt Gui/Widgets，
#                    否则这两个测试就没法脱离界面单独跑）；运行所需 DLL 构建后拷到测试目录，
#                    不依赖 PATH（缺 DLL 会静默退出、看起来像「通过」，最坑）。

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
# Qt5 头在 VS2022 STL 下用 stdext::checked_array_iterator，会刷 70 条 C4996 噪音；
# 只在本测试目标内关掉这条告警，不动主程序工程的编译开关
if(MSVC)
    target_compile_definitions(PortConfigTest PRIVATE _SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING)
endif()
set_target_properties(PortConfigTest PROPERTIES ${VF_TEST_OUT_DIRS})

foreach(_dll IN ITEMS "$<TARGET_FILE:FarmeToolBase>" "$<TARGET_FILE:FrameToolRegistry>" "$<TARGET_FILE:Qt5::Core>")
    add_custom_command(TARGET PortConfigTest POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_dll}" "${CMAKE_BINARY_DIR}/tests"
    )
endforeach()

enable_testing()
add_test(NAME RangeImageTest COMMAND RangeImageTest)
add_test(NAME PortConfigTest  COMMAND PortConfigTest)
