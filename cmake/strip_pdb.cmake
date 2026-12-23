# 构建后处理调试符号：
#   Debug   —— 保留 .pdb（断点调试要用）
#   Release —— 删除运行目录里的 .pdb（打包体积，客户也不需要符号）
#
# 各模块的 POST_BUILD 会顺带把同名 .pdb 复制到运行目录，中央没法逐个改，
# 所以在这里统一收尾。调用方式：
#   cmake -DDIR=<运行目录> -DCONFIG=$<CONFIG> -P strip_pdb.cmake

if(NOT DEFINED DIR)
    return()
endif()

if(NOT CONFIG STREQUAL "Release")
    message(STATUS "strip_pdb: ${CONFIG} 配置，保留调试符号")
    return()
endif()

file(GLOB_RECURSE _pdbs "${DIR}/*.pdb")
if(_pdbs)
    list(LENGTH _pdbs _n)
    file(REMOVE ${_pdbs})
    message(STATUS "strip_pdb: Release 构建，已清理 ${_n} 个 .pdb")
endif()
