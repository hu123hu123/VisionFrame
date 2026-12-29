#pragma once

#include <QString>
#include "FrameToolRegistryExport.h"

// 软件目录相对路径工具（仅供 UI / 宿主层使用；算法工具本体只接收已拼接好的绝对路径）。
// 基准目录 = 当前可执行文件所在目录（QCoreApplication::applicationDirPath()）。
// 工程文件里的路径按相对软件目录保存（如 Examples/images/a.png、Examples/out/b.png），
// 界面加载工程/编辑路径时在这里拼成绝对路径后再交给工具；保存工程时再转回相对写法。
namespace vfpath
{
// 当前软件所在目录（绝对路径，正斜杠）
FRAMETOOLREGISTRY_API QString appDir();

// 是否为绝对路径（空串为 false）
FRAMETOOLREGISTRY_API bool isAbsolute(const QString& path);

// 相对路径按软件目录拼接为绝对路径并规范化；绝对路径原样规范化；空串返回空。
FRAMETOOLREGISTRY_API QString toAbsolute(const QString& path);

// 位于软件目录下的路径转成相对软件目录的写法（用于界面显示与工程保存）；
// 软件目录之外的路径与空串原样返回。
FRAMETOOLREGISTRY_API QString toRelative(const QString& path);
}
