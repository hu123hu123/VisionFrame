#pragma once

#include <QColor>
#include <QString>
#include "FrameToolBase.h"

// 蓝图编辑器统一配色与外观。
namespace NodeStyle
{
inline QColor pinColor(PinType t)
{
    switch (t)
    {
    case PinType::Image:  return QColor(0x4db84d); // 绿
    case PinType::Bool:   return QColor(0xd94b4b); // 红
    case PinType::Int:    return QColor(0x4bc6d9); // 青
    case PinType::Double: return QColor(0x4b7bd9); // 蓝
    case PinType::String: return QColor(0xe0a700); // 橙
    case PinType::PointCloud: return QColor(0x9b59b6); // 紫
    case PinType::Plane:  return QColor(0x2f9e8f); // 青绿
    case PinType::RangeImage: return QColor(0xc97a3d); // 棕橙（深度图）
    case PinType::Any:    return QColor(0x999999); // 灰
    }
    return QColor(0x999999);
}

inline QColor categoryColor(const QString& category)
{
    if (category == QString::fromUtf8("图像采集"))
        return QColor(0x3a7bd5); // 蓝
    if (category == QString::fromUtf8("图像处理"))
        return QColor(0x7a5cd0); // 紫
    if (category == QString::fromUtf8("定位"))
        return QColor(0xd08a2a); // 橙
    if (category == QString::fromUtf8("测量"))
        return QColor(0x2fa36b); // 绿
    if (category == QString::fromUtf8("逻辑"))
        return QColor(0xc0506e); // 红
    if (category == QString::fromUtf8("3D"))
        return QColor(0x0f8f8f); // 青绿
    if (category == QString::fromUtf8("容器"))
        return QColor(0x8a6d3b); // 棕，ToolBlock 专用
    return QColor(0x555555);
}

inline QColor background()    { return QColor(0x2b2b2b); }
inline QColor grid()          { return QColor(0x383838); }
inline QColor nodeBody()      { return QColor(0x3c3c3c); }
inline QColor nodeBorder()    { return QColor(0x1a1a1a); }
inline QColor text()          { return QColor(0xdddddd); }
inline QColor titleBarText()  { return QColor(0xffffff); }
inline QColor activeBorder()  { return QColor(0x2dff8c); }
inline QColor selectBorder()  { return QColor(0x2d8cff); }
inline QColor failBorder()    { return QColor(0xff4d4f); }
}