#pragma once
#include <QString>
#include <QVector>
#include <functional>
#include "FrameToolRegistryExport.h"

class FrameToolBase;

// 工具类型注册项：类型标识 + 显示名 + 分类 + 图标 + 创建函数。
// UI 不在这里：界面由独立的界面程序集按 typeId 注册到 ToolEditorFactory
// （见 ToolEditorFactory.h），工具程序集因此不依赖 Qt Widgets。
struct ToolEntry
{
    QString typeId;
    QString displayName;
    QString category;
    // 图标名（如 "blur"）：宿主先查内置资源 :/vf/icons/<name>.svg，再当作文件路径加载。
    // 可空——没有图标的工具在工具箱里只显示文字。
    QString icon;
    // 是否允许用户在终端页自由追加基础数据类型终端（数据处理类工具为 true）
    bool allowCustomPorts{ false };
    std::function<FrameToolBase*()> create;
};

// 由工具类推导注册项（类型反射式工厂）：插件只要写出工具类名即可注册，
// 不再手写创建函数与 static_cast 绑定代码。
// 约束：调用点必须能看到 T 的完整定义（插件 .cpp 已 include 工具头）。
template <typename T>
ToolEntry makeToolEntry(const char* typeId, const char* displayName, const char* category,
                        const char* icon = nullptr, bool allowCustomPorts = false)
{
    ToolEntry e;
    e.typeId = QString::fromUtf8(typeId);
    e.displayName = QString::fromUtf8(displayName);
    e.category = QString::fromUtf8(category);
    e.icon = icon ? QString::fromUtf8(icon) : QString();
    e.allowCustomPorts = allowCustomPorts;
    e.create = []() -> FrameToolBase* { return new T(); };
    return e;
}

// 全局工具注册表（单例），把工具创建从 UI 中解耦。
// 宿主与插件链接同一 FrameToolRegistry.dll，保证唯一实例。
class FRAMETOOLREGISTRY_API ToolFactory
{
public:
    static ToolFactory& instance();

    void registerTool(const ToolEntry& e);
    const QVector<ToolEntry>& tools() const;
    const ToolEntry* find(const QString& typeId) const;
    FrameToolBase* create(const QString& typeId) const;
    QVector<QString> categories() const;
    QString displayName(const QString& typeId) const;

private:
    ToolFactory() = default;
    ToolFactory(const ToolFactory&) = delete;
    ToolFactory& operator=(const ToolFactory&) = delete;

    QVector<ToolEntry> m_tools;
};
