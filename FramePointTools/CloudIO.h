#pragma once

#include <string>

#include "PointCloud.h"

// 轻量点云文件读写：不依赖 pcl_io（pcl_io.dll 会拖入 VTK / OpenNI2 整套运行库）。
// 支持：
//   读：.pcd（ASCII / binary）、.ply（ASCII）、.xyz / .txt（每行 x y z）
//   写：.pcd（ASCII）、.ply（ASCII）、.xyz / .txt
// 坐标单位沿用文件里的数值（本项目工具约定为米，不做单位换算）。
namespace cloudio
{

// 读取成功后 out 为完整点云；失败返回 false 且 err 为中文原因。
bool load(const std::string& path, FPointCloud& out, std::string& err);

// 按扩展名写出；失败返回 false 且 err 为中文原因。
bool save(const std::string& path, const FPointCloud& cloud, std::string& err);

// 扩展名（小写、不含点），未知返回空串。
std::string extensionOf(const std::string& path);

} // namespace cloudio
