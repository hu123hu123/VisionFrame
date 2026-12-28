#pragma once

// =============================================================================
// 图形属性描述符（2D/3D 图形共用，零 Qt 依赖）
//
// 每个图形类通过 properties() 返回自己的属性表，界面据此自动生成属性页控件
// （对标 VisionPro 图形页：原点 X/Y、边长 X/Y、旋转、倾斜、适应图像、中心原点）。
// =============================================================================

#include <string>
#include <vector>

enum class FrameGraphicPropType
{
    Double = 0, // 数值（带 min/max/step/unit）
    Int,        // 整数
    Bool,       // 开关
    Enum,       // 下拉（enumNames 给候选）
    String,     // 文本（如标签内容）
    ReadOnly    // 只读结果数值（执行后由工具填充）
};

struct FrameGraphicProperty
{
    std::string          id;         // 属性标识："originX" / "sizeX" / "rotation" / "teeth" ...
    std::string          label;      // 界面显示名："原点 X"、"边长 X"、"旋转"
    FrameGraphicPropType type{ FrameGraphicPropType::Double };
    double               min{ -1e9 };
    double               max{ 1e9 };
    double               step{ 1.0 };
    std::string          unit;       // "px" / "deg" / "mm"
    std::vector<std::string> enumNames; // Enum 候选（值即下标）
    bool                 readOnly{ false };
};
