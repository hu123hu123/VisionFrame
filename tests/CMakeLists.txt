# 轻量单元测试（独立控制台程序，不进主程序、不进 App/Bin，不链接 Qt/VTK/PCL）
# 目的：验证 FarmeToolBase 的纯数据层（如 FRangeImage 往返/未标定失败），
#       让算法程序集的数据结构可以脱离 GUI 与插件体系单独编译运行。

add_executable(RangeImageTest RangeImageTest.cpp)
target_include_directories(RangeImageTest PRIVATE "${CMAKE_SOURCE_DIR}/FarmeToolBase")
set_target_properties(RangeImageTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY         "${CMAKE_BINARY_DIR}/tests"
    # 顶层按配置设了 CMAKE_RUNTIME_OUTPUT_DIRECTORY_<CFG>（统一 App/Bin），这里一并覆盖，
    # 避免测试程序混进 App/Bin 被一起打包发布
    RUNTIME_OUTPUT_DIRECTORY_DEBUG   "${CMAKE_BINARY_DIR}/tests"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/tests"
    RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${CMAKE_BINARY_DIR}/tests"
    RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL     "${CMAKE_BINARY_DIR}/tests"
)
