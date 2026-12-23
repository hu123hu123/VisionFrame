#include "ToolEditorFactory.h"

// 接口与注册表的构造/析构必须落在本 DLL 内：类被导出（dll-interface），
// 若保持内联，使用方会按 dllimport 寻找符号而链接失败。
IFrameToolEditor::IFrameToolEditor() = default;
IFrameToolEditor::~IFrameToolEditor() = default;

ToolEditorFactory& ToolEditorFactory::instance()
{
    static ToolEditorFactory s;
    return s;
}

void ToolEditorFactory::registerEditor(const QString& typeId,
                                       std::function<IFrameToolEditor*(FrameToolBase*)> create)
{
    if (typeId.isEmpty() || !create)
        return;
    m_editors.insert(typeId, std::move(create));
}

bool ToolEditorFactory::has(const QString& typeId) const
{
    return m_editors.contains(typeId);
}

IFrameToolEditor* ToolEditorFactory::create(const QString& typeId, FrameToolBase* tool) const
{
    auto it = m_editors.constFind(typeId);
    if (it == m_editors.constEnd() || !tool)
        return nullptr;
    return (it.value())(tool);
}

int ToolEditorFactory::count() const
{
    return m_editors.size();
}
