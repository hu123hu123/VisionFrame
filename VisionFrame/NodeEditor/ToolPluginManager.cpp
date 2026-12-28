#include "ToolPluginManager.h"
#include "ToolFactory.h"
#include "ToolEditorFactory.h"
#include "FrameToolPlugin.h"
#include "FrameLog.h"

#include <QCoreApplication>
#include <QDir>
#include <QLibrary>
#include <QString>
#include <QStringList>
#include <memory>
#include <vector>

namespace
{
// 已加载插件模块保持到进程结束（工具实例生命周期不确定，不安全卸载）
std::vector<std::unique_ptr<QLibrary>>& loadedModules()
{
    static std::vector<std::unique_ptr<QLibrary>> s;
    return s;
}
} // namespace

int ToolPluginManager::loadAll(bool loadUi)
{
    const QString dir = QCoreApplication::applicationDirPath() + "/Bin/plugins";
    // 各平台动态库后缀（避免把 .pdb 等伴生文件当候选）
#if defined(_WIN32)
    const QStringList filters = { "*.dll" };
#elif defined(__APPLE__)
    const QStringList filters = { "*.dylib", "*.so" };
#else
    const QStringList filters = { "*.so" };
#endif
    const QStringList files = QDir(dir).entryList(filters, QDir::Files);
    if (files.isEmpty())
    {
        VFL_WARN("plugin") << "plugin dir missing or empty: " << dir.toStdString();
        return 0;
    }

    int okTools = 0;
    int okUi = 0;
    for (const QString& name : files)
    {
        const QString full = dir + "/" + name;
        auto lib = std::make_unique<QLibrary>(full);
        if (!lib->load())
        {
            VFL_ERROR("plugin") << "load failed: " << name.toStdString()
                                << ", err=" << lib->errorString().toStdString();
            continue;
        }

        auto verFn = (VfPluginApiVersionFn)lib->resolve("vfPluginApiVersion");
        auto regToolsFn = (VfRegisterToolsFn)lib->resolve("vfRegisterTools");
        auto regEditorsFn = (VfRegisterEditorsFn)lib->resolve("vfRegisterEditors");
        if (!verFn || (!regToolsFn && !regEditorsFn))
        {
            VFL_INFO("plugin") << "skip non-plugin library: " << name.toStdString();
            lib->unload();
            continue;
        }

        const int ver = verFn();
        if (ver != VF_PLUGIN_API_VERSION)
        {
            VFL_WARN("plugin") << "version mismatch: " << name.toStdString()
                               << ", plugin=" << ver
                               << " host=" << VF_PLUGIN_API_VERSION;
            lib->unload();
            continue;
        }

        bool registered = false;
        if (regToolsFn)
        {
            regToolsFn(&ToolFactory::instance());
            registered = true;
            ++okTools;
            VFL_INFO("plugin") << "tool plugin registered: " << name.toStdString();
        }
        if (regEditorsFn)
        {
            if (!loadUi)
            {
                // 无界面场景：界面程序集不必加载（不拉起 Qt Widgets 与界面 DLL）
                VFL_INFO("plugin") << "ui plugin skipped: " << name.toStdString();
            }
            else
            {
                regEditorsFn(&ToolEditorFactory::instance());
                registered = true;
                ++okUi;
                VFL_INFO("plugin") << "ui plugin registered: " << name.toStdString();
            }
        }

        if (registered)
            loadedModules().push_back(std::move(lib));
        else
            lib->unload();
    }

    // 汇总已注册内容（typeId 列表便于排查"加载成功但工具没进工具箱"）
    const std::vector<ToolEntry>& all = ToolFactory::instance().tools();
    QStringList ids;
    ids.reserve(static_cast<int>(all.size()));
    for (const ToolEntry& t : all)
        ids << QString::fromStdString(t.typeId);

    VFL_INFO("plugin") << "tool plugins loaded: " << okTools
                       << ", tools: " << all.size()
                       << " [" << ids.join(", ").toStdString() << "]";
    VFL_INFO("plugin") << "ui plugins loaded: " << okUi
                       << ", editors: " << ToolEditorFactory::instance().count();
    return okTools + okUi;
}
