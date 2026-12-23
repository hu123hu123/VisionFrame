#pragma once

#include <QIcon>
#include <QString>

// 工具图标加载（宿主侧）。
//
// 图标来源优先级：
//   1. 内置资源 :/vf/icons/<name>.svg（icons.qrc 打进 exe）；
//   2. 名字本身当作文件路径（第三方插件可传绝对路径或相对 exe 的路径）。
//
// 用 QSvgRenderer 自行渲染，不依赖 Qt 的 svg 图片格式插件（qsvg.dll），
// 部署时少一个插件目录依赖；同时按 2x 渲染保证高 DPI 下不糊。
class ToolIcons
{
public:
    static QIcon icon(const QString& name, int size = 20);
};
